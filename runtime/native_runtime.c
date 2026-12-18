#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#if defined(_WIN32)
#include <direct.h>
#include <io.h>
#else
#include <unistd.h>
#endif

#if defined(_WIN32)
int write(int fd, const void *buf, unsigned int count) {
    return _write(fd, buf, count);
}

char *gcvt(double value, int digits, char *buffer) {
    if (!buffer) return NULL;
    if (_gcvt_s(buffer, 64, value, digits) != 0) {
        buffer[0] = '\0';
    }
    return buffer;
}
#endif

void mako_native_print_i64(int64_t value) {
    printf("%lld\n", (long long)value);
    fflush(stdout); /* see mako_native_string_print_ptr */
}

void mako_native_print_bool(int32_t value) {
    puts(value ? "true" : "false");
    fflush(stdout); /* see mako_native_string_print_ptr */
}

typedef struct {
    const char *data;
    size_t len;
} MakoNativeString;

/* High bit of len marks immortal/static payload (string literals). Safe for
 * any data alignment (unlike pointer low-bit tags). Clone shares; drop no-ops. */
#define MAKO_STR_LEN_STATIC ((size_t)1 << (sizeof(size_t) * 8 - 1))
static inline int mako_str_is_static_len(size_t len) {
    return (len & MAKO_STR_LEN_STATIC) != 0;
}
static inline size_t mako_str_raw_len(size_t len) {
    return len & ~MAKO_STR_LEN_STATIC;
}
/* Content equality that ignores the immortal/static high bit on len. */
static inline int mako_native_str_content_eq(const MakoNativeString *a,
                                            const MakoNativeString *b) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    size_t al = a->data ? mako_str_raw_len(a->len) : 0;
    size_t bl = b->data ? mako_str_raw_len(b->len) : 0;
    if (al != bl) return 0;
    if (al == 0) return 1;
    if (!a->data || !b->data) return a->data == b->data;
    return memcmp(a->data, b->data, al) == 0;
}

// Pointer ABI used by the Cranelift shared-IR backend. The pointed-to header
// owns its data and is always safe to release; literals are copied so their
// lifetime is independent of generated code stack/data sections.
MakoNativeString *mako_native_string_literal_ptr(const char *data, size_t len) {
    MakoNativeString *out = malloc(sizeof(*out));
    if (out == NULL) abort();
    out->data = malloc(len + 1);
    if (out->data == NULL) abort();
    memcpy((char *)out->data, data, len);
    ((char *)out->data)[len] = '\0';
    out->len = len;
    return out;
}

MakoNativeString *mako_native_string_clone_ptr(const MakoNativeString *value) {
    // Null-safe: inactive enum payload slots hold a null header, and the flat
    // recursive clone visits every slot regardless of the active variant.
    if (value == NULL) return NULL;
    /* Immortal/static headers live in the data section (or were heap-allocated
     * once with the high bit set). Share the pointer: drop is a no-op, so no
     * per-clone header malloc on the append-literal hot path. */
    if (mako_str_is_static_len(value->len)) {
        return (MakoNativeString *)value;
    }
    return mako_native_string_literal_ptr(value->data, mako_str_raw_len(value->len));
}

MakoNativeString *mako_native_string_concat_ptr(const MakoNativeString *left,
                                                const MakoNativeString *right) {
    MakoNativeString *out = malloc(sizeof(*out));
    if (out == NULL) abort();
    size_t ll = mako_str_raw_len(left->len);
    size_t rl = mako_str_raw_len(right->len);
    if (rl > SIZE_MAX - ll) abort();
    out->len = ll + rl;
    out->data = malloc(out->len + 1);
    if (out->data == NULL) abort();
    memcpy((char *)out->data, left->data, ll);
    memcpy((char *)out->data + ll, right->data, rl);
    ((char *)out->data)[out->len] = '\0';
    return out;
}

int32_t mako_native_string_equal_ptr(const MakoNativeString *left,
                                     const MakoNativeString *right) {
    size_t ll = mako_str_raw_len(left->len);
    size_t rl = mako_str_raw_len(right->len);
    return ll == rl && memcmp(left->data, right->data, ll) == 0;
}

void mako_native_string_print_ptr(const MakoNativeString *value) {
    fwrite(value->data, 1, mako_str_raw_len(value->len), stdout);
    fputc('\n', stdout);
    /* Line semantics must match mako_rt.h (writev, unbuffered): flush so
     * log markers are visible while the process is blocked in I/O. */
    fflush(stdout);
}

void mako_native_string_drop_ptr(MakoNativeString *value) {
    if (value == NULL) return;
    /* Immortal/static: shared header + payload; neither may be freed. */
    if (mako_str_is_static_len(value->len)) return;
    free((void *)value->data);
    free(value);
}

MakoNativeString mako_native_string_clone(MakoNativeString value) {
    // Null-safe (see the pointer-ABI clone): an inactive payload slot is
    // {NULL, 0} and must clone to {NULL, 0}, never allocate.
    if (value.data == NULL) return (MakoNativeString){NULL, 0};
    if (mako_str_is_static_len(value.len)) return value; /* share immortal */
    size_t n = mako_str_raw_len(value.len);
    char *data = malloc(n + 1);
    if (data == NULL) abort();
    memcpy(data, value.data, n);
    data[n] = '\0';
    return (MakoNativeString){data, n};
}

MakoNativeString mako_native_string_concat(MakoNativeString left,
                                           MakoNativeString right) {
    size_t ll = mako_str_raw_len(left.len);
    size_t rl = mako_str_raw_len(right.len);
    if (rl > SIZE_MAX - ll) abort();
    size_t len = ll + rl;
    char *data = malloc(len + 1);
    if (data == NULL) abort();
    memcpy(data, left.data, ll);
    memcpy(data + ll, right.data, rl);
    data[len] = '\0';
    return (MakoNativeString){data, len};
}

int32_t mako_native_string_equal(MakoNativeString left,
                                 MakoNativeString right) {
    size_t ll = mako_str_raw_len(left.len);
    size_t rl = mako_str_raw_len(right.len);
    return ll == rl && memcmp(left.data, right.data, ll) == 0;
}

void mako_native_string_print(MakoNativeString value) {
    fwrite(value.data, 1, mako_str_raw_len(value.len), stdout);
    fputc('\n', stdout);
    fflush(stdout); /* see mako_native_string_print_ptr */
}

void mako_native_string_drop(MakoNativeString value) {
    if (!value.data || mako_str_is_static_len(value.len)) return;
    free((void *)value.data);
}

typedef struct {
    int64_t *data;
    size_t len;
    size_t cap;
    int64_t owned;
} MakoNativeIntSlice;

static void mako_native_slice_bounds(MakoNativeIntSlice value, int64_t index) {
    if (index < 0 || (uint64_t)index >= value.len) abort();
}

void mako_native_int_slice_make(MakoNativeIntSlice *result, size_t len, size_t cap) {
    if (cap < len) abort();
    int64_t *data = NULL;
    if (cap) {
        data = len ? calloc(cap, sizeof(*data)) : malloc(cap * sizeof(*data));
        if (data == NULL) abort();
    }
    *result = (MakoNativeIntSlice){data, len, cap, 1};
}

void mako_native_int_slice_literal(MakoNativeIntSlice *result, const int64_t *values, size_t len) {
    mako_native_int_slice_make(result, len, len);
    if (len) memcpy(result->data, values, len * sizeof(*values));
}

int64_t mako_native_int_slice_len(int64_t *data, size_t len, size_t cap, int64_t owned) {
    (void)data; (void)cap; (void)owned;
    return (int64_t)len;
}

int64_t mako_native_int_slice_get(int64_t *data, size_t len, size_t cap, int64_t owned, int64_t index) {
    MakoNativeIntSlice value = {data, len, cap, owned};
    mako_native_slice_bounds(value, index);
    return value.data[index];
}

void mako_native_int_slice_set(int64_t *data, size_t len, size_t cap, int64_t owned,
                               int64_t index, int64_t element) {
    MakoNativeIntSlice value = {data, len, cap, owned};
    mako_native_slice_bounds(value, index);
    value.data[index] = element;
}

void mako_native_int_slice_append(MakoNativeIntSlice *result, int64_t *data, size_t len,
                                  size_t capacity, int64_t owned, int64_t element) {
    MakoNativeIntSlice value = {data, len, capacity, owned};
    if (value.owned && value.len < value.cap) {
        value.data[value.len] = element;
        value.len++;
        *result = value;
        return;
    }
    size_t cap = value.cap;
    if (cap < value.len + 1) cap = cap ? cap * 2 : 1;
    int64_t *new_data = malloc(cap * sizeof(*new_data));
    if (!new_data) abort();
    if (value.len) memcpy(new_data, value.data, value.len * sizeof(*new_data));
    new_data[value.len] = element;
    if (value.owned) free(value.data);
    *result = (MakoNativeIntSlice){new_data, value.len + 1, cap, 1};
}

void mako_native_int_slice_slice(MakoNativeIntSlice *result, int64_t *data, size_t len,
                                 size_t cap, int64_t owned, int64_t low, int64_t high,
                                 int64_t max) {
    MakoNativeIntSlice value = {data, len, cap, owned};
    int64_t length = (int64_t)value.len;
    if (low < 0) low = 0;
    if (high < 0 || high > length) high = length;
    if (low > length) low = length;
    if (high < low) high = low;
    if (max < 0 || max > length) max = length;
    if (max < high) max = high;
    *result = (MakoNativeIntSlice){value.data + low, (size_t)(high - low),
                                   (size_t)(max - low), 0};
}

void mako_native_int_slice_clone(MakoNativeIntSlice *result, int64_t *data, size_t len,
                                 size_t cap, int64_t owned) {
    MakoNativeIntSlice value = {data, len, cap, owned};
    MakoNativeIntSlice out;
    mako_native_int_slice_make(&out, value.len, value.len);
    if (value.len) memcpy(out.data, value.data, value.len * sizeof(*value.data));
    *result = out;
}

void mako_native_int_slice_drop(int64_t *data, size_t len, size_t cap, int64_t owned) {
    MakoNativeIntSlice value = {data, len, cap, owned};
    if (value.owned) free(value.data);
}

// Pointer ABI for Cranelift shared IR. Headers are heap allocated; every
// pointer returned here is an owned value and must be released with drop_ptr.
MakoNativeIntSlice *mako_native_int_slice_make_ptr(size_t len, size_t cap) {
    MakoNativeIntSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_int_slice_make(out, len, cap);
    return out;
}

MakoNativeIntSlice *mako_native_int_slice_literal_ptr(const int64_t *values, size_t len) {
    MakoNativeIntSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_int_slice_literal(out, values, len);
    return out;
}

int64_t mako_native_int_slice_len_ptr(const MakoNativeIntSlice *value) {
    return value ? (int64_t)value->len : 0;
}

int64_t mako_native_int_slice_get_ptr(const MakoNativeIntSlice *value, int64_t index) {
    return mako_native_int_slice_get(value->data, value->len, value->cap, value->owned, index);
}

void mako_native_int_slice_set_ptr(MakoNativeIntSlice *value, int64_t index, int64_t element) {
    mako_native_int_slice_set(value->data, value->len, value->cap, value->owned, index, element);
}

MakoNativeIntSlice *mako_native_int_slice_append_ptr(MakoNativeIntSlice *value, int64_t element) {
    MakoNativeIntSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_int_slice_append(out, value->data, value->len, value->cap, value->owned, element);
    free(value);
    return out;
}

MakoNativeIntSlice *mako_native_int_slice_slice_ptr(const MakoNativeIntSlice *value,
                                                    int64_t low, int64_t high, int64_t max) {
    MakoNativeIntSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_int_slice_slice(out, value->data, value->len, value->cap, value->owned,
                                low, high, max);
    return out;
}

MakoNativeIntSlice *mako_native_int_slice_clone_ptr(const MakoNativeIntSlice *value) {
    // Null-safe: inactive enum/struct payload slots hold a null header.
    if (!value) return NULL;
    MakoNativeIntSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_int_slice_clone(out, value->data, value->len, value->cap, value->owned);
    return out;
}

MakoNativeIntSlice *mako_native_int_slice_borrow_ptr(const MakoNativeIntSlice *value) {
    if (!value) return NULL;
    MakoNativeIntSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    *out = *value;
    out->owned = 0;
    return out;
}

void mako_native_int_slice_drop_ptr(MakoNativeIntSlice *value) {
    if (!value) return;
    mako_native_int_slice_drop(value->data, value->len, value->cap, value->owned);
    free(value);
}

int64_t mako_native_int_slice_cap_ptr(const MakoNativeIntSlice *value) {
    return value ? (int64_t)value->cap : 0;
}

// Go-like copy(dst, src): min(len(dst), len(src)) elements; returns count.
// Mutates dst in place; both must be borrowed (non-owned) locals.
int64_t mako_native_int_slice_copy_ptr(MakoNativeIntSlice *dst,
                                       const MakoNativeIntSlice *src) {
    if (!dst || !src || !dst->data || !src->data) return 0;
    size_t n = dst->len < src->len ? dst->len : src->len;
    if (n == 0) return 0;
    memmove(dst->data, src->data, n * sizeof(int64_t));
    return (int64_t)n;
}

// ---- []float (pointer ABI; double elements) ---------------------------------

typedef struct {
    double *data;
    size_t len;
    size_t cap;
    int64_t owned;
} MakoNativeFloatSlice;

static void mako_native_float_slice_bounds(MakoNativeFloatSlice value, int64_t index) {
    if (index < 0 || (uint64_t)index >= value.len) abort();
}

void mako_native_float_slice_make(MakoNativeFloatSlice *result, size_t len, size_t cap) {
    if (cap < len) abort();
    double *data = cap ? calloc(cap, sizeof(*data)) : NULL;
    if (cap && data == NULL) abort();
    *result = (MakoNativeFloatSlice){data, len, cap, 1};
}

MakoNativeFloatSlice *mako_native_float_slice_make_ptr(int64_t len, int64_t cap) {
    if (len < 0 || cap < 0) abort();
    if (cap < len) cap = len;
    MakoNativeFloatSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_float_slice_make(out, (size_t)len, (size_t)cap);
    return out;
}

int64_t mako_native_float_slice_len_ptr(const MakoNativeFloatSlice *value) {
    return value ? (int64_t)value->len : 0;
}

int64_t mako_native_float_slice_cap_ptr(const MakoNativeFloatSlice *value) {
    return value ? (int64_t)value->cap : 0;
}

int64_t mako_native_float_slice_copy_ptr(MakoNativeFloatSlice *dst,
                                         const MakoNativeFloatSlice *src) {
    if (!dst || !src || !dst->data || !src->data) return 0;
    size_t n = dst->len < src->len ? dst->len : src->len;
    if (n == 0) return 0;
    memmove(dst->data, src->data, n * sizeof(double));
    return (int64_t)n;
}

double mako_native_float_slice_get_ptr(const MakoNativeFloatSlice *value, int64_t index) {
    if (!value) abort();
    mako_native_float_slice_bounds(*value, index);
    return value->data[index];
}

void mako_native_float_slice_set_ptr(MakoNativeFloatSlice *value, int64_t index, double element) {
    if (!value) abort();
    mako_native_float_slice_bounds(*value, index);
    value->data[index] = element;
}

MakoNativeFloatSlice *mako_native_float_slice_append_ptr(MakoNativeFloatSlice *value,
                                                        double element) {
    if (!value) abort();
    if (value->owned && value->len < value->cap) {
        value->data[value->len++] = element;
        return value;
    }
    size_t cap = value->cap;
    if (cap < value->len + 1) cap = cap ? cap * 2 : 1;
    MakoNativeFloatSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_float_slice_make(out, value->len + 1, cap);
    if (value->len) memcpy(out->data, value->data, value->len * sizeof(double));
    out->data[value->len] = element;
    if (value->owned) free(value->data);
    free(value);
    return out;
}

MakoNativeFloatSlice *mako_native_float_slice_slice_ptr(const MakoNativeFloatSlice *value,
                                                       int64_t low, int64_t high,
                                                       int64_t max) {
    if (!value) abort();
    int64_t length = (int64_t)value->len;
    if (low < 0) low = 0;
    if (high < 0 || high > length) high = length;
    if (low > length) low = length;
    if (high < low) high = low;
    if (max < 0 || max > length) max = length;
    if (max < high) max = high;
    MakoNativeFloatSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    // Owned deep copy of the window (safe across drop of the parent).
    mako_native_float_slice_make(out, (size_t)(high - low), (size_t)(high - low));
    if (high > low) {
        memcpy(out->data, value->data + low, (size_t)(high - low) * sizeof(double));
    }
    return out;
}

MakoNativeFloatSlice *mako_native_float_slice_clone_ptr(const MakoNativeFloatSlice *value) {
    if (!value) return NULL;
    MakoNativeFloatSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_float_slice_make(out, value->len, value->len);
    if (value->len) memcpy(out->data, value->data, value->len * sizeof(double));
    return out;
}

MakoNativeFloatSlice *mako_native_float_slice_borrow_ptr(const MakoNativeFloatSlice *value) {
    if (!value) return NULL;
    MakoNativeFloatSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    *out = *value;
    out->owned = 0;
    return out;
}

void mako_native_float_slice_drop_ptr(MakoNativeFloatSlice *value) {
    if (!value) return;
    if (value->owned) free(value->data);
    free(value);
}

void mako_native_print_f64(double value) {
    // Match C-backend print_float: enough digits, trailing newline.
    char buf[64];
    int n = snprintf(buf, sizeof(buf), "%g", value);
    if (n < 0) abort();
    fwrite(buf, 1, (size_t)n, stdout);
    fputc('\n', stdout);
}

// ---- []byte (uint8 pointer-ABI header) --------------------------------------

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
    int64_t owned; // 1 = free data on drop; 0 = view
} MakoNativeByteSlice;

static void mako_native_byte_slice_bounds(MakoNativeByteSlice v, int64_t index) {
    if (index < 0 || (uint64_t)index >= v.len) abort();
}

void mako_native_byte_slice_make(MakoNativeByteSlice *result, size_t len, size_t cap) {
    if (cap < len) cap = len;
    uint8_t *data = cap ? calloc(cap, 1) : NULL;
    if (cap && !data) abort();
    *result = (MakoNativeByteSlice){data, len, cap, 1};
}

MakoNativeByteSlice *mako_native_byte_slice_make_ptr(int64_t len, int64_t cap) {
    if (len < 0 || cap < 0) abort();
    if (cap < len) cap = len;
    MakoNativeByteSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_byte_slice_make(out, (size_t)len, (size_t)cap);
    return out;
}

int64_t mako_native_byte_slice_len_ptr(const MakoNativeByteSlice *v) {
    return v ? (int64_t)v->len : 0;
}

int64_t mako_native_byte_slice_cap_ptr(const MakoNativeByteSlice *v) {
    return v ? (int64_t)v->cap : 0;
}

int64_t mako_native_byte_slice_copy_ptr(MakoNativeByteSlice *dst,
                                        const MakoNativeByteSlice *src) {
    if (!dst || !src || !dst->data || !src->data) return 0;
    size_t n = dst->len < src->len ? dst->len : src->len;
    if (n == 0) return 0;
    memmove(dst->data, src->data, n);
    return (int64_t)n;
}

int64_t mako_native_byte_slice_get_ptr(const MakoNativeByteSlice *v, int64_t index) {
    if (!v) abort();
    mako_native_byte_slice_bounds(*v, index);
    return (int64_t)v->data[index];
}

void mako_native_byte_slice_set_ptr(MakoNativeByteSlice *v, int64_t index, int64_t element) {
    if (!v) abort();
    mako_native_byte_slice_bounds(*v, index);
    if (element < 0 || element > 255) abort();
    v->data[index] = (uint8_t)element;
}

MakoNativeByteSlice *mako_native_byte_slice_append_ptr(MakoNativeByteSlice *v, int64_t element) {
    if (!v) abort();
    if (element < 0 || element > 255) abort();
    if (v->owned && v->len < v->cap) {
        v->data[v->len++] = (uint8_t)element;
        return v;
    }
    size_t cap = v->cap ? v->cap * 2 : 1;
    if (cap < v->len + 1) cap = v->len + 1;
    MakoNativeByteSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_byte_slice_make(out, v->len + 1, cap);
    if (v->len) memcpy(out->data, v->data, v->len);
    out->data[v->len] = (uint8_t)element;
    if (v->owned) free(v->data);
    free(v);
    return out;
}

MakoNativeByteSlice *mako_native_byte_slice_slice_ptr(const MakoNativeByteSlice *v,
                                                     int64_t low, int64_t high,
                                                     int64_t max) {
    (void)max;
    if (!v) abort();
    int64_t length = (int64_t)v->len;
    if (low < 0) low = 0;
    if (high < 0 || high > length) high = length;
    if (low > length) low = length;
    if (high < low) high = low;
    // Deep-copy the window so drop of parent is always safe.
    MakoNativeByteSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_byte_slice_make(out, (size_t)(high - low), (size_t)(high - low));
    if (high > low) memcpy(out->data, v->data + low, (size_t)(high - low));
    return out;
}

MakoNativeByteSlice *mako_native_byte_slice_clone_ptr(const MakoNativeByteSlice *v) {
    if (!v) return NULL;
    MakoNativeByteSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_byte_slice_make(out, v->len, v->len);
    if (v->len) memcpy(out->data, v->data, v->len);
    return out;
}

MakoNativeByteSlice *mako_native_byte_slice_borrow_ptr(const MakoNativeByteSlice *v) {
    if (!v) return NULL;
    MakoNativeByteSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    *out = *v;
    out->owned = 0;
    return out;
}

void mako_native_byte_slice_drop_ptr(MakoNativeByteSlice *v) {
    if (!v) return;
    if (v->owned) free(v->data);
    free(v);
}

MakoNativeByteSlice *mako_native_bytes_from_string_ptr(const MakoNativeString *s) {
    size_t n = s && s->data ? mako_str_raw_len(s->len) : 0;
    MakoNativeByteSlice *out = malloc(sizeof(*out));
    if (!out) abort();
    mako_native_byte_slice_make(out, n, n);
    if (n) memcpy(out->data, s->data, n);
    return out;
}

MakoNativeString *mako_native_string_from_bytes_ptr(const MakoNativeByteSlice *b) {
    size_t n = b && b->data ? b->len : 0;
    char *d = malloc(n + 1);
    if (!d) abort();
    if (n) memcpy(d, b->data, n);
    d[n] = '\0';
    MakoNativeString *out = malloc(sizeof(*out));
    if (!out) abort();
    out->data = d;
    out->len = n;
    return out;
}

// Value-ABI string return for LLVM (Cranelift keeps the pointer form).
MakoNativeString mako_native_string_from_bytes_val(const MakoNativeByteSlice *b) {
    MakoNativeString *p = mako_native_string_from_bytes_ptr(b);
    MakoNativeString out = *p;
    free(p);
    return out;
}

MakoNativeByteSlice *mako_native_bytes_from_string_val(MakoNativeString s) {
    return mako_native_bytes_from_string_ptr(&s);
}

int64_t mako_native_rune_count_ptr(const MakoNativeString *s) {
    if (!s || !s->data) return 0;
    // UTF-8 code points: count lead bytes.
    size_t slen = mako_str_raw_len(s->len);
    int64_t n = 0;
    for (size_t i = 0; i < slen; ) {
        unsigned char c = (unsigned char)s->data[i];
        size_t adv = 1;
        if ((c & 0x80) == 0) adv = 1;
        else if ((c & 0xe0) == 0xc0) adv = 2;
        else if ((c & 0xf0) == 0xe0) adv = 3;
        else if ((c & 0xf8) == 0xf0) adv = 4;
        if (i + adv > slen) adv = 1;
        i += adv;
        n++;
    }
    return n;
}

int64_t mako_native_rune_count(MakoNativeString s) {
    return mako_native_rune_count_ptr(&s);
}

static int mako_native_cmp_i64(const void *a, const void *b) {
    int64_t x = *(const int64_t *)a;
    int64_t y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

MakoNativeIntSlice *mako_native_sort_ints_ptr(const MakoNativeIntSlice *a) {
    if (!a) return mako_native_int_slice_make_ptr(0, 0);
    MakoNativeIntSlice *out = mako_native_int_slice_make_ptr((int64_t)a->len, (int64_t)a->len);
    if (a->len) memcpy(out->data, a->data, a->len * sizeof(int64_t));
    out->len = a->len;
    if (out->len > 1) qsort(out->data, out->len, sizeof(int64_t), mako_native_cmp_i64);
    return out;
}

int64_t mako_native_ints_contains_ptr(const MakoNativeIntSlice *a, int64_t v) {
    if (!a || !a->data) return 0;
    for (size_t i = 0; i < a->len; i++) {
        if (a->data[i] == v) return 1;
    }
    return 0;
}

int64_t mako_native_ints_index_ptr(const MakoNativeIntSlice *a, int64_t v) {
    if (!a || !a->data) return -1;
    for (size_t i = 0; i < a->len; i++) {
        if (a->data[i] == v) return (int64_t)i;
    }
    return -1;
}

MakoNativeIntSlice *mako_native_ints_copy_ptr(const MakoNativeIntSlice *a) {
    if (!a) return mako_native_int_slice_make_ptr(0, 0);
    MakoNativeIntSlice *out = mako_native_int_slice_make_ptr((int64_t)a->len, (int64_t)a->len);
    if (a->len && a->data) memcpy(out->data, a->data, a->len * sizeof(int64_t));
    out->len = a->len;
    return out;
}

/* Peel one `ctx: rest` layer from an error message (owned return). */
MakoNativeString *mako_native_error_peel_once_ptr(const MakoNativeString *s) {
    size_t slen = s && s->data ? mako_str_raw_len(s->len) : 0;
    if (!s || !s->data || slen < 3) {
        return mako_native_string_clone_ptr(s);
    }
    for (size_t i = 0; i + 1 < slen; i++) {
        if (s->data[i] == ':' && s->data[i + 1] == ' ') {
            return mako_native_string_literal_ptr(s->data + i + 2, slen - i - 2);
        }
    }
    return mako_native_string_clone_ptr(s);
}

MakoNativeString *mako_native_error_peel_root_ptr(const MakoNativeString *s) {
    MakoNativeString *cur = mako_native_string_clone_ptr(s);
    for (int guard = 0; guard < 64; guard++) {
        size_t clen = cur && cur->data ? mako_str_raw_len(cur->len) : 0;
        if (!cur || !cur->data || clen < 3) return cur;
        int found = 0;
        size_t pos = 0;
        for (size_t i = 0; i + 1 < clen; i++) {
            if (cur->data[i] == ':' && cur->data[i + 1] == ' ') {
                found = 1;
                pos = i;
                break;
            }
        }
        if (!found) return cur;
        MakoNativeString *next =
            mako_native_string_literal_ptr(cur->data + pos + 2, clen - pos - 2);
        mako_native_string_drop_ptr(cur);
        cur = next;
    }
    return cur;
}

MakoNativeString *mako_native_error_as_tag_ptr(const MakoNativeString *s) {
    size_t slen = s && s->data ? mako_str_raw_len(s->len) : 0;
    if (!s || !s->data || slen == 0) {
        return mako_native_string_literal_ptr("", 0);
    }
    for (size_t i = 0; i + 1 < slen; i++) {
        if (s->data[i] == ':' && s->data[i + 1] == ' ') {
            return mako_native_string_literal_ptr(s->data, i);
        }
    }
    return mako_native_string_literal_ptr("", 0);
}

int64_t mako_native_error_has_tag_ptr(const MakoNativeString *s, const MakoNativeString *tag) {
    if (!s || !s->data || !tag || !tag->data) return 0;
    size_t n = mako_str_raw_len(tag->len);
    size_t slen = mako_str_raw_len(s->len);
    if (slen < n + 2) return 0;
    if (memcmp(s->data, tag->data, n) != 0) return 0;
    return (s->data[n] == ':' && s->data[n + 1] == ' ') ? 1 : 0;
}

// ---- fs / args --------------------------------------------------------------

int64_t mako_native_mkdir_ptr(const MakoNativeString *path) {
    if (!path || !path->data) return -1;
#if defined(_WIN32)
    return _mkdir(path->data) == 0 || errno == EEXIST ? 0 : -1;
#else
    if (mkdir(path->data, 0755) == 0) return 0;
    if (errno == EEXIST) return 0;
    return -1;
#endif
}

int64_t mako_native_file_exists_ptr(const MakoNativeString *path) {
    if (!path || !path->data) return 0;
    struct stat st;
    return stat(path->data, &st) == 0 ? 1 : 0;
}

int64_t mako_native_remove_file_ptr(const MakoNativeString *path) {
    if (!path || !path->data) return -1;
#if defined(_WIN32)
    return _unlink(path->data) == 0 ? 0 : -1;
#else
    return unlink(path->data) == 0 ? 0 : -1;
#endif
}

// Value-ABI aliases for LLVM.
int64_t mako_native_mkdir(MakoNativeString path) {
    return mako_native_mkdir_ptr(&path);
}
int64_t mako_native_file_exists(MakoNativeString path) {
    return mako_native_file_exists_ptr(&path);
}
int64_t mako_native_remove_file(MakoNativeString path) {
    return mako_native_remove_file_ptr(&path);
}

typedef struct {
    MakoNativeString **data;
    size_t len;
    size_t cap;
    int64_t owned;
} MakoNativeStringSlice;

static MakoNativeString *mako_native_string_clone_ptr_value(const MakoNativeString *value) {
    return mako_native_string_clone_ptr(value);
}

static void mako_native_string_slice_free_elements(MakoNativeStringSlice *slice) {
    if (!slice || !slice->data) return;
    if (slice->owned) {
        for (size_t i = 0; i < slice->len; ++i) {
            mako_native_string_drop_ptr(slice->data[i]);
        }
    }
    free(slice->data);
}

MakoNativeStringSlice *mako_native_string_slice_make_ptr(size_t len, size_t cap) {
    if (cap < len) abort();
    MakoNativeStringSlice *out = calloc(1, sizeof(*out));
    if (!out) abort();
    out->data = calloc(cap ? cap : 1, sizeof(*out->data));
    if (!out->data) abort();
    out->len = len; out->cap = cap ? cap : 1; out->owned = 1;
    return out;
}

MakoNativeStringSlice *mako_native_string_slice_literal_ptr(
    MakoNativeString **values, size_t len) {
    MakoNativeStringSlice *out = mako_native_string_slice_make_ptr(len, len);
    for (size_t i = 0; i < len; ++i) out->data[i] = mako_native_string_clone_ptr_value(values[i]);
    return out;
}

// `args()` → owned []string of argv (weak argc/argv; empty when unset).
MakoNativeStringSlice *mako_native_args_ptr(void) {
    extern int mako_argc_g;
    extern char **mako_argv_g;
    int n = mako_argc_g > 0 ? mako_argc_g : 0;
    MakoNativeStringSlice *out = mako_native_string_slice_make_ptr((size_t)n, (size_t)n);
    for (int i = 0; i < n; i++) {
        const char *s = (mako_argv_g && mako_argv_g[i]) ? mako_argv_g[i] : "";
        out->data[i] = mako_native_string_literal_ptr(s, strlen(s));
    }
    return out;
}

static int mako_native_cmp_str_hdr(const void *a, const void *b) {
    const MakoNativeString *x = *(const MakoNativeString *const *)a;
    const MakoNativeString *y = *(const MakoNativeString *const *)b;
    size_t xl = x && x->data ? mako_str_raw_len(x->len) : 0;
    size_t yl = y && y->data ? mako_str_raw_len(y->len) : 0;
    size_t n = xl < yl ? xl : yl;
    const char *xd = x && x->data ? x->data : "";
    const char *yd = y && y->data ? y->data : "";
    int c = memcmp(xd, yd, n);
    if (c != 0) return c;
    return (xl > yl) - (xl < yl);
}

MakoNativeStringSlice *mako_native_sort_strings_ptr(const MakoNativeStringSlice *a) {
    size_t n = a ? a->len : 0;
    MakoNativeStringSlice *out = mako_native_string_slice_make_ptr(n, n);
    for (size_t i = 0; i < n; i++) {
        out->data[i] = mako_native_string_clone_ptr(a->data[i]);
    }
    if (n > 1) qsort(out->data, n, sizeof(MakoNativeString *), mako_native_cmp_str_hdr);
    return out;
}

/* Pointer-ABI []string: data is MakoNativeString** (same as sort_strings / maps_keys). */
int64_t mako_native_strings_contains_ptr(const MakoNativeStringSlice *a,
                                         const MakoNativeString *v) {
    if (!a || !a->data || !v) return 0;
    size_t vlen = v->data ? mako_str_raw_len(v->len) : 0;
    const char *vdata = v->data ? v->data : "";
    for (size_t i = 0; i < a->len; i++) {
        const MakoNativeString *e = a->data[i];
        size_t elen = e && e->data ? mako_str_raw_len(e->len) : 0;
        const char *edata = e && e->data ? e->data : "";
        if (elen == vlen && (vlen == 0 || memcmp(edata, vdata, vlen) == 0)) {
            return 1;
        }
    }
    return 0;
}

// ---- string index / byte-slice (pointer ABI) --------------------------------

int64_t mako_native_str_get_ptr(const MakoNativeString *s, int64_t i) {
    size_t slen = s && s->data ? mako_str_raw_len(s->len) : 0;
    if (!s || !s->data || i < 0 || (uint64_t)i >= slen) abort();
    return (int64_t)(unsigned char)s->data[i];
}

MakoNativeString *mako_native_str_slice_ptr(const MakoNativeString *s, int64_t low,
                                           int64_t high) {
    size_t len = s && s->data ? mako_str_raw_len(s->len) : 0;
    if (low < 0) low = 0;
    if (high < low) high = low;
    if ((uint64_t)high > len) high = (int64_t)len;
    if ((uint64_t)low > len) low = (int64_t)len;
    size_t n = (size_t)(high - low);
    return mako_native_string_literal_ptr(
        (s && s->data) ? s->data + (size_t)low : "", n);
}

// Value-ABI for LLVM.
int64_t mako_native_str_get(MakoNativeString s, int64_t i) {
    return mako_native_str_get_ptr(&s, i);
}

MakoNativeString mako_native_str_slice(MakoNativeString s, int64_t low, int64_t high) {
    MakoNativeString *p = mako_native_str_slice_ptr(&s, low, high);
    MakoNativeString out = *p;
    free(p);
    return out;
}

// UTF-8 decode helpers for `for i, r in range s` (Go-like runes).
static size_t mako_native_utf8_decode_raw(const char *data, size_t len, size_t off,
                                          int64_t *out) {
    if (off >= len) {
        *out = 0xFFFD;
        return 1;
    }
    unsigned char c = (unsigned char)data[off];
    if (c < 0x80) {
        *out = c;
        return 1;
    }
    if ((c & 0xe0) == 0xc0 && off + 1 < len) {
        *out = ((c & 0x1f) << 6) | ((unsigned char)data[off + 1] & 0x3f);
        return 2;
    }
    if ((c & 0xf0) == 0xe0 && off + 2 < len) {
        *out = ((c & 0x0f) << 12) | (((unsigned char)data[off + 1] & 0x3f) << 6)
               | ((unsigned char)data[off + 2] & 0x3f);
        return 3;
    }
    if ((c & 0xf8) == 0xf0 && off + 3 < len) {
        *out = ((c & 0x07) << 18) | (((unsigned char)data[off + 1] & 0x3f) << 12)
               | (((unsigned char)data[off + 2] & 0x3f) << 6)
               | ((unsigned char)data[off + 3] & 0x3f);
        return 4;
    }
    *out = 0xFFFD;
    return 1;
}

int64_t mako_native_utf8_decode_rune_ptr(const MakoNativeString *s, int64_t off) {
    int64_t r = 0xFFFD;
    size_t len = s && s->data ? mako_str_raw_len(s->len) : 0;
    const char *d = s && s->data ? s->data : "";
    if (off < 0) off = 0;
    mako_native_utf8_decode_raw(d, len, (size_t)off, &r);
    return r;
}

int64_t mako_native_utf8_decode_width_ptr(const MakoNativeString *s, int64_t off) {
    int64_t r = 0;
    size_t len = s && s->data ? mako_str_raw_len(s->len) : 0;
    const char *d = s && s->data ? s->data : "";
    if (off < 0) off = 0;
    return (int64_t)mako_native_utf8_decode_raw(d, len, (size_t)off, &r);
}

int64_t mako_native_utf8_decode_rune(MakoNativeString s, int64_t off) {
    return mako_native_utf8_decode_rune_ptr(&s, off);
}

int64_t mako_native_utf8_decode_width(MakoNativeString s, int64_t off) {
    return mako_native_utf8_decode_width_ptr(&s, off);
}



int64_t mako_native_string_slice_cap_ptr(const MakoNativeStringSlice *value) {
    return value ? (int64_t)value->cap : 0;
}

int64_t mako_native_string_slice_len_ptr(const MakoNativeStringSlice *value) {
    return value ? (int64_t)value->len : 0;
}

MakoNativeString *mako_native_string_slice_get_ptr(const MakoNativeStringSlice *value,
                                                    int64_t index) {
    if (index < 0 || (uint64_t)index >= value->len) abort();
    return mako_native_string_clone_ptr_value(value->data[index]);
}

void mako_native_string_slice_set_ptr(MakoNativeStringSlice *value, int64_t index,
                                       MakoNativeString *element) {
    if (index < 0 || (uint64_t)index >= value->len) abort();
    mako_native_string_drop_ptr(value->data[index]);
    value->data[index] = mako_native_string_clone_ptr_value(element);
}

MakoNativeStringSlice *mako_native_string_slice_clone_ptr(
    const MakoNativeStringSlice *value) {
    // Null-safe: inactive aggregate slots hold a null header.
    if (!value) return NULL;
    MakoNativeStringSlice *out = mako_native_string_slice_make_ptr(value->len, value->len);
    for (size_t i = 0; i < value->len; ++i) out->data[i] = mako_native_string_clone_ptr_value(value->data[i]);
    return out;
}

MakoNativeStringSlice *mako_native_string_slice_append_ptr(MakoNativeStringSlice *value,
                                                             MakoNativeString *element) {
    if (value->owned && value->len < value->cap) {
        value->data[value->len++] = mako_native_string_clone_ptr_value(element);
        return value;
    }
    size_t cap = value->cap;
    if (cap < value->len + 1) cap = cap ? cap * 2 : 1;
    MakoNativeStringSlice *out = calloc(1, sizeof(*out));
    if (!out) abort();
    out->data = calloc(cap, sizeof(*out->data));
    if (!out->data) abort();
    out->len = value->len + 1; out->cap = cap; out->owned = 1;
    // Transfer existing owned element pointers; do not clone the whole slice.
    if (value->len) memcpy(out->data, value->data, value->len * sizeof(*out->data));
    out->data[value->len] = mako_native_string_clone_ptr_value(element);
    free(value->data); free(value);
    return out;
}

MakoNativeStringSlice *mako_native_string_slice_slice_ptr(
    const MakoNativeStringSlice *value, int64_t low, int64_t high, int64_t max) {
    int64_t length = (int64_t)value->len;
    if (low < 0) low = 0; if (high < 0 || high > length) high = length;
    if (low > length) low = length; if (high < low) high = low;
    (void)max;
    MakoNativeStringSlice *out = mako_native_string_slice_make_ptr((size_t)(high - low), (size_t)(high - low));
    for (int64_t i = low; i < high; ++i) out->data[i - low] = mako_native_string_clone_ptr_value(value->data[i]);
    return out;
}

void mako_native_string_slice_drop_ptr(MakoNativeStringSlice *value) {
    if (!value) return;
    mako_native_string_slice_free_elements(value); free(value);
}

// Value ABI for []string (LLVM). Elements are MakoNativeString values
// ({data,len}) packed in a flat array — matching the int-slice value layout
// shape of (data, len, cap, owned). Clone/drop recurse into each element.
typedef struct {
    MakoNativeString *data;
    size_t len;
    size_t cap;
    int64_t owned;
} MakoNativeStrSliceValue;

void mako_native_str_slice_make(MakoNativeStrSliceValue *result, size_t len, size_t cap) {
    if (cap < len) abort();
    MakoNativeString *data = NULL;
    if (cap) {
        data = len ? calloc(cap, sizeof(*data)) : malloc(cap * sizeof(*data));
        if (data == NULL) abort();
    }
    *result = (MakoNativeStrSliceValue){data, len, cap, 1};
}

void mako_native_str_slice_literal(MakoNativeStrSliceValue *result,
                                   const MakoNativeString *values, size_t len) {
    mako_native_str_slice_make(result, len, len);
    for (size_t i = 0; i < len; ++i) {
        result->data[i] = mako_native_string_clone(values[i]);
    }
}

int64_t mako_native_str_slice_len(MakoNativeString *data, size_t len, size_t cap, int64_t owned) {
    (void)data; (void)cap; (void)owned;
    return (int64_t)len;
}

MakoNativeString mako_native_str_slice_get(MakoNativeString *data, size_t len, size_t cap,
                                           int64_t owned, int64_t index) {
    (void)cap; (void)owned;
    if (index < 0 || (uint64_t)index >= len) abort();
    return mako_native_string_clone(data[index]);
}

void mako_native_str_slice_set(MakoNativeString *data, size_t len, size_t cap, int64_t owned,
                               int64_t index, MakoNativeString element) {
    (void)cap; (void)owned;
    if (index < 0 || (uint64_t)index >= len) abort();
    mako_native_string_drop(data[index]);
    data[index] = mako_native_string_clone(element);
}

void mako_native_str_slice_append(MakoNativeStrSliceValue *result, MakoNativeString *data,
                                  size_t len, size_t cap, int64_t owned,
                                  MakoNativeString element) {
    if (owned && len < cap) {
        data[len] = mako_native_string_clone(element);
        *result = (MakoNativeStrSliceValue){data, len + 1, cap, 1};
        return;
    }
    size_t new_cap = cap ? cap * 2 : 1;
    if (new_cap < len + 1) new_cap = len + 1;
    MakoNativeString *new_data = malloc(new_cap * sizeof(*new_data));
    if (!new_data) abort();
    if (len) memcpy(new_data, data, len * sizeof(*new_data));
    new_data[len] = mako_native_string_clone(element);
    if (owned) free(data);
    *result = (MakoNativeStrSliceValue){new_data, len + 1, new_cap, 1};
}

void mako_native_str_slice_slice(MakoNativeStrSliceValue *result, MakoNativeString *data,
                                 size_t len, size_t cap, int64_t owned,
                                 int64_t low, int64_t high, int64_t max) {
    (void)cap; (void)owned; (void)max;
    int64_t length = (int64_t)len;
    if (low < 0) low = 0;
    if (high < 0 || high > length) high = length;
    if (low > length) low = length;
    if (high < low) high = low;
    size_t out_len = (size_t)(high - low);
    mako_native_str_slice_make(result, out_len, out_len);
    for (int64_t i = low; i < high; ++i) {
        result->data[i - low] = mako_native_string_clone(data[i]);
    }
}

void mako_native_str_slice_clone(MakoNativeStrSliceValue *result, MakoNativeString *data,
                                 size_t len, size_t cap, int64_t owned) {
    (void)cap; (void)owned;
    if (data == NULL && len == 0) {
        *result = (MakoNativeStrSliceValue){NULL, 0, 0, 0};
        return;
    }
    mako_native_str_slice_make(result, len, len);
    for (size_t i = 0; i < len; ++i) {
        result->data[i] = mako_native_string_clone(data[i]);
    }
}

void mako_native_str_slice_drop(MakoNativeString *data, size_t len, size_t cap, int64_t owned) {
    (void)cap;
    if (!owned || !data) return;
    /* Inline the immortal/static check so a []string of literals (string_slice
     * bench) does not pay N external drop calls — only free the buffer. */
    for (size_t i = 0; i < len; ++i) {
        if ((int64_t)data[i].len >= 0 && data[i].data) {
            free((void *)data[i].data);
        }
    }
    free(data);
}

// ---- Formatting / interop seeds (value + pointer ABIs) --------------------

MakoNativeString mako_native_int_to_string(int64_t n) {
    char buf[32];
    int written = snprintf(buf, sizeof(buf), "%lld", (long long)n);
    if (written < 0) written = 0;
    return mako_native_string_clone((MakoNativeString){buf, (size_t)written});
}

MakoNativeString *mako_native_int_to_string_ptr(int64_t n) {
    MakoNativeString value = mako_native_int_to_string(n);
    MakoNativeString *out = malloc(sizeof(*out));
    if (!out) abort();
    *out = value;
    return out;
}

MakoNativeString mako_native_bool_to_string(int64_t b) {
    // Match the C backend's f-string / print path, which writes bools as 0/1.
    const char *s = b ? "1" : "0";
    return mako_native_string_clone((MakoNativeString){s, 1});
}

MakoNativeString *mako_native_bool_to_string_ptr(int64_t b) {
    MakoNativeString value = mako_native_bool_to_string(b);
    MakoNativeString *out = malloc(sizeof(*out));
    if (!out) abort();
    *out = value;
    return out;
}

// ---- Host / process builtins ------------------------------------------------

void mako_native_exit(int64_t code) {
    exit((int)code);
}

int64_t mako_native_argc(void) {
    // Populated only if the host main called mako_native_set_args; default 0.
    extern int mako_argc_g;
    return (int64_t)mako_argc_g;
}

// Weak fallback when the full runtime is not linked. The native entry
// (`main`) calls mako_native_set_args(argc, argv) so process args work.
int mako_argc_g __attribute__((weak)) = 0;

void mako_native_set_args(int64_t argc, int64_t argv_ptr) {
    extern int mako_argc_g;
    extern char **mako_argv_g;
    if (argc < 0) {
        argc = 0;
    }
    mako_argc_g = (int)argc;
    mako_argv_g = (char **)(uintptr_t)argv_ptr;
}

void mako_native_sleep_ms(int64_t ms) {
    if (ms <= 0) return;
#if defined(_WIN32)
    // Not used on this host; keep a portable no-op fallback.
    (void)ms;
#else
    struct timespec ts;
    ts.tv_sec = (time_t)(ms / 1000);
    ts.tv_nsec = (long)((ms % 1000) * 1000000L);
    nanosleep(&ts, NULL);
#endif
}

int64_t mako_native_parse_int(MakoNativeString value) {
    size_t nlen = value.data ? mako_str_raw_len(value.len) : 0;
    if (value.data == NULL || nlen == 0) return 0;
    // Ensure NUL-terminated for strtoll.
    char *buf = malloc(nlen + 1);
    if (!buf) abort();
    memcpy(buf, value.data, nlen);
    buf[nlen] = '\0';
    char *end = NULL;
    long long n = strtoll(buf, &end, 10);
    free(buf);
    return (int64_t)n;
}

int64_t mako_native_parse_int_ptr(const MakoNativeString *value) {
    if (!value) return 0;
    return mako_native_parse_int(*value);
}

// Overflow-trapping arithmetic used when `--overflow trap` is selected.
static void mako_native_overflow_trap(const char *op) {
    fprintf(stderr, "integer overflow in %s\n", op ? op : "arithmetic");
    abort();
}

int64_t mako_native_add_i64_trap(int64_t a, int64_t b) {
    int64_t r;
#if defined(__GNUC__) || defined(__clang__)
    if (__builtin_add_overflow(a, b, &r)) mako_native_overflow_trap("add");
#else
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b))
        mako_native_overflow_trap("add");
    r = a + b;
#endif
    return r;
}

int64_t mako_native_sub_i64_trap(int64_t a, int64_t b) {
    int64_t r;
#if defined(__GNUC__) || defined(__clang__)
    if (__builtin_sub_overflow(a, b, &r)) mako_native_overflow_trap("sub");
#else
    if ((b < 0 && a > INT64_MAX + b) || (b > 0 && a < INT64_MIN + b))
        mako_native_overflow_trap("sub");
    r = a - b;
#endif
    return r;
}

int64_t mako_native_mul_i64_trap(int64_t a, int64_t b) {
    int64_t r;
#if defined(__GNUC__) || defined(__clang__)
    if (__builtin_mul_overflow(a, b, &r)) mako_native_overflow_trap("mul");
#else
    if (a != 0 && b != 0 && ((a > 0 && b > 0 && a > INT64_MAX / b) ||
                             (a > 0 && b < 0 && b < INT64_MIN / a) ||
                             (a < 0 && b > 0 && a < INT64_MIN / b) ||
                             (a < 0 && b < 0 && a < INT64_MAX / b)))
        mako_native_overflow_trap("mul");
    r = a * b;
#endif
    return r;
}

// Struct ABI used by the shared-IR backend. A struct value is a heap block of
// scalar fields laid out one 8-byte slot each (offset index*8). The block owns
// no nested heap in the scalar-field increment, so make/clone/drop are a flat
// calloc / memcpy / free. Field loads and stores are emitted inline by codegen.
void *mako_native_struct_make_ptr(int64_t nbytes) {
    void *out = calloc(1, nbytes > 0 ? (size_t)nbytes : 1);
    if (out == NULL) abort();
    return out;
}

void *mako_native_struct_clone_ptr(const void *value, int64_t nbytes) {
    void *out = mako_native_struct_make_ptr(nbytes);
    if (value && nbytes > 0) memcpy(out, value, (size_t)nbytes);
    return out;
}

void mako_native_struct_drop_ptr(void *value) {
    free(value);
}

// ---- map[int]int / map[string]int (pointer ABI for shared IR) ---------------
// Simplified open-addressing tables for the native backend. API mirrors the
// C-runtime surface enough for make / index / set / has / delete / len.

enum { MAKO_NMAP_EMPTY = 0, MAKO_NMAP_FULL = 1, MAKO_NMAP_TOMB = 2 };

/* Auto-shrink after delete: rehash to smaller capacity when tombstones
 * outnumber live entries.  LEN_EXPR is the live-entry count (either
 * *m->lenp or m->len depending on map type). */
#define MAKO_NMAP_MAYBE_SHRINK(m, LEN_EXPR, REHASH_CALL) do { \
    if ((LEN_EXPR) > 0 && (m)->tombs > (LEN_EXPR) * 3 \
        && (m)->cap > 16) { \
        size_t _ncap = 16; \
        size_t _need = ((LEN_EXPR) * 4) | 1; \
        while (_ncap < _need) _ncap *= 2; \
        if (_ncap < (m)->cap) { REHASH_CALL; } \
    } \
} while (0)

/* Hand-C-matched map[int]int header. keys/vals/state/cap are immutable
 * between rehashes. `lenp` points at a separate 1-word allocation so stores
 * to len do not alias header loads (enables LICM of table pointers in the
 * fill loop — critical vs hand-C). grow when *lenp >= (cap*3)/4. */
typedef struct {
    int64_t *keys;
    int64_t *vals;
    uint8_t *state;
    size_t cap;
    size_t *lenp; /* separately allocated; *lenp is entry count */
    /* Tombstones from delete; counted toward growth so a
     * delete/insert cycle cannot fill every slot. */
    size_t tombs;
} MakoNativeMapII;

static inline uint8_t *mako_native_map_ii_state(const MakoNativeMapII *m) {
    return m->state;
}
static inline int64_t *mako_native_map_ii_keys(const MakoNativeMapII *m) {
    return m->keys;
}
static inline int64_t *mako_native_map_ii_vals(const MakoNativeMapII *m) {
    return m->vals;
}
static inline size_t mako_native_map_ii_len(const MakoNativeMapII *m) {
    return m && m->lenp ? *m->lenp : 0;
}
static inline size_t mako_native_map_ii_grow_at(size_t cap) {
    size_t g = (cap * 3) / 4;
    return g < 1 ? 1 : g;
}

typedef struct {
    uint8_t *state;
    MakoNativeString **keys;
    int64_t *vals;
    size_t cap;
    size_t len;
    /* Tombstones from delete; counted toward growth so a
     * delete/insert cycle cannot fill every slot. */
    size_t tombs;
} MakoNativeMapSI;

/* Integer map keys use their own bits as the hash. Open-addressing with a
 * power-of-two table already mixes via the mask; a heavy mixer destroys
 * sequential-key locality (map bench) and is the dominant cost vs hand C.
 * Pathological key sets that share low bits may probe longer — acceptable
 * tradeoff for map[int]* (string keys keep their own hash). */
static inline uint64_t mako_native_hash_i64(int64_t k) {
    return (uint64_t)k;
}

static uint64_t mako_native_hash_str(const MakoNativeString *s) {
    uint64_t h = 14695981039346656037ULL;
    if (!s || !s->data) return h;
    size_t n = mako_str_raw_len(s->len);
    for (size_t i = 0; i < n; ++i) {
        h ^= (uint8_t)s->data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

/* nest_nf_pack / nest_sm_pack: up to 4 nested-struct fields, 16 bits each,
 * in ascending field-index order among bits set in nest_mask. */
static void mako_native_unpack_nest(
    int64_t nest_mask, int64_t nf_pack, int64_t sm_pack,
    int64_t *nf_by_field, int64_t *sm_by_field
) {
    for (int i = 0; i < 62; i++) {
        nf_by_field[i] = 0;
        sm_by_field[i] = 0;
    }
    int j = 0;
    for (int i = 0; i < 62 && j < 4; i++) {
        if (nest_mask & (1LL << i)) {
            nf_by_field[i] = (nf_pack >> (j * 16)) & 0xFFFF;
            sm_by_field[i] = (sm_pack >> (j * 16)) & 0xFFFF;
            j++;
        }
    }
}

/* Content key for map[Struct]V: mix field words (str_mask bit i → string header;
 * nest_mask bit i → nested struct pointer, content-hashed one level deep). */
int64_t mako_native_struct_content_key(
    void *p, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    uint64_t h = 14695981039346656037ULL;
    if (!p || nfields <= 0) return (int64_t)h;
    if (nfields > 62) nfields = 62;
    int64_t nest_nf[62], nest_sm[62];
    mako_native_unpack_nest(nest_mask, nest_nf_pack, nest_sm_pack, nest_nf, nest_sm);
    int64_t *fields = (int64_t *)p;
    for (int64_t i = 0; i < nfields; i++) {
        if (str_mask & (1LL << i)) {
            MakoNativeString *s = (MakoNativeString *)(intptr_t)fields[i];
            uint64_t sh = mako_native_hash_str(s);
            h ^= sh;
            h *= 1099511628211ULL;
        } else if (nest_mask & (1LL << i)) {
            void *nested = (void *)(intptr_t)fields[i];
            /* One level: nested has no further nest packs. */
            int64_t nh = mako_native_struct_content_key(
                nested, nest_nf[i], nest_sm[i], 0, 0, 0
            );
            h ^= (uint64_t)nh;
            h *= 1099511628211ULL;
        } else {
            uint64_t w = (uint64_t)fields[i];
            h ^= w + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
            h *= 1099511628211ULL;
        }
    }
    return (int64_t)h;
}

/* Backward-compatible wrapper (no nest). */
int64_t mako_native_struct_content_key_flat(void *p, int64_t nfields, int64_t str_mask) {
    return mako_native_struct_content_key(p, nfields, str_mask, 0, 0, 0);
}

static void mako_native_map_ii_alloc_tables(MakoNativeMapII *m, size_t cap) {
    m->keys = malloc(cap * sizeof(int64_t));
    m->vals = malloc(cap * sizeof(int64_t));
    m->state = calloc(cap, 1);
    /* Keep existing lenp across rehash; only create on first alloc. */
    if (!m->lenp) {
        m->lenp = calloc(1, sizeof(size_t));
        if (!m->lenp) abort();
    }
    if (!m->keys || !m->vals || !m->state) abort();
    m->cap = cap;
    *m->lenp = 0;
}

static MakoNativeMapII *mako_native_map_ii_new(size_t hint) {
    size_t cap = 8;
    /* Match hand-C / C-backend: size for ~50% load so inserts stay first-try. */
    size_t need = hint ? (hint * 2) : 8;
    if (need < 16) need = 16;
    while (cap < need) cap *= 2;
    MakoNativeMapII *m = calloc(1, sizeof(*m));
    if (!m) abort();
    mako_native_map_ii_alloc_tables(m, cap);
    return m;
}

MakoNativeMapII *mako_native_map_ii_make_ptr(int64_t hint) {
    return mako_native_map_ii_new(hint > 0 ? (size_t)hint : 0);
}

static void mako_native_map_ii_rehash(MakoNativeMapII *m, size_t ncap);

void mako_native_map_ii_set_ptr(MakoNativeMapII *m, int64_t key, int64_t val) {
    if (!m || !m->lenp) abort();
    if (*m->lenp + m->tombs >= mako_native_map_ii_grow_at(m->cap)) {
        mako_native_map_ii_rehash(m, m->cap * 2);
    }
    uint8_t *state = m->state;
    int64_t *keys = m->keys;
    int64_t *vals = m->vals;
    size_t *lenp = m->lenp;
    size_t mask = m->cap - 1;
    size_t i = (size_t)(mako_native_hash_i64(key) & mask);
    size_t first_tomb = (size_t)-1;
    for (;;) {
        uint8_t st = state[i];
        if (st == MAKO_NMAP_EMPTY) {
            size_t slot = first_tomb != (size_t)-1 ? first_tomb : i;
            if (first_tomb != (size_t)-1 && m->tombs) m->tombs--;
            state[slot] = MAKO_NMAP_FULL;
            keys[slot] = key;
            vals[slot] = val;
            (*lenp)++;
            return;
        }
        if (st == MAKO_NMAP_TOMB) {
            if (first_tomb == (size_t)-1) first_tomb = i;
        } else if (keys[i] == key) {
            vals[i] = val;
            return;
        }
        i = (i + 1) & mask;
    }
}

static void mako_native_map_ii_rehash(MakoNativeMapII *m, size_t ncap) {
    int64_t *okeys = m->keys;
    int64_t *ovals = m->vals;
    uint8_t *ostate = m->state;
    size_t ocap = m->cap;
    /* ncap is the requested new capacity (typically old_cap*2). */
    size_t cap = 8;
    while (cap < ncap) cap *= 2;
    if (cap < ocap * 2) cap = ocap * 2;
    mako_native_map_ii_alloc_tables(m, cap);
    uint8_t *state = m->state;
    int64_t *keys = m->keys;
    int64_t *vals = m->vals;
    for (size_t i = 0; i < ocap; ++i) {
        if (ostate[i] != MAKO_NMAP_FULL) continue;
        int64_t key = okeys[i];
        int64_t val = ovals[i];
        size_t j = (size_t)(mako_native_hash_i64(key) & (m->cap - 1));
        while (state[j] == MAKO_NMAP_FULL) {
            j = (j + 1) & (m->cap - 1);
        }
        state[j] = MAKO_NMAP_FULL;
        keys[j] = key;
        vals[j] = val;
        (*m->lenp)++;
    }
    free(okeys);
    free(ovals);
    free(ostate);
}

int64_t mako_native_map_ii_get_ptr(const MakoNativeMapII *m, int64_t key) {
    if (!m || !m->cap || !m->state) return 0;
    uint8_t *state = m->state;
    int64_t *keys = m->keys;
    int64_t *vals = m->vals;
    size_t mask = m->cap - 1;
    size_t i = (size_t)(mako_native_hash_i64(key) & mask);
    for (;;) {
        uint8_t st = state[i];
        if (st == MAKO_NMAP_FULL) {
            if (keys[i] == key) return vals[i];
        } else if (st == MAKO_NMAP_EMPTY) {
            return 0;
        }
        i = (i + 1) & mask;
    }
}

int64_t mako_native_map_ii_has_ptr(const MakoNativeMapII *m, int64_t key) {
    if (!m || !m->cap || !m->state) return 0;
    uint8_t *state = m->state;
    int64_t *keys = m->keys;
    size_t mask = m->cap - 1;
    size_t i = (size_t)(mako_native_hash_i64(key) & mask);
    for (;;) {
        uint8_t st = state[i];
        if (st == MAKO_NMAP_FULL) {
            if (keys[i] == key) return 1;
        } else if (st == MAKO_NMAP_EMPTY) {
            return 0;
        }
        i = (i + 1) & mask;
    }
}

void mako_native_map_ii_delete_ptr(MakoNativeMapII *m, int64_t key) {
    if (!m || !m->cap || !m->state) return;
    uint8_t *state = m->state;
    int64_t *keys = m->keys;
    size_t mask = m->cap - 1;
    size_t i = (size_t)(mako_native_hash_i64(key) & mask);
    for (;;) {
        uint8_t st = state[i];
        if (st == MAKO_NMAP_EMPTY) return;
        if (st == MAKO_NMAP_FULL && keys[i] == key) {
            state[i] = MAKO_NMAP_TOMB;
            (*m->lenp)--;
            m->tombs++;
            MAKO_NMAP_MAYBE_SHRINK(m, *m->lenp, mako_native_map_ii_rehash(m, _ncap));
            return;
        }
        i = (i + 1) & mask;
    }
}

int64_t mako_native_map_ii_len_ptr(const MakoNativeMapII *m) {
    return (int64_t)mako_native_map_ii_len(m);
}

/* map[Struct]V: keys are owned struct pointers; bucket by content hash, match by content. */
static int mako_native_struct_key_eq(
    void *a, void *b, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    if (nfields < 0 || nfields > 62) return 0;
    int64_t nest_nf[62], nest_sm[62];
    mako_native_unpack_nest(nest_mask, nest_nf_pack, nest_sm_pack, nest_nf, nest_sm);
    int64_t *fa = (int64_t *)a;
    int64_t *fb = (int64_t *)b;
    for (int64_t i = 0; i < nfields; i++) {
        if (str_mask & (1LL << i)) {
            MakoNativeString *sa = (MakoNativeString *)(intptr_t)fa[i];
            MakoNativeString *sb = (MakoNativeString *)(intptr_t)fb[i];
            if (!mako_native_str_content_eq(sa, sb)) return 0;
        } else if (nest_mask & (1LL << i)) {
            void *na = (void *)(intptr_t)fa[i];
            void *nb = (void *)(intptr_t)fb[i];
            if (!mako_native_struct_key_eq(na, nb, nest_nf[i], nest_sm[i], 0, 0, 0))
                return 0;
        } else if (fa[i] != fb[i]) {
            return 0;
        }
    }
    return 1;
}

/* Clone field words; deep-clone strings and one level of nested struct keys. */
static void *mako_native_struct_key_clone(
    void *key, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (!key || nfields <= 0) return NULL;
    if (nfields > 62) nfields = 62;
    size_t bytes = (size_t)nfields * sizeof(int64_t);
    int64_t *out = (int64_t *)malloc(bytes);
    if (!out) abort();
    int64_t nest_nf[62], nest_sm[62];
    mako_native_unpack_nest(nest_mask, nest_nf_pack, nest_sm_pack, nest_nf, nest_sm);
    int64_t *in = (int64_t *)key;
    for (int64_t i = 0; i < nfields; i++) {
        if (str_mask & (1LL << i)) {
            MakoNativeString *s = (MakoNativeString *)(intptr_t)in[i];
            out[i] = (int64_t)(intptr_t)mako_native_string_clone_ptr(s);
        } else if (nest_mask & (1LL << i)) {
            void *nested = (void *)(intptr_t)in[i];
            out[i] = (int64_t)(intptr_t)mako_native_struct_key_clone(
                nested, nest_nf[i], nest_sm[i], 0, 0, 0
            );
        } else {
            out[i] = in[i];
        }
    }
    return out;
}

/* Release a key produced by mako_native_struct_key_clone. */
static void mako_native_struct_key_free(
    void *key, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (!key || nfields <= 0) return;
    if (nfields > 62) nfields = 62;
    int64_t nest_nf[62], nest_sm[62];
    mako_native_unpack_nest(nest_mask, nest_nf_pack, nest_sm_pack, nest_nf, nest_sm);
    int64_t *in = (int64_t *)key;
    for (int64_t i = 0; i < nfields; i++) {
        if (str_mask & (1LL << i)) {
            mako_native_string_drop_ptr((MakoNativeString *)(intptr_t)in[i]);
        } else if (nest_mask & (1LL << i)) {
            mako_native_struct_key_free(
                (void *)(intptr_t)in[i], nest_nf[i], nest_sm[i], 0, 0, 0
            );
        }
    }
    free(key);
}

void mako_native_struct_drop_typed(
    void *value, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    mako_native_struct_key_free(
        value, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
    );
}

typedef struct {
    void **data;
    size_t len;
    size_t cap;
    int64_t owned;
} MakoNativeStructSlice;

typedef void (*MakoNativeIfaceDrop)(void *);

typedef struct {
    int64_t tag;
    void *data;
    MakoNativeIfaceDrop drop;
    _Atomic size_t refs;
} MakoNativeIface;

void *mako_native_iface_box(int64_t tag, void *data, MakoNativeIfaceDrop drop) {
    MakoNativeIface *b = (MakoNativeIface *)malloc(sizeof(MakoNativeIface));
    if (!b) abort();
    b->tag = tag;
    b->data = data;
    b->drop = drop;
    atomic_init(&b->refs, 1);
    return b;
}

void *mako_native_iface_clone(void *box) {
    MakoNativeIface *b = (MakoNativeIface *)box;
    if (b) atomic_fetch_add_explicit(&b->refs, 1, memory_order_relaxed);
    return box;
}

int64_t mako_native_iface_tag(void *box) {
    return box ? ((MakoNativeIface *)box)->tag : 0;
}

void *mako_native_iface_data(void *box) {
    return box ? ((MakoNativeIface *)box)->data : NULL;
}

void mako_native_iface_drop(void *box) {
    MakoNativeIface *b = (MakoNativeIface *)box;
    if (!b) return;
    if (atomic_fetch_sub_explicit(&b->refs, 1, memory_order_acq_rel) != 1) return;
    if (b->drop) b->drop(b->data);
    free(box);
}

typedef struct {
    MakoNativeString *method;
    MakoNativeString *path;
    MakoNativeString *body;
} MakoNativeHttpRequest;

int64_t mako_native_http_request_clone_ptr(int64_t h) {
    const MakoNativeHttpRequest *src = (const MakoNativeHttpRequest *)(intptr_t)h;
    if (!src) return 0;
    MakoNativeHttpRequest *box = (MakoNativeHttpRequest *)calloc(1, sizeof(*box));
    if (!box) abort();
    box->method = mako_native_string_clone_ptr(src->method);
    box->path = mako_native_string_clone_ptr(src->path);
    box->body = mako_native_string_clone_ptr(src->body);
    return (int64_t)(intptr_t)box;
}

int64_t mako_native_http_request_eq_ptr(int64_t a, int64_t b) {
    MakoNativeHttpRequest *left = (MakoNativeHttpRequest *)(intptr_t)a;
    MakoNativeHttpRequest *right = (MakoNativeHttpRequest *)(intptr_t)b;
    if (left == right) return 1;
    if (!left || !right) return 0;
    return left->method && right->method &&
           left->path && right->path &&
           left->body && right->body &&
           mako_native_string_equal_ptr(left->method, right->method) &&
           mako_native_string_equal_ptr(left->path, right->path) &&
           mako_native_string_equal_ptr(left->body, right->body);
}

void mako_native_http_request_drop_ptr(int64_t h) {
    MakoNativeHttpRequest *box = (MakoNativeHttpRequest *)(intptr_t)h;
    if (!box) return;
    mako_native_string_drop_ptr(box->method);
    mako_native_string_drop_ptr(box->path);
    mako_native_string_drop_ptr(box->body);
    free(box);
}

MakoNativeString *mako_native_http_request_method_ptr(int64_t h) {
    MakoNativeHttpRequest *b = (MakoNativeHttpRequest *)(intptr_t)h;
    if (!b || !b->method) return mako_native_string_literal_ptr("", 0);
    return mako_native_string_clone_ptr(b->method);
}

MakoNativeString *mako_native_http_request_path_ptr(int64_t h) {
    MakoNativeHttpRequest *b = (MakoNativeHttpRequest *)(intptr_t)h;
    if (!b || !b->path) return mako_native_string_literal_ptr("", 0);
    return mako_native_string_clone_ptr(b->path);
}

MakoNativeString *mako_native_http_request_body_ptr(int64_t h) {
    MakoNativeHttpRequest *b = (MakoNativeHttpRequest *)(intptr_t)h;
    if (!b || !b->body) return mako_native_string_literal_ptr("", 0);
    return mako_native_string_clone_ptr(b->body);
}

MakoNativeStructSlice *mako_native_struct_slice_clone_ptr(
    const MakoNativeStructSlice *in, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (!in) return NULL;
    MakoNativeStructSlice *out = calloc(1, sizeof(*out));
    if (!out) abort();
    out->data = calloc(in->len, sizeof(*out->data));
    if (in->len && !out->data) abort();
    out->len = in->len;
    out->cap = in->len;
    out->owned = 1;
    for (size_t i = 0; i < in->len; ++i) {
        out->data[i] = mako_native_struct_key_clone(
            in->data[i], nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
        );
    }
    return out;
}

void mako_native_struct_slice_drop_ptr(
    MakoNativeStructSlice *slice, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (!slice) return;
    if (slice->owned && slice->data) {
        for (size_t i = 0; i < slice->len; ++i) {
            mako_native_struct_key_free(
                slice->data[i], nfields, str_mask,
                nest_mask, nest_nf_pack, nest_sm_pack
            );
        }
        free(slice->data);
    }
    free(slice);
}

void *(*mako_native_chan_clone_hook)(void *) = NULL;
void (*mako_native_chan_drop_hook)(void *) = NULL;

/* Value kinds for content-keyed maps:
 * 0 scalar/shared handle, 1 string, 2 struct, 3 []int, 4 []string,
 * 5 []float, 6 []struct, 7 interface, 8 HTTP request. */
static void mako_native_struct_map_value_drop(
    int64_t value, int64_t kind, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (!value) return;
    switch (kind) {
        case 1:
            mako_native_string_drop_ptr((MakoNativeString *)(intptr_t)value);
            break;
        case 2:
            mako_native_struct_key_free(
                (void *)(intptr_t)value, nfields, str_mask,
                nest_mask, nest_nf_pack, nest_sm_pack
            );
            break;
        case 3:
            mako_native_int_slice_drop_ptr((MakoNativeIntSlice *)(intptr_t)value);
            break;
        case 4:
            mako_native_string_slice_drop_ptr((MakoNativeStringSlice *)(intptr_t)value);
            break;
        case 5:
            mako_native_float_slice_drop_ptr((MakoNativeFloatSlice *)(intptr_t)value);
            break;
        case 6: {
            mako_native_struct_slice_drop_ptr(
                (MakoNativeStructSlice *)(intptr_t)value, nfields, str_mask,
                nest_mask, nest_nf_pack, nest_sm_pack
            );
            break;
        }
        case 7:
            mako_native_iface_drop((void *)(intptr_t)value);
            break;
        case 8:
            mako_native_http_request_drop_ptr(value);
            break;
        case 12:
            mako_native_byte_slice_drop_ptr((MakoNativeByteSlice *)(intptr_t)value);
            break;
        case 9:
        case 10:
        case 11:
            if (mako_native_chan_drop_hook) mako_native_chan_drop_hook((void *)(intptr_t)value);
            break;
        default:
            break;
    }
}

static int64_t mako_native_struct_map_value_clone(
    int64_t value, int64_t kind, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (!value) return 0;
    switch (kind) {
        case 1:
            return (int64_t)(intptr_t)mako_native_string_clone_ptr(
                (MakoNativeString *)(intptr_t)value
            );
        case 2:
            return (int64_t)(intptr_t)mako_native_struct_key_clone(
                (void *)(intptr_t)value, nfields, str_mask,
                nest_mask, nest_nf_pack, nest_sm_pack
            );
        case 3:
            return (int64_t)(intptr_t)mako_native_int_slice_clone_ptr(
                (MakoNativeIntSlice *)(intptr_t)value
            );
        case 4:
            return (int64_t)(intptr_t)mako_native_string_slice_clone_ptr(
                (MakoNativeStringSlice *)(intptr_t)value
            );
        case 5:
            return (int64_t)(intptr_t)mako_native_float_slice_clone_ptr(
                (MakoNativeFloatSlice *)(intptr_t)value
            );
        case 6: {
            return (int64_t)(intptr_t)mako_native_struct_slice_clone_ptr(
                (MakoNativeStructSlice *)(intptr_t)value, nfields, str_mask,
                nest_mask, nest_nf_pack, nest_sm_pack
            );
        }
        case 12:
            return (int64_t)(intptr_t)mako_native_byte_slice_clone_ptr(
                (MakoNativeByteSlice *)(intptr_t)value
            );
        case 7:
            return (int64_t)(intptr_t)mako_native_iface_clone(
                (void *)(intptr_t)value
            );
        case 8:
            return mako_native_http_request_clone_ptr(value);
        case 9:
        case 10:
        case 11:
            return mako_native_chan_clone_hook
                ? (int64_t)(intptr_t)mako_native_chan_clone_hook((void *)(intptr_t)value)
                : value;
        default:
            return value;
    }
}

MakoNativeStructSlice *mako_native_ptr_slice_clone_typed(
    const MakoNativeStructSlice *in, int64_t value_kind,
    int64_t nfields, int64_t str_mask, int64_t nest_mask,
    int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (!in) return NULL;
    MakoNativeStructSlice *out = calloc(1, sizeof(*out));
    if (!out) abort();
    out->data = calloc(in->len, sizeof(*out->data));
    if (in->len && !out->data) abort();
    out->len = in->len;
    out->cap = in->len;
    out->owned = 1;
    for (size_t i = 0; i < in->len; ++i) {
        out->data[i] = (void *)(intptr_t)mako_native_struct_map_value_clone(
            (int64_t)(intptr_t)in->data[i], value_kind, nfields, str_mask,
            nest_mask, nest_nf_pack, nest_sm_pack
        );
    }
    return out;
}

void mako_native_ptr_slice_drop_typed(
    MakoNativeStructSlice *slice, int64_t value_kind,
    int64_t nfields, int64_t str_mask, int64_t nest_mask,
    int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (!slice) return;
    if (slice->owned && slice->data) {
        for (size_t i = 0; i < slice->len; ++i) {
            mako_native_struct_map_value_drop(
                (int64_t)(intptr_t)slice->data[i], value_kind, nfields, str_mask,
                nest_mask, nest_nf_pack, nest_sm_pack
            );
        }
        free(slice->data);
    }
    free(slice);
}

/* Struct keys bucket by content hash, so growth cannot reuse
 * mako_native_map_ii_rehash — that re-buckets by the raw key-pointer word and
 * strands every entry where lookups can no longer find it. Move the already
 * cloned key pointers into fresh tables using the content hash. */
static void mako_native_map_struct_key_rehash(
    MakoNativeMapII *m, size_t ncap, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    int64_t *okeys = m->keys;
    int64_t *ovals = m->vals;
    uint8_t *ostate = m->state;
    size_t ocap = m->cap;
    size_t cap = 8;
    while (cap < ncap) cap *= 2;
    if (cap < ocap * 2) cap = ocap * 2;
    mako_native_map_ii_alloc_tables(m, cap);
    m->tombs = 0;
    for (size_t i = 0; i < ocap; ++i) {
        if (ostate[i] != MAKO_NMAP_FULL) continue;
        int64_t hk = mako_native_struct_content_key(
            (void *)(intptr_t)okeys[i], nfields, str_mask,
            nest_mask, nest_nf_pack, nest_sm_pack
        );
        size_t j = (size_t)(mako_native_hash_i64(hk) & (m->cap - 1));
        while (m->state[j] == MAKO_NMAP_FULL) j = (j + 1) & (m->cap - 1);
        m->state[j] = MAKO_NMAP_FULL;
        m->keys[j] = okeys[i];
        m->vals[j] = ovals[i];
        (*m->lenp)++;
    }
    free(okeys);
    free(ovals);
    free(ostate);
}

void mako_native_map_struct_key_set_ptr(
    MakoNativeMapII *m, void *key, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack, int64_t val,
    int64_t val_kind, int64_t val_nfields, int64_t val_str_mask,
    int64_t val_nest_mask, int64_t val_nest_nf_pack, int64_t val_nest_sm_pack
) {
    if (!m || !key || !m->lenp) abort();
    if (*m->lenp + m->tombs >= mako_native_map_ii_grow_at(m->cap)) {
        mako_native_map_struct_key_rehash(
            m, m->cap * 2, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
        );
    }
    uint8_t *state = mako_native_map_ii_state(m);
    int64_t *keys = mako_native_map_ii_keys(m);
    int64_t *vals = mako_native_map_ii_vals(m);
    int64_t hk = mako_native_struct_content_key(
        key, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
    );
    size_t i = (size_t)(mako_native_hash_i64(hk) & (m->cap - 1));
    size_t first_tomb = (size_t)-1;
    for (size_t n = 0; n < m->cap; ++n) {
        if (state[i] == MAKO_NMAP_EMPTY) {
            size_t slot = first_tomb != (size_t)-1 ? first_tomb : i;
            if (first_tomb != (size_t)-1 && m->tombs) m->tombs--;
            state[slot] = MAKO_NMAP_FULL;
            keys[slot] = (int64_t)(intptr_t)mako_native_struct_key_clone(
                key, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
            );
            vals[slot] = val;
            (*m->lenp)++;
            return;
        }
        if (state[i] == MAKO_NMAP_TOMB && first_tomb == (size_t)-1) first_tomb = i;
        if (state[i] == MAKO_NMAP_FULL) {
            void *exist = (void *)(intptr_t)keys[i];
            if (mako_native_struct_key_eq(
                    exist, key, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
                )) {
                mako_native_struct_map_value_drop(
                    vals[i], val_kind, val_nfields, val_str_mask,
                    val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
                );
                vals[i] = val;
                return;
            }
        }
        i = (i + 1) & (m->cap - 1);
    }
    abort();
}

int64_t mako_native_map_struct_key_get_ptr(
    const MakoNativeMapII *m, void *key, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (!m || !m->cap || !m->state || !key) return 0;
    uint8_t *state = mako_native_map_ii_state(m);
    int64_t *keys = mako_native_map_ii_keys(m);
    int64_t *vals = mako_native_map_ii_vals(m);
    int64_t hk = mako_native_struct_content_key(
        key, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
    );
    size_t i = (size_t)(mako_native_hash_i64(hk) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (state[i] == MAKO_NMAP_EMPTY) return 0;
        if (state[i] == MAKO_NMAP_FULL) {
            void *exist = (void *)(intptr_t)keys[i];
            if (mako_native_struct_key_eq(
                    exist, key, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
                ))
                return vals[i];
        }
        i = (i + 1) & (m->cap - 1);
    }
    return 0;
}

int64_t mako_native_map_struct_key_has_ptr(
    const MakoNativeMapII *m, void *key, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (!m || !m->cap || !m->state || !key) return 0;
    uint8_t *state = mako_native_map_ii_state(m);
    int64_t *keys = mako_native_map_ii_keys(m);
    int64_t hk = mako_native_struct_content_key(
        key, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
    );
    size_t i = (size_t)(mako_native_hash_i64(hk) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (state[i] == MAKO_NMAP_EMPTY) return 0;
        if (state[i] == MAKO_NMAP_FULL) {
            void *exist = (void *)(intptr_t)keys[i];
            if (mako_native_struct_key_eq(
                    exist, key, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
                ))
                return 1;
        }
        i = (i + 1) & (m->cap - 1);
    }
    return 0;
}

void mako_native_map_struct_key_delete_ptr(
    MakoNativeMapII *m, void *key, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack,
    int64_t val_kind, int64_t val_nfields, int64_t val_str_mask,
    int64_t val_nest_mask, int64_t val_nest_nf_pack, int64_t val_nest_sm_pack
) {
    if (!m || !m->cap || !m->state || !key) return;
    uint8_t *state = mako_native_map_ii_state(m);
    int64_t *keys = mako_native_map_ii_keys(m);
    int64_t *vals = mako_native_map_ii_vals(m);
    int64_t hk = mako_native_struct_content_key(
        key, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
    );
    size_t i = (size_t)(mako_native_hash_i64(hk) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (state[i] == MAKO_NMAP_EMPTY) return;
        if (state[i] == MAKO_NMAP_FULL) {
            void *exist = (void *)(intptr_t)keys[i];
            if (mako_native_struct_key_eq(
                    exist, key, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
                )) {
                mako_native_struct_key_free(
                    exist, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
                );
                mako_native_struct_map_value_drop(
                    vals[i], val_kind, val_nfields, val_str_mask,
                    val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
                );
                keys[i] = 0;
                vals[i] = 0;
                state[i] = MAKO_NMAP_TOMB;
                (*m->lenp)--;
                m->tombs++;
                if (*m->lenp > 0 && m->tombs > *m->lenp * 3 && m->cap > 16) {
                    size_t sc = 16;
                    size_t sn = (*m->lenp * 4) | 1;
                    while (sc < sn) sc *= 2;
                    if (sc < m->cap)
                        mako_native_map_struct_key_rehash(
                            m, sc, nfields, str_mask,
                            nest_mask, nest_nf_pack, nest_sm_pack
                        );
                }
                return;
            }
        }
        i = (i + 1) & (m->cap - 1);
    }
}

/* Clone / copy / equal for content-keyed struct maps. */
MakoNativeMapII *mako_native_map_struct_key_clone_ptr(
    const MakoNativeMapII *m, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack,
    int64_t val_kind, int64_t val_nfields, int64_t val_str_mask,
    int64_t val_nest_mask, int64_t val_nest_nf_pack, int64_t val_nest_sm_pack
) {
    if (!m) return NULL;
    size_t len = mako_native_map_ii_len(m);
    uint8_t *state = mako_native_map_ii_state(m);
    int64_t *keys = mako_native_map_ii_keys(m);
    int64_t *vals = mako_native_map_ii_vals(m);
    MakoNativeMapII *n = mako_native_map_ii_new(len);
    for (size_t i = 0; i < m->cap; ++i) {
        if (state[i] == MAKO_NMAP_FULL) {
            void *k = (void *)(intptr_t)keys[i];
            int64_t value = mako_native_struct_map_value_clone(
                vals[i], val_kind, val_nfields, val_str_mask,
                val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
            );
            mako_native_map_struct_key_set_ptr(
                n, k, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack, value,
                val_kind, val_nfields, val_str_mask,
                val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
            );
        }
    }
    return n;
}

void mako_native_maps_copy_struct_key(
    MakoNativeMapII *dst, const MakoNativeMapII *src, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack,
    int64_t val_kind, int64_t val_nfields, int64_t val_str_mask,
    int64_t val_nest_mask, int64_t val_nest_nf_pack, int64_t val_nest_sm_pack
) {
    if (dst && dst->state) {
        uint8_t *st = mako_native_map_ii_state(dst);
        int64_t *dk = mako_native_map_ii_keys(dst);
        int64_t *dv = mako_native_map_ii_vals(dst);
        for (size_t i = 0; i < dst->cap; ++i) {
            if (st[i] == MAKO_NMAP_FULL) {
                mako_native_struct_key_free(
                    (void *)(intptr_t)dk[i], nfields, str_mask,
                    nest_mask, nest_nf_pack, nest_sm_pack
                );
                mako_native_struct_map_value_drop(
                    dv[i], val_kind, val_nfields, val_str_mask,
                    val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
                );
                dk[i] = 0;
                dv[i] = 0;
            }
            st[i] = MAKO_NMAP_EMPTY;
        }
        if (dst->lenp) *dst->lenp = 0;
        dst->tombs = 0;
    }
    if (!src || !dst) return;
    uint8_t *state = mako_native_map_ii_state(src);
    int64_t *keys = mako_native_map_ii_keys(src);
    int64_t *vals = mako_native_map_ii_vals(src);
    for (size_t i = 0; i < src->cap; ++i) {
        if (state[i] == MAKO_NMAP_FULL) {
            void *k = (void *)(intptr_t)keys[i];
            int64_t value = mako_native_struct_map_value_clone(
                vals[i], val_kind, val_nfields, val_str_mask,
                val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
            );
            mako_native_map_struct_key_set_ptr(
                dst, k, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack, value,
                val_kind, val_nfields, val_str_mask,
                val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
            );
        }
    }
}

void mako_native_maps_clear_struct_key(
    MakoNativeMapII *m, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack,
    int64_t val_kind, int64_t val_nfields, int64_t val_str_mask,
    int64_t val_nest_mask, int64_t val_nest_nf_pack, int64_t val_nest_sm_pack
) {
    if (!m || !m->state) return;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL) {
            mako_native_struct_key_free(
                (void *)(intptr_t)m->keys[i], nfields, str_mask,
                nest_mask, nest_nf_pack, nest_sm_pack
            );
            mako_native_struct_map_value_drop(
                m->vals[i], val_kind, val_nfields, val_str_mask,
                val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
            );
        }
        m->keys[i] = 0;
        m->vals[i] = 0;
        m->state[i] = MAKO_NMAP_EMPTY;
    }
    if (m->lenp) *m->lenp = 0;
    m->tombs = 0;
}

static int64_t mako_native_struct_map_value_eq(
    int64_t a, int64_t b, int64_t kind, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    switch (kind) {
        case 1:
            return mako_native_str_content_eq(
                (MakoNativeString *)(intptr_t)a,
                (MakoNativeString *)(intptr_t)b
            );
        case 2:
            return mako_native_struct_key_eq(
                (void *)(intptr_t)a, (void *)(intptr_t)b, nfields, str_mask,
                nest_mask, nest_nf_pack, nest_sm_pack
            );
        case 3: {
            MakoNativeIntSlice *sa = (MakoNativeIntSlice *)(intptr_t)a;
            MakoNativeIntSlice *sb = (MakoNativeIntSlice *)(intptr_t)b;
            return sa->len == sb->len &&
                   (!sa->len || memcmp(sa->data, sb->data, sa->len * sizeof(*sa->data)) == 0);
        }
        case 4: {
            MakoNativeStringSlice *sa = (MakoNativeStringSlice *)(intptr_t)a;
            MakoNativeStringSlice *sb = (MakoNativeStringSlice *)(intptr_t)b;
            if (sa->len != sb->len) return 0;
            for (size_t i = 0; i < sa->len; ++i) {
                if (!mako_native_str_content_eq(sa->data[i], sb->data[i])) return 0;
            }
            return 1;
        }
        case 5: {
            MakoNativeFloatSlice *sa = (MakoNativeFloatSlice *)(intptr_t)a;
            MakoNativeFloatSlice *sb = (MakoNativeFloatSlice *)(intptr_t)b;
            if (sa->len != sb->len) return 0;
            for (size_t i = 0; i < sa->len; ++i) {
                if (sa->data[i] != sb->data[i]) return 0;
            }
            return 1;
        }
        case 6: {
            MakoNativeStructSlice *sa = (MakoNativeStructSlice *)(intptr_t)a;
            MakoNativeStructSlice *sb = (MakoNativeStructSlice *)(intptr_t)b;
            if (sa->len != sb->len) return 0;
            for (size_t i = 0; i < sa->len; ++i) {
                if (!mako_native_struct_key_eq(
                        sa->data[i], sb->data[i], nfields, str_mask,
                        nest_mask, nest_nf_pack, nest_sm_pack
                    ))
                    return 0;
            }
            return 1;
        }
        case 8:
            return mako_native_http_request_eq_ptr(a, b);
        default:
            return 0;
    }
}

int64_t mako_native_maps_equal_struct_key(
    const MakoNativeMapII *a,
    const MakoNativeMapII *b,
    int64_t nfields,
    int64_t str_mask,
    int64_t nest_mask,
    int64_t nest_nf_pack,
    int64_t nest_sm_pack,
    int64_t val_kind,
    int64_t val_nfields,
    int64_t val_str_mask,
    int64_t val_nest_mask,
    int64_t val_nest_nf_pack,
    int64_t val_nest_sm_pack
) {
    if (!a || !b) return a == b ? 1 : 0;
    if (mako_native_map_ii_len(a) != mako_native_map_ii_len(b)) return 0;
    uint8_t *astate = mako_native_map_ii_state(a);
    int64_t *akeys = mako_native_map_ii_keys(a);
    int64_t *avals = mako_native_map_ii_vals(a);
    for (size_t i = 0; i < a->cap; ++i) {
        if (astate[i] != MAKO_NMAP_FULL) continue;
        void *k = (void *)(intptr_t)akeys[i];
        if (!mako_native_map_struct_key_has_ptr(
                b, k, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
            ))
            return 0;
        int64_t va = avals[i];
        int64_t vb = mako_native_map_struct_key_get_ptr(
            b, k, nfields, str_mask, nest_mask, nest_nf_pack, nest_sm_pack
        );
        if (!mako_native_struct_map_value_eq(
                va, vb, val_kind, val_nfields, val_str_mask,
                val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
            )) {
            return 0;
        }
    }
    return 1;
}

void mako_native_map_struct_key_drop_ptr(
    MakoNativeMapII *m, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack,
    int64_t val_kind, int64_t val_nfields, int64_t val_str_mask,
    int64_t val_nest_mask, int64_t val_nest_nf_pack, int64_t val_nest_sm_pack
) {
    if (!m) return;
    if (m->state) {
        for (size_t i = 0; i < m->cap; ++i) {
            if (m->state[i] == MAKO_NMAP_FULL) {
                mako_native_struct_key_free(
                    (void *)(intptr_t)m->keys[i], nfields, str_mask,
                    nest_mask, nest_nf_pack, nest_sm_pack
                );
                mako_native_struct_map_value_drop(
                    m->vals[i], val_kind, val_nfields, val_str_mask,
                    val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
                );
            }
        }
    }
    free(m->keys);
    free(m->vals);
    free(m->state);
    free(m->lenp);
    free(m);
}

void mako_native_map_ii_drop_ptr(MakoNativeMapII *m) {
    if (!m) return;
    free(m->keys);
    free(m->vals);
    free(m->state);
    free(m->lenp);
    free(m);
}

MakoNativeMapII *mako_native_map_ii_clone_ptr(const MakoNativeMapII *m) {
    if (!m) return NULL;
    size_t len = mako_native_map_ii_len(m);
    uint8_t *state = mako_native_map_ii_state(m);
    int64_t *keys = mako_native_map_ii_keys(m);
    int64_t *vals = mako_native_map_ii_vals(m);
    MakoNativeMapII *n = mako_native_map_ii_new(len);
    for (size_t i = 0; i < m->cap; ++i) {
        if (state[i] == MAKO_NMAP_FULL)
            mako_native_map_ii_set_ptr(n, keys[i], vals[i]);
    }
    return n;
}

static MakoNativeMapSI *mako_native_map_si_new(size_t hint) {
    size_t cap = 8;
    while (cap < hint * 2 + 8) cap *= 2;
    MakoNativeMapSI *m = calloc(1, sizeof(*m));
    if (!m) abort();
    m->state = calloc(cap, 1);
    m->keys = calloc(cap, sizeof(*m->keys));
    m->vals = calloc(cap, sizeof(int64_t));
    if (!m->state || !m->keys || !m->vals) abort();
    m->cap = cap; m->len = 0;
    return m;
}

MakoNativeMapSI *mako_native_map_si_make_ptr(int64_t hint) {
    return mako_native_map_si_new(hint > 0 ? (size_t)hint : 0);
}

static void mako_native_map_si_rehash(MakoNativeMapSI *m, size_t ncap);

void mako_native_map_si_set_ptr(MakoNativeMapSI *m, MakoNativeString *key, int64_t val) {
    if (!m) abort();
    if ((m->len + m->tombs) * 10 >= m->cap * 7) mako_native_map_si_rehash(m, m->cap * 2);
    size_t i = (size_t)(mako_native_hash_str(key) & (m->cap - 1));
    size_t first_tomb = (size_t)-1;
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) {
            size_t slot = first_tomb != (size_t)-1 ? first_tomb : i;
            if (first_tomb != (size_t)-1 && m->tombs) m->tombs--;
            m->state[slot] = MAKO_NMAP_FULL;
            m->keys[slot] = mako_native_string_clone_ptr(key);
            m->vals[slot] = val;
            m->len++;
            return;
        }
        if (m->state[i] == MAKO_NMAP_TOMB && first_tomb == (size_t)-1) first_tomb = i;
        if (m->state[i] == MAKO_NMAP_FULL &&
            mako_native_str_content_eq(m->keys[i], key)) {
            m->vals[i] = val;
            return;
        }
        i = (i + 1) & (m->cap - 1);
    }
    abort();
}

static void mako_native_map_si_rehash(MakoNativeMapSI *m, size_t ncap) {
    MakoNativeMapSI *n = mako_native_map_si_new(ncap / 2);
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            mako_native_map_si_set_ptr(n, m->keys[i], m->vals[i]);
    }
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL) mako_native_string_drop_ptr(m->keys[i]);
    }
    free(m->state); free(m->keys); free(m->vals);
    *m = *n; free(n);
}

int64_t mako_native_map_si_get_ptr(const MakoNativeMapSI *m, MakoNativeString *key) {
    if (!m || !m->cap) return 0;
    size_t i = (size_t)(mako_native_hash_str(key) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) return 0;
        if (m->state[i] == MAKO_NMAP_FULL && mako_native_str_content_eq(m->keys[i], key))
            return m->vals[i];
        i = (i + 1) & (m->cap - 1);
    }
    return 0;
}

int64_t mako_native_map_si_has_ptr(const MakoNativeMapSI *m, MakoNativeString *key) {
    if (!m || !m->cap) return 0;
    size_t i = (size_t)(mako_native_hash_str(key) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) return 0;
        if (m->state[i] == MAKO_NMAP_FULL && mako_native_str_content_eq(m->keys[i], key))
            return 1;
        i = (i + 1) & (m->cap - 1);
    }
    return 0;
}

void mako_native_map_si_delete_ptr(MakoNativeMapSI *m, MakoNativeString *key) {
    if (!m || !m->cap) return;
    size_t i = (size_t)(mako_native_hash_str(key) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) return;
        if (m->state[i] == MAKO_NMAP_FULL && mako_native_str_content_eq(m->keys[i], key)) {
            mako_native_string_drop_ptr(m->keys[i]);
            m->keys[i] = NULL;
            m->state[i] = MAKO_NMAP_TOMB;
            m->len--;
            m->tombs++;
            MAKO_NMAP_MAYBE_SHRINK(m, m->len, mako_native_map_si_rehash(m, _ncap));
            return;
        }
        i = (i + 1) & (m->cap - 1);
    }
}

int64_t mako_native_map_si_len_ptr(const MakoNativeMapSI *m) {
    return m ? (int64_t)m->len : 0;
}

void mako_native_map_si_drop_ptr(MakoNativeMapSI *m) {
    if (!m) return;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL) mako_native_string_drop_ptr(m->keys[i]);
    }
    free(m->state); free(m->keys); free(m->vals); free(m);
}

MakoNativeMapSI *mako_native_map_si_clone_ptr(const MakoNativeMapSI *m) {
    if (!m) return NULL;
    MakoNativeMapSI *n = mako_native_map_si_new(m->len);
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            mako_native_map_si_set_ptr(n, m->keys[i], m->vals[i]);
    }
    return n;
}

// ---- map[string]string ------------------------------------------------------

typedef struct {
    uint8_t *state;
    MakoNativeString **keys;
    MakoNativeString **vals;
    size_t cap;
    size_t len;
    /* Tombstones from delete: growth on len alone lets churn fill every
     * slot with FULL or TOMB, and the bounded probe then finds none. */
    size_t tombs;
} MakoNativeMapSS;

static MakoNativeMapSS *mako_native_map_ss_new(size_t hint) {
    size_t cap = 8;
    while (cap < hint * 2 + 8) cap *= 2;
    MakoNativeMapSS *m = calloc(1, sizeof(*m));
    if (!m) abort();
    m->state = calloc(cap, 1);
    m->keys = calloc(cap, sizeof(*m->keys));
    m->vals = calloc(cap, sizeof(*m->vals));
    if (!m->state || !m->keys || !m->vals) abort();
    m->cap = cap; m->len = 0;
    return m;
}

MakoNativeMapSS *mako_native_map_ss_make_ptr(int64_t hint) {
    return mako_native_map_ss_new(hint > 0 ? (size_t)hint : 0);
}

static void mako_native_map_ss_rehash(MakoNativeMapSS *m, size_t ncap);

void mako_native_map_ss_set_ptr(MakoNativeMapSS *m, MakoNativeString *key,
                                MakoNativeString *val) {
    if (!m) abort();
    if ((m->len + m->tombs) * 10 >= m->cap * 7) mako_native_map_ss_rehash(m, m->cap * 2);
    size_t i = (size_t)(mako_native_hash_str(key) & (m->cap - 1));
    size_t first_tomb = (size_t)-1;
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) {
            size_t slot = first_tomb != (size_t)-1 ? first_tomb : i;
            if (first_tomb != (size_t)-1 && m->tombs) m->tombs--;
            m->state[slot] = MAKO_NMAP_FULL;
            m->keys[slot] = mako_native_string_clone_ptr(key);
            m->vals[slot] = mako_native_string_clone_ptr(val);
            m->len++;
            return;
        }
        if (m->state[i] == MAKO_NMAP_TOMB && first_tomb == (size_t)-1) first_tomb = i;
        if (m->state[i] == MAKO_NMAP_FULL && mako_native_str_content_eq(m->keys[i], key)) {
            mako_native_string_drop_ptr(m->vals[i]);
            m->vals[i] = mako_native_string_clone_ptr(val);
            return;
        }
        i = (i + 1) & (m->cap - 1);
    }
    abort();
}

static void mako_native_map_ss_rehash(MakoNativeMapSS *m, size_t ncap) {
    MakoNativeMapSS *n = mako_native_map_ss_new(ncap / 2);
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            mako_native_map_ss_set_ptr(n, m->keys[i], m->vals[i]);
    }
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL) {
            mako_native_string_drop_ptr(m->keys[i]);
            mako_native_string_drop_ptr(m->vals[i]);
        }
    }
    free(m->state); free(m->keys); free(m->vals);
    *m = *n; free(n);
}

MakoNativeString *mako_native_map_ss_get_ptr(const MakoNativeMapSS *m,
                                            MakoNativeString *key) {
    if (!m || !m->cap) return mako_native_string_literal_ptr("", 0);
    size_t i = (size_t)(mako_native_hash_str(key) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY)
            return mako_native_string_literal_ptr("", 0);
        if (m->state[i] == MAKO_NMAP_FULL && mako_native_str_content_eq(m->keys[i], key))
            return mako_native_string_clone_ptr(m->vals[i]);
        i = (i + 1) & (m->cap - 1);
    }
    return mako_native_string_literal_ptr("", 0);
}

int64_t mako_native_map_ss_has_ptr(const MakoNativeMapSS *m, MakoNativeString *key) {
    if (!m || !m->cap) return 0;
    size_t i = (size_t)(mako_native_hash_str(key) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) return 0;
        if (m->state[i] == MAKO_NMAP_FULL && mako_native_str_content_eq(m->keys[i], key))
            return 1;
        i = (i + 1) & (m->cap - 1);
    }
    return 0;
}

void mako_native_map_ss_delete_ptr(MakoNativeMapSS *m, MakoNativeString *key) {
    if (!m || !m->cap) return;
    size_t i = (size_t)(mako_native_hash_str(key) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) return;
        if (m->state[i] == MAKO_NMAP_FULL && mako_native_str_content_eq(m->keys[i], key)) {
            mako_native_string_drop_ptr(m->keys[i]);
            mako_native_string_drop_ptr(m->vals[i]);
            m->keys[i] = NULL; m->vals[i] = NULL;
            m->state[i] = MAKO_NMAP_TOMB;
            m->len--;
            m->tombs++;
            MAKO_NMAP_MAYBE_SHRINK(m, m->len, mako_native_map_ss_rehash(m, _ncap));
            return;
        }
        i = (i + 1) & (m->cap - 1);
    }
}

int64_t mako_native_map_ss_len_ptr(const MakoNativeMapSS *m) {
    return m ? (int64_t)m->len : 0;
}

void mako_native_map_ss_drop_ptr(MakoNativeMapSS *m) {
    if (!m) return;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL) {
            mako_native_string_drop_ptr(m->keys[i]);
            mako_native_string_drop_ptr(m->vals[i]);
        }
    }
    free(m->state); free(m->keys); free(m->vals); free(m);
}

MakoNativeMapSS *mako_native_map_ss_clone_ptr(const MakoNativeMapSS *m) {
    if (!m) return NULL;
    MakoNativeMapSS *n = mako_native_map_ss_new(m->len);
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            mako_native_map_ss_set_ptr(n, m->keys[i], m->vals[i]);
    }
    return n;
}

// ---- map[int]float ----------------------------------------------------------

typedef struct {
    uint8_t *state;
    int64_t *keys;
    double *vals;
    size_t cap;
    size_t len;
    /* Tombstones from delete; counted toward growth so a
     * delete/insert cycle cannot fill every slot. */
    size_t tombs;
} MakoNativeMapIF;

static MakoNativeMapIF *mako_native_map_if_new(size_t hint) {
    size_t cap = 8;
    while (cap < hint * 2 + 8) cap *= 2;
    MakoNativeMapIF *m = calloc(1, sizeof(*m));
    if (!m) abort();
    m->state = calloc(cap, 1);
    m->keys = calloc(cap, sizeof(int64_t));
    m->vals = calloc(cap, sizeof(double));
    if (!m->state || !m->keys || !m->vals) abort();
    m->cap = cap; m->len = 0;
    return m;
}

MakoNativeMapIF *mako_native_map_if_make_ptr(int64_t hint) {
    return mako_native_map_if_new(hint > 0 ? (size_t)hint : 0);
}

static void mako_native_map_if_rehash(MakoNativeMapIF *m, size_t ncap);

void mako_native_map_if_set_ptr(MakoNativeMapIF *m, int64_t key, double val) {
    if (!m) abort();
    if ((m->len + m->tombs) * 10 >= m->cap * 7) mako_native_map_if_rehash(m, m->cap * 2);
    size_t i = (size_t)(mako_native_hash_i64(key) & (m->cap - 1));
    size_t first_tomb = (size_t)-1;
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) {
            size_t slot = first_tomb != (size_t)-1 ? first_tomb : i;
            if (first_tomb != (size_t)-1 && m->tombs) m->tombs--;
            m->state[slot] = MAKO_NMAP_FULL;
            m->keys[slot] = key;
            m->vals[slot] = val;
            m->len++;
            return;
        }
        if (m->state[i] == MAKO_NMAP_TOMB && first_tomb == (size_t)-1) first_tomb = i;
        if (m->state[i] == MAKO_NMAP_FULL && m->keys[i] == key) {
            m->vals[i] = val;
            return;
        }
        i = (i + 1) & (m->cap - 1);
    }
    abort();
}

static void mako_native_map_if_rehash(MakoNativeMapIF *m, size_t ncap) {
    MakoNativeMapIF *n = mako_native_map_if_new(ncap / 2);
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            mako_native_map_if_set_ptr(n, m->keys[i], m->vals[i]);
    }
    free(m->state); free(m->keys); free(m->vals);
    *m = *n; free(n);
}

double mako_native_map_if_get_ptr(const MakoNativeMapIF *m, int64_t key) {
    if (!m || !m->cap) return 0.0;
    size_t i = (size_t)(mako_native_hash_i64(key) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) return 0.0;
        if (m->state[i] == MAKO_NMAP_FULL && m->keys[i] == key) return m->vals[i];
        i = (i + 1) & (m->cap - 1);
    }
    return 0.0;
}

int64_t mako_native_map_if_has_ptr(const MakoNativeMapIF *m, int64_t key) {
    if (!m || !m->cap) return 0;
    size_t i = (size_t)(mako_native_hash_i64(key) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) return 0;
        if (m->state[i] == MAKO_NMAP_FULL && m->keys[i] == key) return 1;
        i = (i + 1) & (m->cap - 1);
    }
    return 0;
}

void mako_native_map_if_delete_ptr(MakoNativeMapIF *m, int64_t key) {
    if (!m || !m->cap) return;
    size_t i = (size_t)(mako_native_hash_i64(key) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) return;
        if (m->state[i] == MAKO_NMAP_FULL && m->keys[i] == key) {
            m->state[i] = MAKO_NMAP_TOMB;
            m->len--;
            m->tombs++;
            MAKO_NMAP_MAYBE_SHRINK(m, m->len, mako_native_map_if_rehash(m, _ncap));
            return;
        }
        i = (i + 1) & (m->cap - 1);
    }
}

int64_t mako_native_map_if_len_ptr(const MakoNativeMapIF *m) {
    return m ? (int64_t)m->len : 0;
}

void mako_native_map_if_drop_ptr(MakoNativeMapIF *m) {
    if (!m) return;
    free(m->state); free(m->keys); free(m->vals); free(m);
}

MakoNativeMapIF *mako_native_map_if_clone_ptr(const MakoNativeMapIF *m) {
    if (!m) return NULL;
    MakoNativeMapIF *n = mako_native_map_if_new(m->len);
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            mako_native_map_if_set_ptr(n, m->keys[i], m->vals[i]);
    }
    return n;
}

// ---- map[float]int ----------------------------------------------------------

typedef struct {
    uint8_t *state;
    double *keys;
    int64_t *vals;
    size_t cap;
    size_t len;
    /* Tombstones from delete; counted toward growth so a
     * delete/insert cycle cannot fill every slot. */
    size_t tombs;
} MakoNativeMapFI;

static uint64_t mako_native_hash_f64(double k) {
    uint64_t bits;
    memcpy(&bits, &k, sizeof(bits));
    return mako_native_hash_i64((int64_t)bits);
}

static MakoNativeMapFI *mako_native_map_fi_new(size_t hint) {
    size_t cap = 8;
    while (cap < hint * 2 + 8) cap *= 2;
    MakoNativeMapFI *m = calloc(1, sizeof(*m));
    if (!m) abort();
    m->state = calloc(cap, 1);
    m->keys = calloc(cap, sizeof(double));
    m->vals = calloc(cap, sizeof(int64_t));
    if (!m->state || !m->keys || !m->vals) abort();
    m->cap = cap; m->len = 0;
    return m;
}

MakoNativeMapFI *mako_native_map_fi_make_ptr(int64_t hint) {
    return mako_native_map_fi_new(hint > 0 ? (size_t)hint : 0);
}

static void mako_native_map_fi_rehash(MakoNativeMapFI *m, size_t ncap);

void mako_native_map_fi_set_ptr(MakoNativeMapFI *m, double key, int64_t val) {
    if (!m) abort();
    if ((m->len + m->tombs) * 10 >= m->cap * 7) mako_native_map_fi_rehash(m, m->cap * 2);
    size_t i = (size_t)(mako_native_hash_f64(key) & (m->cap - 1));
    size_t first_tomb = (size_t)-1;
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) {
            size_t slot = first_tomb != (size_t)-1 ? first_tomb : i;
            if (first_tomb != (size_t)-1 && m->tombs) m->tombs--;
            m->state[slot] = MAKO_NMAP_FULL;
            m->keys[slot] = key;
            m->vals[slot] = val;
            m->len++;
            return;
        }
        if (m->state[i] == MAKO_NMAP_TOMB && first_tomb == (size_t)-1) first_tomb = i;
        if (m->state[i] == MAKO_NMAP_FULL && m->keys[i] == key) {
            m->vals[i] = val;
            return;
        }
        i = (i + 1) & (m->cap - 1);
    }
    abort();
}

static void mako_native_map_fi_rehash(MakoNativeMapFI *m, size_t ncap) {
    MakoNativeMapFI *n = mako_native_map_fi_new(ncap / 2);
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            mako_native_map_fi_set_ptr(n, m->keys[i], m->vals[i]);
    }
    free(m->state); free(m->keys); free(m->vals);
    *m = *n; free(n);
}

int64_t mako_native_map_fi_get_ptr(const MakoNativeMapFI *m, double key) {
    if (!m || !m->cap) return 0;
    size_t i = (size_t)(mako_native_hash_f64(key) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) return 0;
        if (m->state[i] == MAKO_NMAP_FULL && m->keys[i] == key) return m->vals[i];
        i = (i + 1) & (m->cap - 1);
    }
    return 0;
}

int64_t mako_native_map_fi_has_ptr(const MakoNativeMapFI *m, double key) {
    if (!m || !m->cap) return 0;
    size_t i = (size_t)(mako_native_hash_f64(key) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) return 0;
        if (m->state[i] == MAKO_NMAP_FULL && m->keys[i] == key) return 1;
        i = (i + 1) & (m->cap - 1);
    }
    return 0;
}

void mako_native_map_fi_delete_ptr(MakoNativeMapFI *m, double key) {
    if (!m || !m->cap) return;
    size_t i = (size_t)(mako_native_hash_f64(key) & (m->cap - 1));
    for (size_t n = 0; n < m->cap; ++n) {
        if (m->state[i] == MAKO_NMAP_EMPTY) return;
        if (m->state[i] == MAKO_NMAP_FULL && m->keys[i] == key) {
            m->state[i] = MAKO_NMAP_TOMB;
            m->len--;
            m->tombs++;
            MAKO_NMAP_MAYBE_SHRINK(m, m->len, mako_native_map_fi_rehash(m, _ncap));
            return;
        }
        i = (i + 1) & (m->cap - 1);
    }
}

int64_t mako_native_map_fi_len_ptr(const MakoNativeMapFI *m) {
    return m ? (int64_t)m->len : 0;
}

void mako_native_map_fi_drop_ptr(MakoNativeMapFI *m) {
    if (!m) return;
    free(m->state); free(m->keys); free(m->vals); free(m);
}

MakoNativeMapFI *mako_native_map_fi_clone_ptr(const MakoNativeMapFI *m) {
    if (!m) return NULL;
    MakoNativeMapFI *n = mako_native_map_fi_new(m->len);
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            mako_native_map_fi_set_ptr(n, m->keys[i], m->vals[i]);
    }
    return n;
}

// maps_keys for map[int]int → owned []int of full-slot keys.
MakoNativeIntSlice *mako_native_maps_keys_ii_ptr(const MakoNativeMapII *m) {
    int64_t n = (int64_t)mako_native_map_ii_len(m);
    MakoNativeIntSlice *out = mako_native_int_slice_make_ptr((size_t)n, (size_t)n);
    if (!m || !m->state || !n) return out;
    uint8_t *state = mako_native_map_ii_state(m);
    int64_t *keys = mako_native_map_ii_keys(m);
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (state[i] == MAKO_NMAP_FULL)
            out->data[j++] = keys[i];
    }
    out->len = j;
    return out;
}

MakoNativeIntSlice *mako_native_maps_keys_struct_ptr(
    const MakoNativeMapII *m, int64_t nfields, int64_t str_mask,
    int64_t nest_mask, int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    int64_t n = (int64_t)mako_native_map_ii_len(m);
    MakoNativeIntSlice *out = mako_native_int_slice_make_ptr((size_t)n, (size_t)n);
    if (!m || !m->state || !n) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL) {
            out->data[j++] = (int64_t)(intptr_t)mako_native_struct_key_clone(
                (void *)(intptr_t)m->keys[i], nfields, str_mask,
                nest_mask, nest_nf_pack, nest_sm_pack
            );
        }
    }
    out->len = j;
    return out;
}

// maps_keys for map[string]* → owned []string of full-slot keys.
MakoNativeStringSlice *mako_native_maps_keys_si_ptr(const MakoNativeMapSI *m) {
    size_t n = m ? m->len : 0;
    MakoNativeStringSlice *out = mako_native_string_slice_make_ptr(n, n);
    if (!m || !n) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            out->data[j++] = mako_native_string_clone_ptr(m->keys[i]);
    }
    out->len = j;
    return out;
}

MakoNativeStringSlice *mako_native_maps_keys_ss_ptr(const MakoNativeMapSS *m) {
    size_t n = m ? m->len : 0;
    MakoNativeStringSlice *out = mako_native_string_slice_make_ptr(n, n);
    if (!m || !n) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            out->data[j++] = mako_native_string_clone_ptr(m->keys[i]);
    }
    out->len = j;
    return out;
}

// maps_values: for int-value maps → []int; for pointer maps → ptr slice of values.
MakoNativeIntSlice *mako_native_maps_values_ii_ptr(const MakoNativeMapII *m) {
    int64_t n = (int64_t)mako_native_map_ii_len(m);
    MakoNativeIntSlice *out = mako_native_int_slice_make_ptr((size_t)n, (size_t)n);
    if (!m || !m->state || !n) return out;
    uint8_t *state = mako_native_map_ii_state(m);
    int64_t *vals = mako_native_map_ii_vals(m);
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (state[i] == MAKO_NMAP_FULL)
            out->data[j++] = vals[i];
    }
    out->len = j;
    return out;
}

typedef struct {
    void **data;
    size_t len;
    size_t cap;
    int64_t owned;
} MakoNativePtrSlice;

MakoNativePtrSlice *mako_native_ptr_slice_make(int64_t len, int64_t cap) {
    if (cap < len) cap = len;
    if (cap < 0) cap = 0;
    MakoNativePtrSlice *s = (MakoNativePtrSlice *)calloc(1, sizeof(*s));
    if (!s) abort();
    if (cap > 0) {
        s->data = (void **)calloc((size_t)cap, sizeof(void *));
        if (!s->data) abort();
    }
    s->len = (size_t)len;
    s->cap = (size_t)cap;
    s->owned = 1;
    return s;
}

int64_t mako_native_ptr_slice_len(const MakoNativePtrSlice *s) {
    return s ? (int64_t)s->len : 0;
}

void *mako_native_ptr_slice_get(const MakoNativePtrSlice *s, int64_t i) {
    if (!s || i < 0 || (size_t)i >= s->len) abort();
    return s->data[i];
}

void mako_native_ptr_slice_set(MakoNativePtrSlice *s, int64_t i, void *elem) {
    if (!s || i < 0 || (size_t)i >= s->len) abort();
    s->data[i] = elem;
}

MakoNativePtrSlice *mako_native_ptr_slice_append_typed(
    MakoNativePtrSlice *s, void *elem, int64_t value_kind,
    int64_t nfields, int64_t str_mask, int64_t nest_mask,
    int64_t nest_nf_pack, int64_t nest_sm_pack
) {
    if (!s) abort();
    if (s->owned && s->len < s->cap) {
        s->data[s->len++] = elem;
        return s;
    }
    size_t ncap = s->cap ? s->cap * 2 : 4;
    if (ncap < s->len + 1) ncap = s->len + 1;
    MakoNativePtrSlice *out = mako_native_ptr_slice_make((int64_t)s->len + 1, (int64_t)ncap);
    if (s->owned) {
        for (size_t i = 0; i < s->len; ++i) out->data[i] = s->data[i];
    } else {
        for (size_t i = 0; i < s->len; ++i) {
            out->data[i] = (void *)(intptr_t)mako_native_struct_map_value_clone(
                (int64_t)(intptr_t)s->data[i], value_kind, nfields, str_mask,
                nest_mask, nest_nf_pack, nest_sm_pack
            );
        }
    }
    out->data[s->len] = elem;
    if (s->owned) {
        free(s->data);
        s->data = NULL;
        s->len = s->cap = 0;
        free(s);
    }
    return out;
}

MakoNativePtrSlice *mako_native_ptr_slice_append(MakoNativePtrSlice *s, void *elem) {
    return mako_native_ptr_slice_append_typed(s, elem, 0, 0, 0, 0, 0, 0);
}

void mako_native_ptr_slice_drop(MakoNativePtrSlice *s) {
    if (!s) return;
    if (s->owned && s->data) {
        free(s->data);
    }
    free(s);
}

void mako_native_ptr_slice_drop_free_elems(MakoNativePtrSlice *s) {
    if (!s) return;
    if (s->owned && s->data) {
        for (size_t i = 0; i < s->len; ++i) free(s->data[i]);
        free(s->data);
    }
    free(s);
}

MakoNativePtrSlice *mako_native_ptr_slice_clone(const MakoNativePtrSlice *s) {
    if (!s) return NULL;
    MakoNativePtrSlice *out = mako_native_ptr_slice_make((int64_t)s->len, (int64_t)s->len);
    for (size_t i = 0; i < s->len; ++i) out->data[i] = s->data[i];
    return out;
}

MakoNativePtrSlice *mako_native_ptr_slice_clone_deep(const MakoNativePtrSlice *s, int64_t elem_bytes) {
    if (!s) return NULL;
    if (elem_bytes <= 0) elem_bytes = 8;
    MakoNativePtrSlice *out = mako_native_ptr_slice_make((int64_t)s->len, (int64_t)s->len);
    for (size_t i = 0; i < s->len; ++i) {
        void *e = s->data[i];
        if (!e) { out->data[i] = NULL; continue; }
        void *c = calloc(1, (size_t)elem_bytes);
        if (!c) abort();
        memcpy(c, e, (size_t)elem_bytes);
        out->data[i] = c;
    }
    return out;
}

MakoNativePtrSlice *mako_native_ptr_slice_slice(
    const MakoNativePtrSlice *s, int64_t low, int64_t high, int64_t max
) {
    if (!s) return mako_native_ptr_slice_make(0, 0);
    int64_t n = (int64_t)s->len;
    if (low < 0) low = 0;
    if (high < 0 || high > n) high = n;
    if (low > high) low = high;
    int64_t cap = max >= 0 && max <= (int64_t)s->cap
        ? max - low
        : (int64_t)s->cap - low;
    if (cap < high - low) cap = high - low;
    MakoNativePtrSlice *out = (MakoNativePtrSlice *)calloc(1, sizeof(*out));
    if (!out) abort();
    out->data = s->data ? s->data + low : NULL;
    out->len = (size_t)(high - low);
    out->cap = (size_t)cap;
    out->owned = 0;
    return out;
}

MakoNativePtrSlice *mako_native_maps_values_si_ptr(const MakoNativeMapSI *m) {
    /* MapSI uses inline `len`, not MapII's separate `lenp` pointer. */
    int64_t n = m ? (int64_t)m->len : 0;
    MakoNativePtrSlice *out = mako_native_ptr_slice_make(n, n);
    if (!m || !n || !out) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL) {
            mako_native_ptr_slice_set(out, (int64_t)j, (void *)(uintptr_t)m->vals[i]);
            j++;
        }
    }
    return out;
}

/* maps_values for flat pointer-value maps (map[int|string|float][]T, …).
 * Clones every value like maps_values_struct_key does, so the returned outer
 * slab is fully owned and its drop frees nothing borrowed by the map. */
MakoNativePtrSlice *mako_native_maps_values_ii_as_ptr_slice_typed(
    const MakoNativeMapII *m, int64_t val_kind, int64_t val_nfields,
    int64_t val_str_mask, int64_t val_nest_mask,
    int64_t val_nest_nf_pack, int64_t val_nest_sm_pack
) {
    int64_t n = (int64_t)mako_native_map_ii_len(m);
    MakoNativePtrSlice *out = mako_native_ptr_slice_make(n, n);
    if (!m || !n || !out) return out;
    const uint8_t *state = mako_native_map_ii_state(m);
    const int64_t *vals = mako_native_map_ii_vals(m);
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (state[i] == MAKO_NMAP_FULL) {
            int64_t value = vals[i];
            if (val_kind > 0) {
                value = mako_native_struct_map_value_clone(
                    value, val_kind, val_nfields, val_str_mask,
                    val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
                );
            }
            mako_native_ptr_slice_set(out, (int64_t)j, (void *)(uintptr_t)value);
            j++;
        }
    }
    out->len = j;
    return out;
}

MakoNativePtrSlice *mako_native_maps_values_si_ptr_typed(
    const MakoNativeMapSI *m, int64_t val_kind, int64_t val_nfields,
    int64_t val_str_mask, int64_t val_nest_mask,
    int64_t val_nest_nf_pack, int64_t val_nest_sm_pack
) {
    int64_t n = m ? (int64_t)m->len : 0;
    MakoNativePtrSlice *out = mako_native_ptr_slice_make(n, n);
    if (!m || !n || !out) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL) {
            int64_t value = m->vals[i];
            if (val_kind > 0) {
                value = mako_native_struct_map_value_clone(
                    value, val_kind, val_nfields, val_str_mask,
                    val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
                );
            }
            mako_native_ptr_slice_set(out, (int64_t)j, (void *)(uintptr_t)value);
            j++;
        }
    }
    out->len = j;
    return out;
}

// maps_values for map[int]* pointer maps (MapIPtr).
MakoNativePtrSlice *mako_native_maps_values_ii_as_ptr_slice(const MakoNativeMapII *m) {
    int64_t n = (int64_t)mako_native_map_ii_len(m);
    MakoNativePtrSlice *out = mako_native_ptr_slice_make(n, n);
    if (!m || !m->state || !n || !out) return out;
    uint8_t *state = mako_native_map_ii_state(m);
    int64_t *vals = mako_native_map_ii_vals(m);
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (state[i] == MAKO_NMAP_FULL) {
            mako_native_ptr_slice_set(out, (int64_t)j, (void *)(uintptr_t)vals[i]);
            j++;
        }
    }
    return out;
}

MakoNativeStructSlice *mako_native_maps_values_struct_key(
    const MakoNativeMapII *m, int64_t val_kind, int64_t val_nfields,
    int64_t val_str_mask, int64_t val_nest_mask,
    int64_t val_nest_nf_pack, int64_t val_nest_sm_pack
) {
    int64_t n = (int64_t)mako_native_map_ii_len(m);
    MakoNativeStructSlice *out = calloc(1, sizeof(*out));
    if (!out) abort();
    out->data = calloc((size_t)n, sizeof(*out->data));
    if (n && !out->data) abort();
    out->len = (size_t)n;
    out->cap = (size_t)n;
    out->owned = 1;
    if (!m || !m->state || !n) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL) {
            int64_t value = m->vals[i];
            /* Map values are cloned into the returned owned outer slab — the
             * caller's IR marks the result owned and drops it at scope exit.
             * Borrowed views would be double-freed once a drop runs. */
            if (val_kind > 0) {
                value = mako_native_struct_map_value_clone(
                    value, val_kind, val_nfields, val_str_mask,
                    val_nest_mask, val_nest_nf_pack, val_nest_sm_pack
                );
            }
            out->data[j++] = (void *)(intptr_t)value;
        }
    }
    out->len = j;
    return out;
}

MakoNativeIntSlice *mako_native_maps_values_si_as_i64_ptr(const MakoNativeMapSI *m) {
    int64_t n = m ? (int64_t)m->len : 0;
    MakoNativeIntSlice *out = mako_native_int_slice_make_ptr((size_t)n, (size_t)n);
    if (!m || !n) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            out->data[j++] = m->vals[i];
    }
    out->len = j;
    return out;
}

MakoNativeStringSlice *mako_native_maps_values_ss_ptr(const MakoNativeMapSS *m) {
    size_t n = m ? m->len : 0;
    MakoNativeStringSlice *out = mako_native_string_slice_make_ptr(n, n);
    if (!m || !n) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            out->data[j++] = mako_native_string_clone_ptr(m->vals[i]);
    }
    out->len = j;
    return out;
}

int64_t mako_native_maps_equal_ii(const MakoNativeMapII *a, const MakoNativeMapII *b) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    if (mako_native_map_ii_len(a) != mako_native_map_ii_len(b)) return 0;
    uint8_t *state = mako_native_map_ii_state(a);
    int64_t *keys = mako_native_map_ii_keys(a);
    int64_t *vals = mako_native_map_ii_vals(a);
    for (size_t i = 0; i < a->cap; ++i) {
        if (state[i] != MAKO_NMAP_FULL) continue;
        int64_t k = keys[i];
        if (!mako_native_map_ii_has_ptr(b, k)) return 0;
        if (mako_native_map_ii_get_ptr(b, k) != vals[i]) return 0;
    }
    return 1;
}

int64_t mako_native_maps_equal_si(const MakoNativeMapSI *a, const MakoNativeMapSI *b) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    if (a->len != b->len) return 0;
    for (size_t i = 0; i < a->cap; ++i) {
        if (a->state[i] != MAKO_NMAP_FULL) continue;
        MakoNativeString *k = a->keys[i];
        if (!mako_native_map_si_has_ptr(b, k)) return 0;
        if (mako_native_map_si_get_ptr(b, k) != a->vals[i]) return 0;
    }
    return 1;
}

int64_t mako_native_maps_equal_ss(const MakoNativeMapSS *a, const MakoNativeMapSS *b) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    if (a->len != b->len) return 0;
    for (size_t i = 0; i < a->cap; ++i) {
        if (a->state[i] != MAKO_NMAP_FULL) continue;
        MakoNativeString *k = a->keys[i];
        if (!mako_native_map_ss_has_ptr(b, k)) return 0;
        MakoNativeString *va = a->vals[i];
        MakoNativeString *vb = mako_native_map_ss_get_ptr(b, k);
        int eq = mako_native_str_content_eq(va, vb);
        mako_native_string_drop_ptr(vb);
        if (!eq) return 0;
    }
    return 1;
}

/* Deep-equal heap struct values (flat Str / i64 / f64 fields). str_mask bit i
 * means field i is a MakoNativeString*; otherwise an i64/f64 bit pattern. */
static int64_t mako_native_struct_fields_eq(
    void *a, void *b, int64_t nfields, int64_t str_mask
) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    if (nfields < 0 || nfields > 62) return 0;
    int64_t *fa = (int64_t *)a;
    int64_t *fb = (int64_t *)b;
    for (int64_t i = 0; i < nfields; i++) {
        if (str_mask & (1LL << i)) {
            MakoNativeString *sa = (MakoNativeString *)(intptr_t)fa[i];
            MakoNativeString *sb = (MakoNativeString *)(intptr_t)fb[i];
            if (!sa && !sb) continue;
            if (!sa || !sb) return 0;
            if (!mako_native_str_content_eq(sa, sb)) return 0;
        } else {
            if (fa[i] != fb[i]) return 0;
        }
    }
    return 1;
}

int64_t mako_native_maps_equal_ii_deep(
    const MakoNativeMapII *a, const MakoNativeMapII *b, int64_t nfields, int64_t str_mask
) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    if (mako_native_map_ii_len(a) != mako_native_map_ii_len(b)) return 0;
    uint8_t *state = mako_native_map_ii_state(a);
    int64_t *keys = mako_native_map_ii_keys(a);
    int64_t *vals = mako_native_map_ii_vals(a);
    for (size_t i = 0; i < a->cap; ++i) {
        if (state[i] != MAKO_NMAP_FULL) continue;
        int64_t k = keys[i];
        if (!mako_native_map_ii_has_ptr(b, k)) return 0;
        void *va = (void *)(intptr_t)vals[i];
        void *vb = (void *)(intptr_t)mako_native_map_ii_get_ptr(b, k);
        if (!mako_native_struct_fields_eq(va, vb, nfields, str_mask)) return 0;
    }
    return 1;
}

int64_t mako_native_maps_equal_si_deep(
    const MakoNativeMapSI *a, const MakoNativeMapSI *b, int64_t nfields, int64_t str_mask
) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    if (a->len != b->len) return 0;
    for (size_t i = 0; i < a->cap; ++i) {
        if (a->state[i] != MAKO_NMAP_FULL) continue;
        MakoNativeString *k = a->keys[i];
        if (!mako_native_map_si_has_ptr(b, k)) return 0;
        void *va = (void *)(intptr_t)a->vals[i];
        void *vb = (void *)(intptr_t)mako_native_map_si_get_ptr(b, k);
        if (!mako_native_struct_fields_eq(va, vb, nfields, str_mask)) return 0;
    }
    return 1;
}

void mako_native_maps_clear_ii(MakoNativeMapII *m) {
    if (!m || !m->state) return;
    uint8_t *state = mako_native_map_ii_state(m);
    for (size_t i = 0; i < m->cap; ++i) state[i] = MAKO_NMAP_EMPTY;
    if (m->lenp) *m->lenp = 0;
}

void mako_native_maps_clear_si(MakoNativeMapSI *m) {
    if (!m) return;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL) mako_native_string_drop_ptr(m->keys[i]);
        m->state[i] = MAKO_NMAP_EMPTY;
    }
    m->len = 0;
}

void mako_native_maps_clear_ss(MakoNativeMapSS *m) {
    if (!m) return;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL) {
            mako_native_string_drop_ptr(m->keys[i]);
            mako_native_string_drop_ptr(m->vals[i]);
        }
        m->state[i] = MAKO_NMAP_EMPTY;
    }
    m->len = 0;
}

void mako_native_maps_copy_ii(MakoNativeMapII *dst, const MakoNativeMapII *src) {
    if (!dst || !src || !src->state) return;
    uint8_t *state = mako_native_map_ii_state(src);
    int64_t *keys = mako_native_map_ii_keys(src);
    int64_t *vals = mako_native_map_ii_vals(src);
    for (size_t i = 0; i < src->cap; ++i) {
        if (state[i] == MAKO_NMAP_FULL)
            mako_native_map_ii_set_ptr(dst, keys[i], vals[i]);
    }
}

void mako_native_maps_copy_si(MakoNativeMapSI *dst, const MakoNativeMapSI *src) {
    if (!dst || !src) return;
    for (size_t i = 0; i < src->cap; ++i) {
        if (src->state[i] == MAKO_NMAP_FULL)
            mako_native_map_si_set_ptr(dst, src->keys[i], src->vals[i]);
    }
}

void mako_native_maps_copy_ss(MakoNativeMapSS *dst, const MakoNativeMapSS *src) {
    if (!dst || !src) return;
    for (size_t i = 0; i < src->cap; ++i) {
        if (src->state[i] == MAKO_NMAP_FULL)
            mako_native_map_ss_set_ptr(dst, src->keys[i], src->vals[i]);
    }
}

// Map slot iteration helpers for `for k, v in range m`.
int64_t mako_native_map_ii_cap_ptr(const MakoNativeMapII *m) {
    return m ? (int64_t)m->cap : 0;
}

int64_t mako_native_map_ii_slot_full_ptr(const MakoNativeMapII *m, int64_t i) {
    if (!m || !m->state || i < 0 || (uint64_t)i >= m->cap) return 0;
    return mako_native_map_ii_state(m)[i] == MAKO_NMAP_FULL ? 1 : 0;
}

int64_t mako_native_map_ii_slot_key_ptr(const MakoNativeMapII *m, int64_t i) {
    if (!m || !m->state || i < 0 || (uint64_t)i >= m->cap) return 0;
    return mako_native_map_ii_keys(m)[i];
}

int64_t mako_native_map_ii_slot_val_ptr(const MakoNativeMapII *m, int64_t i) {
    if (!m || !m->state || i < 0 || (uint64_t)i >= m->cap) return 0;
    return mako_native_map_ii_vals(m)[i];
}

int64_t mako_native_map_si_cap_ptr(const MakoNativeMapSI *m) {
    return m ? (int64_t)m->cap : 0;
}

int64_t mako_native_map_si_slot_full_ptr(const MakoNativeMapSI *m, int64_t i) {
    if (!m || i < 0 || (uint64_t)i >= m->cap) return 0;
    return m->state[i] == MAKO_NMAP_FULL ? 1 : 0;
}

MakoNativeString *mako_native_map_si_slot_key_ptr(const MakoNativeMapSI *m, int64_t i) {
    if (!m || i < 0 || (uint64_t)i >= m->cap || m->state[i] != MAKO_NMAP_FULL)
        return mako_native_string_literal_ptr("", 0);
    return mako_native_string_clone_ptr(m->keys[i]);
}

int64_t mako_native_map_si_slot_val_ptr(const MakoNativeMapSI *m, int64_t i) {
    if (!m || i < 0 || (uint64_t)i >= m->cap) return 0;
    return m->vals[i];
}

// MapSS slot iteration + LLVM value-ABI string returns.
int64_t mako_native_map_ss_cap_ptr(const MakoNativeMapSS *m) {
    return m ? (int64_t)m->cap : 0;
}

int64_t mako_native_map_ss_slot_full_ptr(const MakoNativeMapSS *m, int64_t i) {
    if (!m || i < 0 || (uint64_t)i >= m->cap) return 0;
    return m->state[i] == MAKO_NMAP_FULL ? 1 : 0;
}

MakoNativeString *mako_native_map_ss_slot_key_ptr(const MakoNativeMapSS *m, int64_t i) {
    if (!m || i < 0 || (uint64_t)i >= m->cap || m->state[i] != MAKO_NMAP_FULL)
        return mako_native_string_literal_ptr("", 0);
    return mako_native_string_clone_ptr(m->keys[i]);
}

MakoNativeString *mako_native_map_ss_slot_val_ptr(const MakoNativeMapSS *m, int64_t i) {
    if (!m || i < 0 || (uint64_t)i >= m->cap || m->state[i] != MAKO_NMAP_FULL)
        return mako_native_string_literal_ptr("", 0);
    return mako_native_string_clone_ptr(m->vals[i]);
}

/* Unwrap a heap header into a value-ABI string. The clone helpers share
 * immortal/static headers (and those may live in the data section or in a
 * caller stack slot), so only a non-static header may be released here. */
static MakoNativeString mako_native_string_unbox(MakoNativeString *p) {
    if (!p) return (MakoNativeString){NULL, 0};
    MakoNativeString out = *p;
    if (!mako_str_is_static_len(p->len)) free(p);
    return out;
}

// Value-ABI wrappers for LLVM (string struct by value; free the heap header).
MakoNativeString mako_native_map_ss_get_val(const MakoNativeMapSS *m, MakoNativeString key) {
    return mako_native_string_unbox(mako_native_map_ss_get_ptr(m, &key));
}

MakoNativeString mako_native_map_ss_slot_key_val(const MakoNativeMapSS *m, int64_t i) {
    return mako_native_string_unbox(mako_native_map_ss_slot_key_ptr(m, i));
}

MakoNativeString mako_native_map_ss_slot_val_val(const MakoNativeMapSS *m, int64_t i) {
    return mako_native_string_unbox(mako_native_map_ss_slot_val_ptr(m, i));
}

MakoNativeString mako_native_map_si_slot_key_val(const MakoNativeMapSI *m, int64_t i) {
    return mako_native_string_unbox(mako_native_map_si_slot_key_ptr(m, i));
}

// MapIF / MapFI slot iteration.
int64_t mako_native_map_if_cap_ptr(const MakoNativeMapIF *m) {
    return m ? (int64_t)m->cap : 0;
}

int64_t mako_native_map_if_slot_full_ptr(const MakoNativeMapIF *m, int64_t i) {
    if (!m || i < 0 || (uint64_t)i >= m->cap) return 0;
    return m->state[i] == MAKO_NMAP_FULL ? 1 : 0;
}

int64_t mako_native_map_if_slot_key_ptr(const MakoNativeMapIF *m, int64_t i) {
    if (!m || i < 0 || (uint64_t)i >= m->cap) return 0;
    return m->keys[i];
}

double mako_native_map_if_slot_val_ptr(const MakoNativeMapIF *m, int64_t i) {
    if (!m || i < 0 || (uint64_t)i >= m->cap) return 0.0;
    return m->vals[i];
}

int64_t mako_native_map_fi_cap_ptr(const MakoNativeMapFI *m) {
    return m ? (int64_t)m->cap : 0;
}

int64_t mako_native_map_fi_slot_full_ptr(const MakoNativeMapFI *m, int64_t i) {
    if (!m || i < 0 || (uint64_t)i >= m->cap) return 0;
    return m->state[i] == MAKO_NMAP_FULL ? 1 : 0;
}

double mako_native_map_fi_slot_key_ptr(const MakoNativeMapFI *m, int64_t i) {
    if (!m || i < 0 || (uint64_t)i >= m->cap) return 0.0;
    return m->keys[i];
}

int64_t mako_native_map_fi_slot_val_ptr(const MakoNativeMapFI *m, int64_t i) {
    if (!m || i < 0 || (uint64_t)i >= m->cap) return 0;
    return m->vals[i];
}

/* maps_keys / maps_values for float maps.
 * MapIF/MapFI use inline `len` (same as MapSI/MapSS), not MapII `lenp`. */
MakoNativeIntSlice *mako_native_maps_keys_if_ptr(const MakoNativeMapIF *m) {
    int64_t n = m ? (int64_t)m->len : 0;
    MakoNativeIntSlice *out = mako_native_int_slice_make_ptr((size_t)n, (size_t)n);
    if (!m || !n) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            out->data[j++] = m->keys[i];
    }
    out->len = j;
    return out;
}

MakoNativeFloatSlice *mako_native_maps_values_if_ptr(const MakoNativeMapIF *m) {
    int64_t n = m ? (int64_t)m->len : 0;
    MakoNativeFloatSlice *out = mako_native_float_slice_make_ptr(n, n);
    if (!m || !n) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            out->data[j++] = m->vals[i];
    }
    out->len = j;
    return out;
}

MakoNativeFloatSlice *mako_native_maps_keys_fi_ptr(const MakoNativeMapFI *m) {
    int64_t n = m ? (int64_t)m->len : 0;
    MakoNativeFloatSlice *out = mako_native_float_slice_make_ptr(n, n);
    if (!m || !n) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            out->data[j++] = m->keys[i];
    }
    out->len = j;
    return out;
}

MakoNativeIntSlice *mako_native_maps_values_fi_ptr(const MakoNativeMapFI *m) {
    int64_t n = m ? (int64_t)m->len : 0;
    MakoNativeIntSlice *out = mako_native_int_slice_make_ptr((size_t)n, (size_t)n);
    if (!m || !n) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL)
            out->data[j++] = m->vals[i];
    }
    out->len = j;
    return out;
}

int64_t mako_native_maps_equal_if(const MakoNativeMapIF *a, const MakoNativeMapIF *b) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    if (a->len != b->len) return 0;
    for (size_t i = 0; i < a->cap; ++i) {
        if (a->state[i] != MAKO_NMAP_FULL) continue;
        int64_t k = a->keys[i];
        if (!mako_native_map_if_has_ptr(b, k)) return 0;
        if (mako_native_map_if_get_ptr(b, k) != a->vals[i]) return 0;
    }
    return 1;
}

int64_t mako_native_maps_equal_fi(const MakoNativeMapFI *a, const MakoNativeMapFI *b) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    if (a->len != b->len) return 0;
    for (size_t i = 0; i < a->cap; ++i) {
        if (a->state[i] != MAKO_NMAP_FULL) continue;
        double k = a->keys[i];
        if (!mako_native_map_fi_has_ptr(b, k)) return 0;
        if (mako_native_map_fi_get_ptr(b, k) != a->vals[i]) return 0;
    }
    return 1;
}

void mako_native_maps_clear_if(MakoNativeMapIF *m) {
    if (!m) return;
    for (size_t i = 0; i < m->cap; ++i) m->state[i] = MAKO_NMAP_EMPTY;
    m->len = 0;
}

void mako_native_maps_clear_fi(MakoNativeMapFI *m) {
    if (!m) return;
    for (size_t i = 0; i < m->cap; ++i) m->state[i] = MAKO_NMAP_EMPTY;
    m->len = 0;
}

void mako_native_maps_copy_if(MakoNativeMapIF *dst, const MakoNativeMapIF *src) {
    if (!dst || !src) return;
    for (size_t i = 0; i < src->cap; ++i) {
        if (src->state[i] == MAKO_NMAP_FULL)
            mako_native_map_if_set_ptr(dst, src->keys[i], src->vals[i]);
    }
}

void mako_native_maps_copy_fi(MakoNativeMapFI *dst, const MakoNativeMapFI *src) {
    if (!dst || !src) return;
    for (size_t i = 0; i < src->cap; ++i) {
        if (src->state[i] == MAKO_NMAP_FULL)
            mako_native_map_fi_set_ptr(dst, src->keys[i], src->vals[i]);
    }
}

// ---- ShareInt (RC int cell; pointer ABI for shared IR) ----------------------
// Single heap cell {value, refcount}. Clone bumps RC and returns the same
// pointer; drop decrements and frees at zero. Matches mako_share_* semantics
// for differential parity with the C backend.

typedef struct {
    int64_t value;
    int64_t refcount;
} MakoNativeShareInt;

MakoNativeShareInt *mako_native_share_int(int64_t v) {
    MakoNativeShareInt *s = malloc(sizeof(*s));
    if (!s) abort();
    s->value = v;
    s->refcount = 1;
    return s;
}

MakoNativeShareInt *mako_native_share_clone_ptr(const MakoNativeShareInt *s) {
    if (!s) return NULL;
    __atomic_add_fetch(&((MakoNativeShareInt *)s)->refcount, (int64_t)1, __ATOMIC_SEQ_CST);
    return (MakoNativeShareInt *)s;
}

int64_t mako_native_share_get_ptr(const MakoNativeShareInt *s) {
    return s ? s->value : 0;
}

void mako_native_share_set_ptr(MakoNativeShareInt *s, int64_t v) {
    if (s) {
        __atomic_store_n(&s->value, v, __ATOMIC_SEQ_CST);
    }
}

void mako_native_share_drop_ptr(MakoNativeShareInt *s) {
    if (!s) return;
    if (__atomic_sub_fetch(&s->refcount, (int64_t)1, __ATOMIC_SEQ_CST) <= 0) {
        free(s);
    }
}

// ---- path_join / now_ms / str_len (pointer ABI) -----------------------------

int64_t mako_native_now_ms(void) {
#if defined(_WIN32)
    return 0;
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) return 0;
    return (int64_t)ts.tv_sec * 1000 + (int64_t)ts.tv_nsec / 1000000;
#endif
}

int64_t mako_native_now_ns(void) {
#if defined(_WIN32)
    return 0;
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) return 0;
    return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
#endif
}

int64_t mako_native_str_len_ptr(const MakoNativeString *s) {
    return s ? (int64_t)mako_str_raw_len(s->len) : 0;
}

MakoNativeString *mako_native_path_join_ptr(const MakoNativeString *a,
                                           const MakoNativeString *b) {
    size_t al = a && a->data ? mako_str_raw_len(a->len) : 0;
    size_t bl = b && b->data ? mako_str_raw_len(b->len) : 0;
    int need_sep = 1;
    if (al == 0) {
        return mako_native_string_clone_ptr(b);
    }
    if (bl == 0) {
        return mako_native_string_clone_ptr(a);
    }
    if (a->data[al - 1] == '/') need_sep = 0;
    if (b->data[0] == '/') need_sep = 0;
    size_t n = al + bl + (need_sep ? 1 : 0);
    char *d = malloc(n + 1);
    if (!d) abort();
    memcpy(d, a->data, al);
    size_t o = al;
    if (need_sep) d[o++] = '/';
    memcpy(d + o, b->data, bl);
    d[n] = '\0';
    MakoNativeString *out = malloc(sizeof(*out));
    if (!out) abort();
    out->data = d;
    out->len = n;
    return out;
}

// Value-ABI variants for the LLVM backend.
MakoNativeString mako_native_path_join(MakoNativeString a, MakoNativeString b) {
    /* path_join_ptr returns clone_ptr(a|b) when the other side is empty, and
     * clone_ptr shares immortal headers — here that is a stack slot, so unbox
     * rather than free unconditionally. */
    return mako_native_string_unbox(mako_native_path_join_ptr(&a, &b));
}

int64_t mako_native_str_len(MakoNativeString s) {
    return (int64_t)mako_str_raw_len(s.len);
}

// ---- args / env / files / base64 (pointer ABI) ------------------------------

// Weak argv symbols — populated by the host main when the full runtime links.
char **mako_argv_g __attribute__((weak)) = NULL;
// mako_argc_g is defined earlier as a weak int.

MakoNativeString *mako_native_arg_get_ptr(int64_t i) {
    extern char **mako_argv_g;
    extern int mako_argc_g;
    if (i < 0 || i >= (int64_t)mako_argc_g || !mako_argv_g) {
        return mako_native_string_literal_ptr("", 0);
    }
    const char *s = mako_argv_g[i] ? mako_argv_g[i] : "";
    return mako_native_string_literal_ptr(s, strlen(s));
}

MakoNativeString *mako_native_host_os_ptr(void) {
#if defined(_WIN32) || defined(_WIN64)
    return mako_native_string_literal_ptr("windows", 7);
#elif defined(__APPLE__)
    return mako_native_string_literal_ptr("darwin", 6);
#elif defined(__linux__)
    return mako_native_string_literal_ptr("linux", 5);
#elif defined(__wasi__)
    return mako_native_string_literal_ptr("wasi", 4);
#else
    return mako_native_string_literal_ptr("unknown", 7);
#endif
}

MakoNativeString *mako_native_host_arch_ptr(void) {
#if defined(__aarch64__) || defined(__arm64__)
    return mako_native_string_literal_ptr("arm64", 5);
#elif defined(__x86_64__) || defined(_M_X64) || defined(_M_AMD64)
    return mako_native_string_literal_ptr("x86_64", 6);
#elif defined(__i386__) || defined(_M_IX86)
    return mako_native_string_literal_ptr("x86", 3);
#else
    return mako_native_string_literal_ptr("unknown", 7);
#endif
}

MakoNativeString *mako_native_env_get_ptr(const MakoNativeString *key) {
    const char *k = (key && key->data) ? key->data : "";
    const char *v = getenv(k);
    if (!v) return mako_native_string_literal_ptr("", 0);
    return mako_native_string_literal_ptr(v, strlen(v));
}

int64_t mako_native_env_set_ptr(const MakoNativeString *key, const MakoNativeString *val) {
    const char *k = (key && key->data) ? key->data : "";
    const char *v = (val && val->data) ? val->data : "";
#if defined(__wasi__)
    (void)k;
    (void)v;
    return -1;
#elif defined(_WIN32)
    return _putenv_s(k, v) == 0 ? 0 : -1;
#else
    return setenv(k, v, 1) == 0 ? 0 : -1;
#endif
}

/* Convert a length-delimited native path to a C string. A borrowed view does
 * not guarantee that data[len] is readable, so never probe past the view. */
static const char *mako_native_path_cstr(const MakoNativeString *path, char *scratch,
                                         size_t cap) {
    if (!path || !path->data || !scratch) return NULL;
    size_t plen = mako_str_raw_len(path->len);
    if (plen == 0 || plen >= cap) return NULL;
    if (memchr(path->data, 0, plen) != NULL) return NULL;
    if (mako_str_is_static_len(path->len) && path->data[plen] == '\0') {
        return path->data;
    }
    memcpy(scratch, path->data, plen);
    scratch[plen] = 0;
    return scratch;
}

static MakoNativeString mako_native_empty_str_owned(void) {
    char *buf = malloc(1);
    if (!buf) abort();
    buf[0] = '\0';
    return (MakoNativeString){buf, 0};
}

MakoNativeString mako_native_str_repeat(MakoNativeString s, int64_t n) {
    size_t slen = s.data ? mako_str_raw_len(s.len) : 0;
    if (n <= 0 || slen == 0) return mako_native_empty_str_owned();
    if (n > 1000000) abort();
    size_t total = (size_t)n * slen;
    char *d = malloc(total + 1);
    if (!d) abort();
    if (slen == 1) {
        memset(d, (unsigned char)s.data[0], total);
    } else {
        for (int64_t i = 0; i < n; i++) {
            memcpy(d + (size_t)i * slen, s.data, slen);
        }
    }
    d[total] = '\0';
    return (MakoNativeString){d, total};
}

MakoNativeString *mako_native_str_repeat_ptr(MakoNativeString *s, int64_t n) {
    MakoNativeString val = s ? mako_native_str_repeat(*s, n) : mako_native_empty_str_owned();
    MakoNativeString *out = malloc(sizeof(*out));
    if (!out) abort();
    *out = val;
    return out;
}

/* Whole-file I/O: open + read (skip fstat for small/medium files < 8 KB). */
MakoNativeString mako_native_read_file(MakoNativeString path) {
    char scratch[1024];
    const char *p = mako_native_path_cstr(&path, scratch, sizeof(scratch));
    if (!p) return mako_native_empty_str_owned();
#if defined(_WIN32)
    int fd = _open(p, _O_RDONLY | _O_BINARY);
#else
    int fd = open(p, O_RDONLY);
#endif
    if (fd < 0) return mako_native_empty_str_owned();
    size_t init_cap = 4098;
    char *buf = malloc(init_cap);
    if (!buf) {
#if defined(_WIN32)
        _close(fd);
#else
        close(fd);
#endif
        abort();
    }
#if defined(_WIN32)
    int first_n = _read(fd, buf, (unsigned)(init_cap - 1));
#else
    ssize_t first_n = read(fd, buf, init_cap - 1);
#endif
    if (first_n < 0) {
#if defined(_WIN32)
        _close(fd);
#else
        close(fd);
#endif
        free(buf);
        return mako_native_empty_str_owned();
    }
    size_t got = (size_t)first_n;
    if (got < init_cap - 1) {
#if defined(_WIN32)
        _close(fd);
#else
        close(fd);
#endif
        buf[got] = '\0';
        return (MakoNativeString){buf, got};
    }
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < 0) {
#if defined(_WIN32)
        _close(fd);
#else
        close(fd);
#endif
        free(buf);
        return mako_native_empty_str_owned();
    }
    size_t sz = (size_t)st.st_size;
    if (sz > got) {
        char *nbuf = realloc(buf, sz + 1);
        if (!nbuf) {
#if defined(_WIN32)
            _close(fd);
#else
            close(fd);
#endif
            free(buf);
            abort();
        }
        buf = nbuf;
        while (got < sz) {
#if defined(_WIN32)
            int n = _read(fd, buf + got, (unsigned)(sz - got > 0x7fffffff ? 0x7fffffff : sz - got));
#else
            ssize_t n = read(fd, buf + got, sz - got);
#endif
            if (n < 0) {
#if defined(_WIN32)
                _close(fd);
#else
                close(fd);
#endif
                free(buf);
                return mako_native_empty_str_owned();
            }
            if (n == 0) break;
            got += (size_t)n;
        }
    }
#if defined(_WIN32)
    _close(fd);
#else
    close(fd);
#endif
    buf[got] = '\0';
    return (MakoNativeString){buf, got};
}

MakoNativeString *mako_native_read_file_ptr(const MakoNativeString *path) {
    MakoNativeString val = path ? mako_native_read_file(*path) : mako_native_empty_str_owned();
    MakoNativeString *out = malloc(sizeof(*out));
    if (!out) abort();
    *out = val;
    return out;
}

int64_t mako_native_write_file_ptr(const MakoNativeString *path,
                                   const MakoNativeString *contents) {
    char scratch[1024];
    const char *p = mako_native_path_cstr(path, scratch, sizeof(scratch));
    if (!p) return -1;
#if defined(_WIN32)
    int fd = _open(p, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, 0666);
#else
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0666);
#endif
    if (fd < 0) return -1;
    size_t n = contents && contents->data ? mako_str_raw_len(contents->len) : 0;
    size_t put = 0;
    const char *src = contents && contents->data ? contents->data : "";
    while (put < n) {
#if defined(_WIN32)
        int w = _write(fd, src + put, (unsigned)(n - put > 0x7fffffff ? 0x7fffffff : n - put));
#else
        ssize_t w = write(fd, src + put, n - put);
#endif
        if (w < 0) {
#if defined(_WIN32)
            _close(fd);
#else
            close(fd);
#endif
            return -1;
        }
        if (w == 0) break;
        put += (size_t)w;
    }
#if defined(_WIN32)
    if (_close(fd) != 0) return -1;
#else
    if (close(fd) != 0) return -1;
#endif
    return (put == n) ? 0 : -1;
}

static const char MAKO_NATIVE_B64[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

MakoNativeString *mako_native_base64_encode_ptr(const MakoNativeString *s) {
    size_t n = s && s->data ? mako_str_raw_len(s->len) : 0;
    size_t out_len = 4 * ((n + 2) / 3);
    char *o = malloc(out_len + 1);
    if (!o) abort();
    size_t j = 0;
    const char *data = s && s->data ? s->data : "";
    for (size_t i = 0; i < n; i += 3) {
        unsigned int v = (unsigned char)data[i] << 16;
        if (i + 1 < n) v |= (unsigned char)data[i + 1] << 8;
        if (i + 2 < n) v |= (unsigned char)data[i + 2];
        o[j++] = MAKO_NATIVE_B64[(v >> 18) & 63];
        o[j++] = MAKO_NATIVE_B64[(v >> 12) & 63];
        o[j++] = (i + 1 < n) ? MAKO_NATIVE_B64[(v >> 6) & 63] : '=';
        o[j++] = (i + 2 < n) ? MAKO_NATIVE_B64[v & 63] : '=';
    }
    o[j] = 0;
    MakoNativeString *out = malloc(sizeof(*out));
    if (!out) abort();
    out->data = o;
    out->len = j;
    return out;
}

static int mako_native_b64_val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

MakoNativeString *mako_native_base64_decode_ptr(const MakoNativeString *s) {
    size_t n = s && s->data ? mako_str_raw_len(s->len) : 0;
    size_t cap = n / 4 * 3 + 4;
    char *o = malloc(cap + 1);
    if (!o) abort();
    const char *data = s && s->data ? s->data : "";
    size_t clean_len = 0;
    size_t pad = 0;
    int seen_pad = 0;
    for (size_t i = 0; i < n; i++) {
        char c = data[i];
        if (c == '\n' || c == '\r') continue;
        if (c == '=') {
            seen_pad = 1;
            pad++;
            clean_len++;
            if (pad > 2) {
                free(o);
                return mako_native_string_literal_ptr("", 0);
            }
            continue;
        }
        if (seen_pad || mako_native_b64_val(c) < 0) {
            free(o);
            return mako_native_string_literal_ptr("", 0);
        }
        clean_len++;
    }
    if ((clean_len % 4) != 0) {
        free(o);
        return mako_native_string_literal_ptr("", 0);
    }
    size_t j = 0;
    unsigned int buf = 0;
    int bits = 0;
    for (size_t i = 0; i < n; i++) {
        if (data[i] == '=') break;
        if (data[i] == '\n' || data[i] == '\r') continue;
        int v = mako_native_b64_val(data[i]);
        buf = (buf << 6) | (unsigned int)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            o[j++] = (char)((buf >> bits) & 0xff);
        }
    }
    o[j] = 0;
    MakoNativeString *out = malloc(sizeof(*out));
    if (!out) abort();
    out->data = o;
    out->len = j;
    return out;
}

// Value-ABI aliases for LLVM.
MakoNativeString mako_native_arg_get(int64_t i) {
    MakoNativeString *p = mako_native_arg_get_ptr(i);
    MakoNativeString out = *p;
    free(p);
    return out;
}

MakoNativeString mako_native_host_os(void) {
    MakoNativeString *p = mako_native_host_os_ptr();
    MakoNativeString out = *p;
    free(p);
    return out;
}

MakoNativeString mako_native_host_arch(void) {
    MakoNativeString *p = mako_native_host_arch_ptr();
    MakoNativeString out = *p;
    free(p);
    return out;
}

MakoNativeString mako_native_env_get(MakoNativeString key) {
    MakoNativeString *p = mako_native_env_get_ptr(&key);
    MakoNativeString out = *p;
    free(p);
    return out;
}

int64_t mako_native_env_set(MakoNativeString key, MakoNativeString val) {
    return mako_native_env_set_ptr(&key, &val);
}

int64_t mako_native_write_file(MakoNativeString path, MakoNativeString contents) {
    return mako_native_write_file_ptr(&path, &contents);
}

MakoNativeString mako_native_base64_encode(MakoNativeString s) {
    MakoNativeString *p = mako_native_base64_encode_ptr(&s);
    MakoNativeString out = *p;
    free(p);
    return out;
}

MakoNativeString mako_native_base64_decode(MakoNativeString s) {
    MakoNativeString *p = mako_native_base64_decode_ptr(&s);
    MakoNativeString out = *p;
    free(p);
    return out;
}

int64_t mako_native_str_contains_ptr(const MakoNativeString *hay,
                                     const MakoNativeString *needle) {
    size_t nlen = needle && needle->data ? mako_str_raw_len(needle->len) : 0;
    if (!needle || nlen == 0) return 1;
    size_t hlen = hay && hay->data ? mako_str_raw_len(hay->len) : 0;
    if (!hay || !hay->data || nlen > hlen) return 0;
    for (size_t i = 0; i + nlen <= hlen; i++) {
        if (memcmp(hay->data + i, needle->data, nlen) == 0) return 1;
    }
    return 0;
}

int64_t mako_native_str_contains(MakoNativeString hay, MakoNativeString needle) {
    return mako_native_str_contains_ptr(&hay, &needle);
}

void mako_native_assert(int64_t cond) {
    if (!cond) {
        fputs("assert failed\n", stderr);
        fflush(stderr);
        abort();
    }
}

void mako_native_assert_eq(int64_t a, int64_t b) {
    if (a != b) {
        fprintf(stderr, "assert_eq failed: got %lld, want %lld\n",
                (long long)a, (long long)b);
        fflush(stderr);
        abort();
    }
}

// ---- []bool (thin wrappers over []byte: 0/1 elements) -----------------------

typedef MakoNativeByteSlice MakoNativeBoolSlice;

MakoNativeBoolSlice *mako_native_bool_slice_make_ptr(int64_t len, int64_t cap) {
    return mako_native_byte_slice_make_ptr(len, cap);
}

int64_t mako_native_bool_slice_len_ptr(const MakoNativeBoolSlice *v) {
    return mako_native_byte_slice_len_ptr(v);
}

int64_t mako_native_bool_slice_cap_ptr(const MakoNativeBoolSlice *v) {
    return mako_native_byte_slice_cap_ptr(v);
}

int64_t mako_native_bool_slice_get_ptr(const MakoNativeBoolSlice *v, int64_t index) {
    return mako_native_byte_slice_get_ptr(v, index) != 0 ? 1 : 0;
}

void mako_native_bool_slice_set_ptr(MakoNativeBoolSlice *v, int64_t index, int64_t element) {
    mako_native_byte_slice_set_ptr(v, index, element ? 1 : 0);
}

MakoNativeBoolSlice *mako_native_bool_slice_append_ptr(MakoNativeBoolSlice *v, int64_t element) {
    return mako_native_byte_slice_append_ptr(v, element ? 1 : 0);
}

MakoNativeBoolSlice *mako_native_bool_slice_clone_ptr(const MakoNativeBoolSlice *v) {
    return mako_native_byte_slice_clone_ptr(v);
}

MakoNativeBoolSlice *mako_native_bool_slice_borrow_ptr(const MakoNativeBoolSlice *v) {
    return mako_native_byte_slice_borrow_ptr(v);
}

void mako_native_bool_slice_drop_ptr(MakoNativeBoolSlice *v) {
    mako_native_byte_slice_drop_ptr(v);
}

int64_t mako_native_bool_slice_copy_ptr(MakoNativeBoolSlice *dst, const MakoNativeBoolSlice *src) {
    return mako_native_byte_slice_copy_ptr(dst, src);
}

MakoNativeFloatSlice *mako_native_maps_values_ii_as_float_ptr(const MakoNativeMapII *m) {
    int64_t n = (int64_t)mako_native_map_ii_len(m);
    MakoNativeFloatSlice *out = mako_native_float_slice_make_ptr(n, n);
    if (!m || !m->state || !n) return out;
    uint8_t *state = mako_native_map_ii_state(m);
    int64_t *vals = mako_native_map_ii_vals(m);
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (state[i] == MAKO_NMAP_FULL) {
            union { int64_t i; double d; } u;
            u.i = vals[i];
            out->data[j++] = u.d;
        }
    }
    out->len = j;
    return out;
}

MakoNativeFloatSlice *mako_native_maps_values_si_as_float_ptr(const MakoNativeMapSI *m) {
    int64_t n = m ? (int64_t)m->len : 0;
    MakoNativeFloatSlice *out = mako_native_float_slice_make_ptr(n, n);
    if (!m || !n) return out;
    size_t j = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (m->state[i] == MAKO_NMAP_FULL) {
            union { int64_t i; double d; } u;
            u.i = m->vals[i];
            out->data[j++] = u.d;
        }
    }
    out->len = j;
    return out;
}
