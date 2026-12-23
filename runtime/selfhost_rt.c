/*
 * Minimal platform ABI shim for the self-hosted Mako compiler (makoc).
 *
 * Value representation (uniform 64-bit word ABI):
 *   int        -> int64_t
 *   bool       -> int64_t (0 or 1)
 *   float      -> IEEE-754 double bit-cast into int64_t
 *   string     -> MakoShStr*
 *   StrBuilder -> MakoShBuilder*
 *   []T        -> MakoShSlice* (all elements are 64-bit words)
 *   map[K]V    -> MakoShMap*
 *   struct     -> int64_t* (flat array of 64-bit fields)
 *   enum/tuple -> int64_t* (enum: [tag, payload...]; tuple: [f0, f1, ...])
 *   closure    -> MakoShClosure* ({ fn_ptr, env[] })
 *   chan/crew/actor -> opaque handle pointers
 *
 * All user Mako code (including the entire self-hosted compiler itself) is
 * compiled directly to native machine code by makoc. This file provides only
 * the OS, memory, string, slice, map, float, and POSIX-thread ABI primitives.
 */

#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif
#ifdef __APPLE__
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE 1
#endif
#endif
#endif
#define _CRT_SECURE_NO_WARNINGS 1
#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#define SH_TLS __declspec(thread)
typedef HANDLE sh_thread_t;
typedef CRITICAL_SECTION sh_mutex_t;
typedef CONDITION_VARIABLE sh_cond_t;
typedef struct {
    void *(*fn)(void *);
    void *arg;
} ShWinThreadStart;
static DWORD WINAPI sh_win_thread_trampoline(LPVOID raw) {
    ShWinThreadStart *st = (ShWinThreadStart *)raw;
    void *(*fn)(void *) = st->fn;
    void *arg = st->arg;
    free(st);
    fn(arg);
    return 0;
}
static int sh_thread_create(sh_thread_t *t, void *(*fn)(void *), void *arg) {
    ShWinThreadStart *st = (ShWinThreadStart *)malloc(sizeof(ShWinThreadStart));
    if (!st) return -1;
    st->fn = fn;
    st->arg = arg;
    *t = CreateThread(NULL, 0, sh_win_thread_trampoline, st, 0, NULL);
    if (!*t) { free(st); return -1; }
    return 0;
}
static void sh_thread_join(sh_thread_t t) {
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
}
static void sh_mutex_init(sh_mutex_t *m) { InitializeCriticalSection(m); }
static void sh_mutex_destroy(sh_mutex_t *m) { DeleteCriticalSection(m); }
static void sh_mutex_lock(sh_mutex_t *m) { EnterCriticalSection(m); }
static void sh_mutex_unlock(sh_mutex_t *m) { LeaveCriticalSection(m); }
static void sh_cond_init(sh_cond_t *c) { InitializeConditionVariable(c); }
static void sh_cond_wait(sh_cond_t *c, sh_mutex_t *m) { SleepConditionVariableCS(c, m, INFINITE); }
static void sh_cond_signal(sh_cond_t *c) { WakeConditionVariable(c); }
static void sh_cond_broadcast(sh_cond_t *c) { WakeAllConditionVariable(c); }
static void sh_sleep_ns(int64_t ns) {
    DWORD ms = (DWORD)(ns / 1000000);
    if (ms == 0 && ns > 0) ms = 1;
    Sleep(ms);
}
int64_t mako_sh_now_ns(void) {
    LARGE_INTEGER freq, cnt;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&cnt);
    return (int64_t)((double)cnt.QuadPart * 1e9 / (double)freq.QuadPart);
}
#else
#include <dirent.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#define SH_TLS _Thread_local
typedef pthread_t sh_thread_t;
typedef pthread_mutex_t sh_mutex_t;
typedef pthread_cond_t sh_cond_t;
static int sh_thread_create(sh_thread_t *t, void *(*fn)(void *), void *arg) {
    return pthread_create(t, NULL, fn, arg);
}
static void sh_thread_join(sh_thread_t t) { pthread_join(t, NULL); }
static void sh_mutex_init(sh_mutex_t *m) { pthread_mutex_init(m, NULL); }
static void sh_mutex_destroy(sh_mutex_t *m) { pthread_mutex_destroy(m); }
static void sh_mutex_lock(sh_mutex_t *m) { pthread_mutex_lock(m); }
static void sh_mutex_unlock(sh_mutex_t *m) { pthread_mutex_unlock(m); }
static void sh_cond_init(sh_cond_t *c) { pthread_cond_init(c, NULL); }
static void sh_cond_wait(sh_cond_t *c, sh_mutex_t *m) { pthread_cond_wait(c, m); }
static void sh_cond_signal(sh_cond_t *c) { pthread_cond_signal(c); }
static void sh_cond_broadcast(sh_cond_t *c) { pthread_cond_broadcast(c); }
static void sh_sleep_ns(int64_t ns) {
    struct timespec ts;
    ts.tv_sec = (time_t)(ns / 1000000000LL);
    ts.tv_nsec = (long)(ns % 1000000000LL);
    nanosleep(&ts, NULL);
}
int64_t mako_sh_now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}
#endif

typedef struct {
    const char *data;
    int64_t len;
    int64_t owned; /* 0 = static data (free struct only), 1 = heap data+struct, -1 = arena (no-op) */
} MakoShStr;

typedef struct {
    char *data;
    int64_t len;
    int64_t cap;
} MakoShBuilder;

typedef struct {
    int64_t *data;
    int64_t len;
    int64_t cap;
} MakoShSlice;

typedef struct {
    int64_t key;
    int64_t val;
    int8_t used; /* 0 = empty, 1 = occupied, 2 = tombstone */
} MakoShMapEntry;

typedef struct {
    MakoShMapEntry *entries;
    int64_t cap;
    int64_t len;
    int64_t is_str_key;
    int64_t *order; /* insertion-ordered keys for deterministic iteration */
    int64_t order_len;
    int64_t order_cap;
} MakoShMap;

typedef int64_t (*MakoShThunkFn)(void *env);
typedef int64_t (*MakoShMapFn)(void *env, int64_t elem);
typedef int64_t (*MakoShActorFn)(void *env, int64_t state, int64_t msg);

typedef struct {
    void *fn_ptr;
    int64_t env[];
} MakoShClosure;

typedef struct {
    sh_thread_t thread;
    MakoShClosure *closure;
    int64_t result;
    int joined;
} MakoShTaskArg;

typedef struct {
    MakoShTaskArg **args;
    int64_t len;
    int64_t cap;
    int cancelled;
} MakoShCrew;

typedef struct {
    sh_mutex_t mu;
    sh_cond_t not_empty;
    sh_cond_t not_full;
    int64_t *buf;
    int64_t cap;
    int64_t head;
    int64_t tail;
    int64_t count;
    int closed;
} MakoShChan;

typedef struct {
    sh_thread_t thread;
    MakoShChan *mailbox;
    MakoShClosure *handler;
    int64_t state;
    int started;
} MakoShActor;

typedef struct MakoShArenaSlab {
    struct MakoShArenaSlab *next;
    size_t used;
    size_t cap;
    char data[];
} MakoShArenaSlab;

typedef struct {
    MakoShArenaSlab *head;
} MakoShArena;

static int g_mako_argc = 0;
static char **g_mako_argv = NULL;

extern void mako_main(void);
static void sh_lit_init_once(void);

int main(int argc, char **argv) {
    g_mako_argc = argc;
    g_mako_argv = argv;
    sh_lit_init_once();
    mako_main();
    fflush(stdout);
    fflush(stderr);
    return 0;
}

static void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) {
        fprintf(stderr, "mako selfhost runtime: out of memory\n");
        abort();
    }
    return p;
}

static void *xcalloc(size_t count, size_t size) {
    void *p = calloc(count ? count : 1, size ? size : 1);
    if (!p) {
        fprintf(stderr, "mako selfhost runtime: out of memory\n");
        abort();
    }
    return p;
}

static void *xrealloc(void *ptr, size_t n) {
    void *p = realloc(ptr, n ? n : 1);
    if (!p) {
        fprintf(stderr, "mako selfhost runtime: out of memory\n");
        abort();
    }
    return p;
}

static char *sh_to_cstr(const MakoShStr *s) {
    int64_t n = (s && s->data && s->len > 0) ? s->len : 0;
    char *buf = (char *)xmalloc((size_t)n + 1);
    if (n > 0) memcpy(buf, s->data, (size_t)n);
    buf[n] = '\0';
    return buf;
}

/* ---- Strings ------------------------------------------------------------ */

#define SH_LIT_POOL_CAP 8192u
static MakoShStr g_sh_lit_pool[SH_LIT_POOL_CAP];
static sh_mutex_t g_sh_lit_mu;
static int g_sh_lit_mu_inited = 0;

static void sh_lit_init_once(void) {
    if (!g_sh_lit_mu_inited) {
        sh_mutex_init(&g_sh_lit_mu);
        g_sh_lit_mu_inited = 1;
    }
}

MakoShStr *mako_sh_str_lit(const char *data, int64_t len) {
    const char *d = data ? data : "";
    int64_t l = len > 0 ? len : 0;
    uint32_t h = (uint32_t)(((uintptr_t)d >> 2) * 2654435761u) & (SH_LIT_POOL_CAP - 1u);
    for (uint32_t step = 0; step < 32u; step++) {
        uint32_t idx = (h + step) & (SH_LIT_POOL_CAP - 1u);
        if (g_sh_lit_pool[idx].data == d && g_sh_lit_pool[idx].len == l && g_sh_lit_pool[idx].owned == -1) {
            return &g_sh_lit_pool[idx];
        }
        if (g_sh_lit_pool[idx].data == NULL) break;
    }
    sh_mutex_lock(&g_sh_lit_mu);
    for (uint32_t step = 0; step < 32u; step++) {
        uint32_t idx = (h + step) & (SH_LIT_POOL_CAP - 1u);
        if (g_sh_lit_pool[idx].data == d && g_sh_lit_pool[idx].len == l && g_sh_lit_pool[idx].owned == -1) {
            sh_mutex_unlock(&g_sh_lit_mu);
            return &g_sh_lit_pool[idx];
        }
        if (g_sh_lit_pool[idx].data == NULL) {
            g_sh_lit_pool[idx].len = l;
            g_sh_lit_pool[idx].owned = -1;
            g_sh_lit_pool[idx].data = d;
            sh_mutex_unlock(&g_sh_lit_mu);
            return &g_sh_lit_pool[idx];
        }
    }
    sh_mutex_unlock(&g_sh_lit_mu);
    MakoShStr *out = (MakoShStr *)xmalloc(sizeof(MakoShStr));
    out->data = d;
    out->len = l;
    out->owned = 0;
    return out;
}

static MakoShStr *sh_str_copy(const char *data, int64_t len) {
    if (len < 0) len = 0;
    char *buf = (char *)xmalloc((size_t)len + 1);
    if (len > 0 && data) memcpy(buf, data, (size_t)len);
    buf[len] = '\0';
    MakoShStr *out = (MakoShStr *)xmalloc(sizeof(MakoShStr));
    out->data = buf;
    out->len = len;
    out->owned = 1;
    return out;
}

static MakoShStr *sh_str_from_cstr(const char *cstr) {
    if (!cstr) return sh_str_copy("", 0);
    return sh_str_copy(cstr, (int64_t)strlen(cstr));
}

int64_t mako_sh_str_len(const MakoShStr *s) {
    return s ? s->len : 0;
}

int64_t mako_sh_str_byte_at(const MakoShStr *s, int64_t idx) {
    if (!s || !s->data || idx < 0 || idx >= s->len) return 0;
    return (int64_t)(unsigned char)s->data[idx];
}

MakoShStr *mako_sh_str_slice(const MakoShStr *s, int64_t lo, int64_t hi) {
    if (!s || !s->data) return sh_str_copy("", 0);
    if (hi < 0) hi = s->len;
    if (lo < 0) lo = 0;
    if (hi > s->len) hi = s->len;
    if (lo >= hi) return sh_str_copy("", 0);
    return sh_str_copy(s->data + lo, hi - lo);
}

MakoShStr *mako_sh_str_concat(const MakoShStr *a, const MakoShStr *b) {
    int64_t al = (a && a->data && a->len > 0) ? a->len : 0;
    int64_t bl = (b && b->data && b->len > 0) ? b->len : 0;
    int64_t total = al + bl;
    char *buf = (char *)xmalloc((size_t)total + 1);
    if (al > 0) memcpy(buf, a->data, (size_t)al);
    if (bl > 0) memcpy(buf + al, b->data, (size_t)bl);
    buf[total] = '\0';
    MakoShStr *out = (MakoShStr *)xmalloc(sizeof(MakoShStr));
    out->data = buf;
    out->len = total;
    out->owned = 1;
    return out;
}

int64_t mako_sh_str_eq(const MakoShStr *a, const MakoShStr *b) {
    if (a == b) return 1;
    int64_t al = (a && a->data && a->len > 0) ? a->len : 0;
    int64_t bl = (b && b->data && b->len > 0) ? b->len : 0;
    if (al != bl) return 0;
    if (al == 0) return 1;
    return memcmp(a->data, b->data, (size_t)al) == 0 ? 1 : 0;
}

int64_t mako_sh_str_ne(const MakoShStr *a, const MakoShStr *b) {
    return mako_sh_str_eq(a, b) ? 0 : 1;
}

MakoShStr *mako_sh_format_int(int64_t v) {
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%lld", (long long)v);
    if (n < 0) n = 0;
    return sh_str_copy(buf, (int64_t)n);
}

MakoShStr *mako_sh_format_bool(int64_t v) {
    return v ? mako_sh_str_lit("true", 4) : mako_sh_str_lit("false", 5);
}

/* ---- Floats (IEEE-754 double bit-cast in int64_t) ----------------------- */

static double bits_to_f64(int64_t bits) {
    double d;
    memcpy(&d, &bits, sizeof(double));
    return d;
}

static int64_t f64_to_bits(double d) {
    int64_t bits;
    memcpy(&bits, &d, sizeof(double));
    return bits;
}

int64_t mako_sh_parse_float(const MakoShStr *s) {
    char *cstr = sh_to_cstr(s);
    double d = strtod(cstr, NULL);
    free(cstr);
    return f64_to_bits(d);
}

MakoShStr *mako_sh_format_float(int64_t bits) {
    char buf[64];
    int n = snprintf(buf, sizeof(buf), "%g", bits_to_f64(bits));
    if (n < 0) n = 0;
    return sh_str_copy(buf, (int64_t)n);
}

int64_t mako_sh_float_add(int64_t a, int64_t b) { return f64_to_bits(bits_to_f64(a) + bits_to_f64(b)); }
int64_t mako_sh_float_sub(int64_t a, int64_t b) { return f64_to_bits(bits_to_f64(a) - bits_to_f64(b)); }
int64_t mako_sh_float_mul(int64_t a, int64_t b) { return f64_to_bits(bits_to_f64(a) * bits_to_f64(b)); }
int64_t mako_sh_float_div(int64_t a, int64_t b) { return f64_to_bits(bits_to_f64(a) / bits_to_f64(b)); }
int64_t mako_sh_float_neg(int64_t a) { return f64_to_bits(-bits_to_f64(a)); }
int64_t mako_sh_float_eq(int64_t a, int64_t b) { return bits_to_f64(a) == bits_to_f64(b) ? 1 : 0; }
int64_t mako_sh_float_ne(int64_t a, int64_t b) { return bits_to_f64(a) != bits_to_f64(b) ? 1 : 0; }
int64_t mako_sh_float_lt(int64_t a, int64_t b) { return bits_to_f64(a) < bits_to_f64(b) ? 1 : 0; }
int64_t mako_sh_float_le(int64_t a, int64_t b) { return bits_to_f64(a) <= bits_to_f64(b) ? 1 : 0; }
int64_t mako_sh_float_gt(int64_t a, int64_t b) { return bits_to_f64(a) > bits_to_f64(b) ? 1 : 0; }
int64_t mako_sh_float_ge(int64_t a, int64_t b) { return bits_to_f64(a) >= bits_to_f64(b) ? 1 : 0; }

/* ---- Printing & Panic --------------------------------------------------- */

void mako_sh_print(const MakoShStr *s) {
    if (s && s->data && s->len > 0) {
        fwrite(s->data, 1, (size_t)s->len, stdout);
    }
    fputc('\n', stdout);
    fflush(stdout);
}

void mako_sh_print_int(int64_t v) {
    printf("%lld\n", (long long)v);
    fflush(stdout);
}

void mako_sh_print_bool(int64_t v) {
    puts(v ? "true" : "false");
    fflush(stdout);
}

void mako_sh_print_float(int64_t bits) {
    printf("%g\n", bits_to_f64(bits));
    fflush(stdout);
}

void mako_sh_panic(const MakoShStr *msg) {
    fprintf(stderr, "panic: ");
    if (msg && msg->data && msg->len > 0) {
        fwrite(msg->data, 1, (size_t)msg->len, stderr);
    }
    fputc('\n', stderr);
    fflush(stderr);
    exit(1);
}

/* ---- StrBuilder --------------------------------------------------------- */

MakoShBuilder *mako_sh_sb_new(void) {
    MakoShBuilder *b = (MakoShBuilder *)xmalloc(sizeof(MakoShBuilder));
    b->cap = 64;
    b->len = 0;
    b->data = (char *)xmalloc((size_t)b->cap);
    return b;
}

int64_t mako_sh_sb_len(const MakoShBuilder *b) {
    return b ? b->len : 0;
}

static void sb_reserve(MakoShBuilder *b, int64_t extra) {
    int64_t need = b->len + extra;
    if (need <= b->cap) return;
    int64_t ncap = b->cap ? b->cap : 64;
    while (ncap < need) ncap *= 2;
    b->data = (char *)xrealloc(b->data, (size_t)ncap);
    b->cap = ncap;
}

void mako_sh_sb_write(MakoShBuilder *b, const MakoShStr *s) {
    if (!b || !s || !s->data || s->len <= 0) return;
    sb_reserve(b, s->len);
    memcpy(b->data + b->len, s->data, (size_t)s->len);
    b->len += s->len;
}

void mako_sh_sb_write_byte(MakoShBuilder *b, int64_t byte_val) {
    if (!b) return;
    sb_reserve(b, 1);
    b->data[b->len++] = (char)(byte_val & 0xFF);
}

MakoShStr *mako_sh_sb_string(const MakoShBuilder *b) {
    if (!b || !b->data || b->len <= 0) return sh_str_copy("", 0);
    return sh_str_copy(b->data, b->len);
}

/* ---- Slices (uniform 64-bit elements) ----------------------------------- */

MakoShSlice *mako_sh_slice_make(int64_t len, int64_t cap) {
    if (len < 0) len = 0;
    if (cap < len) cap = len;
    MakoShSlice *sl = (MakoShSlice *)xmalloc(sizeof(MakoShSlice));
    sl->len = len;
    sl->cap = cap;
    sl->data = cap > 0 ? (int64_t *)xcalloc((size_t)cap, sizeof(int64_t)) : NULL;
    return sl;
}

int64_t mako_sh_slice_len(const MakoShSlice *sl) {
    return sl ? sl->len : 0;
}

int64_t mako_sh_slice_cap(const MakoShSlice *sl) {
    return sl ? sl->cap : 0;
}

int64_t mako_sh_slice_get(const MakoShSlice *sl, int64_t idx) {
    if (!sl || idx < 0 || idx >= sl->len) {
        fprintf(stderr, "mako selfhost runtime: slice index %lld out of bounds (len %lld)\n",
                (long long)idx, (long long)(sl ? sl->len : -1));
        abort();
    }
    return sl->data[idx];
}

void mako_sh_slice_set(MakoShSlice *sl, int64_t idx, int64_t val) {
    if (!sl || idx < 0 || idx >= sl->len) {
        fprintf(stderr, "mako selfhost runtime: slice set index %lld out of bounds (len %lld)\n",
                (long long)idx, (long long)(sl ? sl->len : -1));
        abort();
    }
    sl->data[idx] = val;
}

MakoShSlice *mako_sh_slice_append(MakoShSlice *sl, int64_t val) {
    if (!sl) sl = mako_sh_slice_make(0, 8);
    if (sl->len >= sl->cap) {
        int64_t ncap = sl->cap > 0 ? sl->cap * 2 : 8;
        sl->data = (int64_t *)xrealloc(sl->data, (size_t)ncap * sizeof(int64_t));
        sl->cap = ncap;
    }
    sl->data[sl->len++] = val;
    return sl;
}

MakoShSlice *mako_sh_slice_slice(const MakoShSlice *sl, int64_t lo, int64_t hi) {
    if (!sl) return mako_sh_slice_make(0, 0);
    if (hi < 0) hi = sl->len;
    if (lo < 0) lo = 0;
    if (hi > sl->len) hi = sl->len;
    if (lo >= hi) return mako_sh_slice_make(0, 0);
    int64_t n = hi - lo;
    MakoShSlice *out = mako_sh_slice_make(n, n);
    memcpy(out->data, sl->data + lo, (size_t)n * sizeof(int64_t));
    return out;
}

/* ---- Maps (open-addressed hash table, int or string keys) --------------- */

static uint64_t sh_hash_key(int64_t key, int64_t is_str_key) {
    if (is_str_key) {
        const MakoShStr *s = (const MakoShStr *)(uintptr_t)key;
        uint64_t h = 1469598103934665603ULL;
        if (s && s->data && s->len > 0) {
            for (int64_t i = 0; i < s->len; i++) {
                h ^= (uint64_t)(unsigned char)s->data[i];
                h *= 1099511628211ULL;
            }
        }
        return h;
    }
    uint64_t x = (uint64_t)key;
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return x;
}

static int sh_key_eq(int64_t a, int64_t b, int64_t is_str_key) {
    if (is_str_key) {
        return (int)mako_sh_str_eq((const MakoShStr *)(uintptr_t)a,
                                   (const MakoShStr *)(uintptr_t)b);
    }
    return a == b;
}

static void sh_map_rehash(MakoShMap *m, int64_t new_cap) {
    MakoShMapEntry *old = m->entries;
    int64_t old_cap = m->cap;
    m->entries = (MakoShMapEntry *)xcalloc((size_t)new_cap, sizeof(MakoShMapEntry));
    m->cap = new_cap;
    m->len = 0;
    for (int64_t i = 0; i < old_cap; i++) {
        if (old[i].used == 1) {
            uint64_t idx = sh_hash_key(old[i].key, m->is_str_key) & (uint64_t)(new_cap - 1);
            while (m->entries[idx].used == 1) {
                idx = (idx + 1) & (uint64_t)(new_cap - 1);
            }
            m->entries[idx] = old[i];
            m->len++;
        }
    }
    free(old);
}

MakoShMap *mako_sh_map_make(int64_t is_str_key, int64_t cap_hint) {
    int64_t cap = 16;
    while (cap < cap_hint * 2) cap *= 2;
    MakoShMap *m = (MakoShMap *)xmalloc(sizeof(MakoShMap));
    m->entries = (MakoShMapEntry *)xcalloc((size_t)cap, sizeof(MakoShMapEntry));
    m->cap = cap;
    m->len = 0;
    m->is_str_key = is_str_key ? 1 : 0;
    m->order = (int64_t *)xmalloc(16 * sizeof(int64_t));
    m->order_len = 0;
    m->order_cap = 16;
    return m;
}

int64_t mako_sh_map_len(const MakoShMap *m) {
    return m ? m->len : 0;
}

int64_t mako_sh_map_has(const MakoShMap *m, int64_t key) {
    if (!m || m->cap == 0) return 0;
    uint64_t mask = (uint64_t)(m->cap - 1);
    uint64_t idx = sh_hash_key(key, m->is_str_key) & mask;
    for (int64_t p = 0; p < m->cap; p++) {
        if (m->entries[idx].used == 0) return 0;
        if (m->entries[idx].used == 1 && sh_key_eq(m->entries[idx].key, key, m->is_str_key)) {
            return 1;
        }
        idx = (idx + 1) & mask;
    }
    return 0;
}

int64_t mako_sh_map_get(const MakoShMap *m, int64_t key) {
    if (!m || m->cap == 0) return 0;
    uint64_t mask = (uint64_t)(m->cap - 1);
    uint64_t idx = sh_hash_key(key, m->is_str_key) & mask;
    for (int64_t p = 0; p < m->cap; p++) {
        if (m->entries[idx].used == 0) return 0;
        if (m->entries[idx].used == 1 && sh_key_eq(m->entries[idx].key, key, m->is_str_key)) {
            return m->entries[idx].val;
        }
        idx = (idx + 1) & mask;
    }
    return 0;
}

void mako_sh_map_set(MakoShMap *m, int64_t key, int64_t val) {
    if (!m) return;
    if ((m->len + 1) * 10 >= m->cap * 7) {
        sh_map_rehash(m, m->cap * 2);
    }
    uint64_t mask = (uint64_t)(m->cap - 1);
    uint64_t idx = sh_hash_key(key, m->is_str_key) & mask;
    int64_t first_tomb = -1;
    for (int64_t p = 0; p < m->cap; p++) {
        if (m->entries[idx].used == 0) {
            int64_t dst = first_tomb >= 0 ? first_tomb : (int64_t)idx;
            m->entries[dst].key = key;
            m->entries[dst].val = val;
            m->entries[dst].used = 1;
            m->len++;
            if (m->order_len >= m->order_cap) {
                m->order_cap *= 2;
                m->order = (int64_t *)xrealloc(m->order, (size_t)m->order_cap * sizeof(int64_t));
            }
            m->order[m->order_len++] = key;
            return;
        }
        if (m->entries[idx].used == 1 && sh_key_eq(m->entries[idx].key, key, m->is_str_key)) {
            m->entries[idx].val = val;
            return;
        }
        if (m->entries[idx].used == 2 && first_tomb < 0) {
            first_tomb = (int64_t)idx;
        }
        idx = (idx + 1) & mask;
    }
}

void mako_sh_map_delete(MakoShMap *m, int64_t key) {
    if (!m || m->cap == 0) return;
    uint64_t mask = (uint64_t)(m->cap - 1);
    uint64_t idx = sh_hash_key(key, m->is_str_key) & mask;
    for (int64_t p = 0; p < m->cap; p++) {
        if (m->entries[idx].used == 0) return;
        if (m->entries[idx].used == 1 && sh_key_eq(m->entries[idx].key, key, m->is_str_key)) {
            m->entries[idx].used = 2;
            m->len--;
            return;
        }
        idx = (idx + 1) & mask;
    }
}

MakoShSlice *mako_sh_map_keys(const MakoShMap *m) {
    MakoShSlice *out = mako_sh_slice_make(0, m ? m->len : 0);
    if (!m) return out;
    for (int64_t i = 0; i < m->order_len; i++) {
        if (mako_sh_map_has(m, m->order[i])) {
            out = mako_sh_slice_append(out, m->order[i]);
        }
    }
    return out;
}

MakoShSlice *mako_sh_map_values(const MakoShMap *m) {
    MakoShSlice *out = mako_sh_slice_make(0, m ? m->len : 0);
    if (!m) return out;
    for (int64_t i = 0; i < m->order_len; i++) {
        if (mako_sh_map_has(m, m->order[i])) {
            out = mako_sh_slice_append(out, mako_sh_map_get(m, m->order[i]));
        }
    }
    return out;
}

/* ---- Structs & Closures ------------------------------------------------- */

int64_t *mako_sh_struct_alloc(int64_t nfields) {
    return (int64_t *)xcalloc((size_t)(nfields > 0 ? nfields : 1), sizeof(int64_t));
}

int64_t *mako_sh_struct_clone(const int64_t *src, int64_t nfields) {
    size_t n = (size_t)(nfields > 0 ? nfields : 1);
    int64_t *dst = (int64_t *)xmalloc(n * sizeof(int64_t));
    if (src && nfields > 0) {
        memcpy(dst, src, (size_t)nfields * sizeof(int64_t));
    } else {
        memset(dst, 0, n * sizeof(int64_t));
    }
    return dst;
}

MakoShClosure *mako_sh_closure_alloc(void *fn_ptr, int64_t ncaps) {
    size_t n = (size_t)(ncaps > 0 ? ncaps : 0);
    MakoShClosure *c = (MakoShClosure *)xcalloc(1, sizeof(MakoShClosure) + n * sizeof(int64_t));
    c->fn_ptr = fn_ptr;
    return c;
}

/* ---- Concurrency: crew / kick / join / fan / chan / select / actor ------ */

static void *sh_task_entry(void *raw) {
    MakoShTaskArg *a = (MakoShTaskArg *)raw;
    MakoShThunkFn fn = (MakoShThunkFn)a->closure->fn_ptr;
    a->result = fn(a->closure);
    return NULL;
}

MakoShCrew *mako_sh_crew_new(void) {
    MakoShCrew *c = (MakoShCrew *)xcalloc(1, sizeof(MakoShCrew));
    return c;
}

MakoShTaskArg *mako_sh_crew_kick_handle(MakoShCrew *c, MakoShClosure *closure) {
    if (!c || !closure) return NULL;
    if (c->len >= c->cap) {
        int64_t ncap = c->cap > 0 ? c->cap * 2 : 8;
        c->args = (MakoShTaskArg **)xrealloc(c->args, (size_t)ncap * sizeof(MakoShTaskArg *));
        c->cap = ncap;
    }
    MakoShTaskArg *arg = (MakoShTaskArg *)xcalloc(1, sizeof(MakoShTaskArg));
    arg->closure = closure;
    c->args[c->len] = arg;
    c->len++;
    if (c->cancelled) {
        arg->joined = 1;
        arg->result = 0;
        return arg;
    }
    arg->joined = 0;
    if (sh_thread_create(&arg->thread, sh_task_entry, arg) != 0) {
        fprintf(stderr, "mako selfhost runtime: thread create failed\n");
        abort();
    }
    return arg;
}

void mako_sh_crew_cancel(MakoShCrew *c) {
    if (c) c->cancelled = 1;
}

int64_t mako_sh_crew_cancelled(MakoShCrew *c) {
    return (c && c->cancelled) ? 1 : 0;
}

void mako_sh_crew_kick(MakoShCrew *c, MakoShClosure *closure) {
    (void)mako_sh_crew_kick_handle(c, closure);
}

int64_t mako_sh_task_join(MakoShTaskArg *arg) {
    if (!arg) return 0;
    if (!arg->joined) {
        sh_thread_join(arg->thread);
        arg->joined = 1;
    }
    return arg->result;
}

int64_t mako_sh_crew_join(MakoShCrew *c) {
    if (!c) return 0;
    for (int64_t i = 0; i < c->len; i++) {
        if (!c->args[i]->joined) {
            sh_thread_join(c->args[i]->thread);
            c->args[i]->joined = 1;
        }
        free(c->args[i]);
    }
    free(c->args);
    free(c);
    return 0;
}

typedef struct {
    MakoShClosure *mapper;
    int64_t elem;
    int64_t result;
} MakoShFanMapArg;

static void *sh_fan_map_entry(void *raw) {
    MakoShFanMapArg *a = (MakoShFanMapArg *)raw;
    MakoShMapFn fn = (MakoShMapFn)a->mapper->fn_ptr;
    a->result = fn(a->mapper, a->elem);
    return NULL;
}

MakoShSlice *mako_sh_fan_map(const MakoShSlice *src, MakoShClosure *mapper) {
    int64_t n = src ? src->len : 0;
    MakoShSlice *out = mako_sh_slice_make(n, n);
    if (n == 0 || !mapper) return out;
    sh_thread_t *threads = (sh_thread_t *)xmalloc((size_t)n * sizeof(sh_thread_t));
    MakoShFanMapArg *args = (MakoShFanMapArg *)xcalloc((size_t)n, sizeof(MakoShFanMapArg));
    for (int64_t i = 0; i < n; i++) {
        args[i].mapper = mapper;
        args[i].elem = src->data[i];
        if (sh_thread_create(&threads[i], sh_fan_map_entry, &args[i]) != 0) {
            fprintf(stderr, "mako selfhost runtime: fan_map thread create failed\n");
            abort();
        }
    }
    for (int64_t i = 0; i < n; i++) {
        sh_thread_join(threads[i]);
        out->data[i] = args[i].result;
    }
    free(threads);
    free(args);
    return out;
}

int64_t mako_sh_sleep_ms(int64_t ms) {
    if (ms <= 0) return 0;
    sh_sleep_ns(ms * 1000000LL);
    return 0;
}

MakoShSlice *mako_sh_fan(const MakoShSlice *closures) {
    int64_t n = closures ? closures->len : 0;
    MakoShSlice *out = mako_sh_slice_make(n, n);
    if (n == 0) return out;
    sh_thread_t *threads = (sh_thread_t *)xmalloc((size_t)n * sizeof(sh_thread_t));
    MakoShTaskArg *args = (MakoShTaskArg *)xcalloc((size_t)n, sizeof(MakoShTaskArg));
    for (int64_t i = 0; i < n; i++) {
        args[i].closure = (MakoShClosure *)(uintptr_t)closures->data[i];
        if (sh_thread_create(&threads[i], sh_task_entry, &args[i]) != 0) {
            fprintf(stderr, "mako selfhost runtime: fan thread create failed\n");
            abort();
        }
    }
    for (int64_t i = 0; i < n; i++) {
        sh_thread_join(threads[i]);
        out->data[i] = args[i].result;
    }
    free(threads);
    free(args);
    return out;
}

MakoShChan *mako_sh_chan_new(int64_t cap) {
    if (cap < 1) cap = 1;
    MakoShChan *ch = (MakoShChan *)xcalloc(1, sizeof(MakoShChan));
    sh_mutex_init(&ch->mu);
    sh_cond_init(&ch->not_empty);
    sh_cond_init(&ch->not_full);
    ch->buf = (int64_t *)xcalloc((size_t)cap, sizeof(int64_t));
    ch->cap = cap;
    return ch;
}

int64_t mako_sh_chan_send(MakoShChan *ch, int64_t val) {
    if (!ch) return 0;
    sh_mutex_lock(&ch->mu);
    while (ch->count == ch->cap && !ch->closed) {
        sh_cond_wait(&ch->not_full, &ch->mu);
    }
    int64_t sent = 0;
    if (!ch->closed) {
        ch->buf[ch->tail] = val;
        ch->tail = (ch->tail + 1) % ch->cap;
        ch->count++;
        sh_cond_signal(&ch->not_empty);
        sent = 1;
    }
    sh_mutex_unlock(&ch->mu);
    return sent;
}

int64_t mako_sh_chan_try_send(MakoShChan *ch, int64_t val) {
    if (!ch) return -1;
    sh_mutex_lock(&ch->mu);
    int64_t rc = 0;
    if (ch->closed) {
        rc = -1;
    } else if (ch->count < ch->cap) {
        ch->buf[ch->tail] = val;
        ch->tail = (ch->tail + 1) % ch->cap;
        ch->count++;
        sh_cond_signal(&ch->not_empty);
        rc = 1;
    }
    sh_mutex_unlock(&ch->mu);
    return rc;
}

int64_t mako_sh_chan_send_timeout(MakoShChan *ch, int64_t val, int64_t timeout_ms) {
    if (!ch) return -1;
    int64_t start_ns = mako_sh_now_ns();
    int64_t limit_ns = timeout_ms > 0 ? timeout_ms * 1000000LL : 0;
    for (;;) {
        int64_t rc = mako_sh_chan_try_send(ch, val);
        if (rc != 0) return rc;
        if (mako_sh_now_ns() - start_ns >= limit_ns) return 0;
        sh_sleep_ns(200000);
    }
}

int64_t mako_sh_chan_try_recv(MakoShChan *ch) {
    if (!ch) return 0;
    sh_mutex_lock(&ch->mu);
    int64_t val = 0;
    if (ch->count > 0) {
        val = ch->buf[ch->head];
        ch->head = (ch->head + 1) % ch->cap;
        ch->count--;
        sh_cond_signal(&ch->not_full);
    }
    sh_mutex_unlock(&ch->mu);
    return val;
}

int64_t mako_sh_chan_recv(MakoShChan *ch) {
    if (!ch) return 0;
    sh_mutex_lock(&ch->mu);
    while (ch->count == 0 && !ch->closed) {
        sh_cond_wait(&ch->not_empty, &ch->mu);
    }
    int64_t val = 0;
    if (ch->count > 0) {
        val = ch->buf[ch->head];
        ch->head = (ch->head + 1) % ch->cap;
        ch->count--;
        sh_cond_signal(&ch->not_full);
    }
    sh_mutex_unlock(&ch->mu);
    return val;
}

void mako_sh_chan_close(MakoShChan *ch) {
    if (!ch) return;
    sh_mutex_lock(&ch->mu);
    ch->closed = 1;
    sh_cond_broadcast(&ch->not_empty);
    sh_cond_broadcast(&ch->not_full);
    sh_mutex_unlock(&ch->mu);
}

int64_t mako_sh_chan_len(MakoShChan *ch) {
    if (!ch) return 0;
    sh_mutex_lock(&ch->mu);
    int64_t n = ch->count;
    sh_mutex_unlock(&ch->mu);
    return n;
}

int64_t mako_sh_chan_cap(MakoShChan *ch) {
    return ch ? ch->cap : 0;
}

static SH_TLS int64_t g_mako_select_val = 0;

int64_t mako_sh_chan_select_value(void) {
    return g_mako_select_val;
}

static int64_t sh_monotonic_ms(void) {
    return mako_sh_now_ns() / 1000000LL;
}

int64_t mako_sh_chan_select_n(const MakoShSlice *chs, int64_t timeout_ms) {
    int64_t n = chs ? chs->len : 0;
    if (n == 0) return 0;
    int64_t start_ms = sh_monotonic_ms();
    for (;;) {
        for (int64_t i = 0; i < n; i++) {
            MakoShChan *ch = (MakoShChan *)(uintptr_t)chs->data[i];
            if (!ch) continue;
            sh_mutex_lock(&ch->mu);
            if (ch->count > 0) {
                int64_t val = ch->buf[ch->head];
                ch->head = (ch->head + 1) % ch->cap;
                ch->count--;
                sh_cond_signal(&ch->not_full);
                sh_mutex_unlock(&ch->mu);
                g_mako_select_val = val;
                return i + 1;
            }
            sh_mutex_unlock(&ch->mu);
        }
        if (timeout_ms >= 0 && (sh_monotonic_ms() - start_ms) >= timeout_ms) {
            return 0;
        }
        sh_sleep_ns(200000);
    }
}

int64_t mako_sh_chan_select2(MakoShChan *a, MakoShChan *b, int64_t timeout_ms) {
    int64_t arr[2];
    arr[0] = (int64_t)(uintptr_t)a;
    arr[1] = (int64_t)(uintptr_t)b;
    MakoShSlice s;
    s.data = arr;
    s.len = 2;
    s.cap = 2;
    return mako_sh_chan_select_n(&s, timeout_ms);
}

int64_t mako_sh_chan_select3(MakoShChan *a, MakoShChan *b, MakoShChan *c, int64_t timeout_ms) {
    int64_t arr[3];
    arr[0] = (int64_t)(uintptr_t)a;
    arr[1] = (int64_t)(uintptr_t)b;
    arr[2] = (int64_t)(uintptr_t)c;
    MakoShSlice s;
    s.data = arr;
    s.len = 3;
    s.cap = 3;
    return mako_sh_chan_select_n(&s, timeout_ms);
}

int64_t mako_sh_chan_select4(MakoShChan *a, MakoShChan *b, MakoShChan *c, MakoShChan *d, int64_t timeout_ms) {
    int64_t arr[4];
    arr[0] = (int64_t)(uintptr_t)a;
    arr[1] = (int64_t)(uintptr_t)b;
    arr[2] = (int64_t)(uintptr_t)c;
    arr[3] = (int64_t)(uintptr_t)d;
    MakoShSlice s;
    s.data = arr;
    s.len = 4;
    s.cap = 4;
    int64_t r = mako_sh_chan_select_n(&s, timeout_ms);
    return r > 0 ? (r - 1) : -1;
}

/* Poll channels in `chs`; returns ready index (0..n-1) or -1 if has_default and none ready */
int64_t mako_sh_select_wait(const MakoShSlice *chs, int64_t has_default) {
    int64_t n = chs ? chs->len : 0;
    if (n == 0) return -1;
    for (;;) {
        for (int64_t i = 0; i < n; i++) {
            MakoShChan *ch = (MakoShChan *)(uintptr_t)chs->data[i];
            sh_mutex_lock(&ch->mu);
            int ready = (ch->count > 0 || ch->closed);
            sh_mutex_unlock(&ch->mu);
            if (ready) return i;
        }
        if (has_default) return -1;
        sh_sleep_ns(200000);
    }
}

static void *sh_actor_loop(void *raw) {
    MakoShActor *a = (MakoShActor *)raw;
    MakoShActorFn fn = (MakoShActorFn)a->handler->fn_ptr;
    for (;;) {
        sh_mutex_lock(&a->mailbox->mu);
        while (a->mailbox->count == 0 && !a->mailbox->closed) {
            sh_cond_wait(&a->mailbox->not_empty, &a->mailbox->mu);
        }
        if (a->mailbox->count == 0 && a->mailbox->closed) {
            sh_mutex_unlock(&a->mailbox->mu);
            break;
        }
        int64_t msg = a->mailbox->buf[a->mailbox->head];
        a->mailbox->head = (a->mailbox->head + 1) % a->mailbox->cap;
        a->mailbox->count--;
        sh_cond_signal(&a->mailbox->not_full);
        sh_mutex_unlock(&a->mailbox->mu);
        a->state = fn(a->handler, a->state, msg);
    }
    return NULL;
}

MakoShActor *mako_sh_actor_spawn(MakoShClosure *handler, int64_t init_state, int64_t cap) {
    MakoShActor *a = (MakoShActor *)xcalloc(1, sizeof(MakoShActor));
    a->mailbox = mako_sh_chan_new(cap > 0 ? cap : 64);
    a->handler = handler;
    a->state = init_state;
    a->started = 1;
    if (sh_thread_create(&a->thread, sh_actor_loop, a) != 0) {
        fprintf(stderr, "mako selfhost runtime: actor thread create failed\n");
        abort();
    }
    return a;
}

void mako_sh_actor_send(MakoShActor *a, int64_t msg) {
    if (!a) return;
    mako_sh_chan_send(a->mailbox, msg);
}

int64_t mako_sh_actor_stop(MakoShActor *a) {
    if (!a) return 0;
    mako_sh_chan_close(a->mailbox);
    if (a->started) {
        sh_thread_join(a->thread);
        a->started = 0;
    }
    return a->state;
}

/* ---- OS / Filesystem / Process / Platform ------------------------------- */

int64_t mako_sh_argc(void) {
    return (int64_t)g_mako_argc;
}

MakoShStr *mako_sh_arg_get(int64_t i) {
    if (i < 0 || i >= g_mako_argc || !g_mako_argv) return sh_str_copy("", 0);
    return sh_str_from_cstr(g_mako_argv[i]);
}

void mako_sh_exit(int64_t code) {
    fflush(stdout);
    fflush(stderr);
    exit((int)code);
}

MakoShStr *mako_sh_read_file(const MakoShStr *path) {
    char *cpath = sh_to_cstr(path);
    FILE *fp = fopen(cpath, "rb");
    free(cpath);
    if (!fp) return sh_str_copy("", 0);
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return sh_str_copy("", 0);
    }
    long sz = ftell(fp);
    if (sz < 0) {
        fclose(fp);
        return sh_str_copy("", 0);
    }
    rewind(fp);
    char *buf = (char *)xmalloc((size_t)sz + 1);
    size_t got = sz > 0 ? fread(buf, 1, (size_t)sz, fp) : 0;
    fclose(fp);
    buf[got] = '\0';
    MakoShStr *out = (MakoShStr *)xmalloc(sizeof(MakoShStr));
    out->data = buf;
    out->len = (int64_t)got;
    out->owned = 1;
    return out;
}

int64_t mako_sh_write_file(const MakoShStr *path, const MakoShStr *content) {
    char *cpath = sh_to_cstr(path);
    FILE *fp = fopen(cpath, "wb");
    free(cpath);
    if (!fp) return -1;
    int64_t n = (content && content->data && content->len > 0) ? content->len : 0;
    size_t wrote = n > 0 ? fwrite(content->data, 1, (size_t)n, fp) : 0;
    int rc = fclose(fp);
    return (wrote == (size_t)n && rc == 0) ? 0 : -1;
}

MakoShStr *mako_sh_temp_file(const MakoShStr *prefix) {
#ifdef _WIN32
    char dir_buf[MAX_PATH];
    char file_buf[MAX_PATH];
    GetTempPathA(MAX_PATH, dir_buf);
    char *cprefix = sh_to_cstr(prefix);
    GetTempFileNameA(dir_buf, cprefix[0] ? cprefix : "mko", 0, file_buf);
    free(cprefix);
    return sh_str_from_cstr(file_buf);
#else
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !tmp[0]) tmp = "/tmp";
    char *cprefix = sh_to_cstr(prefix);
    size_t tlen = strlen(tmp);
    size_t plen = strlen(cprefix);
    int need_slash = (tlen > 0 && tmp[tlen - 1] != '/') ? 1 : 0;
    size_t tmpl_sz = tlen + (size_t)need_slash + plen + 8;
    char *tmpl = (char *)xmalloc(tmpl_sz);
    snprintf(tmpl, tmpl_sz, "%s%s%s-XXXXXX", tmp, need_slash ? "/" : "", cprefix);
    free(cprefix);
    int fd = mkstemp(tmpl);
    if (fd >= 0) close(fd);
    MakoShStr *out = sh_str_from_cstr(tmpl);
    free(tmpl);
    return out;
#endif
}

int64_t mako_sh_remove_file(const MakoShStr *path) {
    char *cpath = sh_to_cstr(path);
#ifdef _WIN32
    int rc = _unlink(cpath);
#else
    int rc = unlink(cpath);
#endif
    free(cpath);
    return rc == 0 ? 0 : -1;
}

int64_t mako_sh_exec_run(const MakoShStr *cmd) {
    char *ccmd = sh_to_cstr(cmd);
    int rc = system(ccmd);
    free(ccmd);
    if (rc < 0) return -1;
#ifdef _WIN32
    return (int64_t)rc;
#else
    if (WIFEXITED(rc)) return (int64_t)WEXITSTATUS(rc);
    return (int64_t)rc;
#endif
}

MakoShStr *mako_sh_env_get(const MakoShStr *name) {
    char *cname = sh_to_cstr(name);
    const char *val = getenv(cname);
    free(cname);
    return val ? sh_str_from_cstr(val) : sh_str_copy("", 0);
}

static int sh_cmp_str_ptr(const void *a, const void *b) {
    const MakoShStr *sa = *(const MakoShStr *const *)a;
    const MakoShStr *sb = *(const MakoShStr *const *)b;
    int64_t min_len = sa->len < sb->len ? sa->len : sb->len;
    int r = min_len > 0 ? memcmp(sa->data, sb->data, (size_t)min_len) : 0;
    if (r != 0) return r;
    if (sa->len < sb->len) return -1;
    if (sa->len > sb->len) return 1;
    return 0;
}

MakoShSlice *mako_sh_read_dir(const MakoShStr *path) {
    MakoShSlice *out = mako_sh_slice_make(0, 16);
    char *cpath = sh_to_cstr(path);
#ifdef _WIN32
    size_t plen = strlen(cpath);
    char *pat = (char *)xmalloc(plen + 4);
    sprintf(pat, "%s\\*", cpath);
    free(cpath);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    free(pat);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
        MakoShStr *name = sh_str_from_cstr(fd.cFileName);
        out = mako_sh_slice_append(out, (int64_t)(uintptr_t)name);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *dir = opendir(cpath);
    free(cpath);
    if (!dir) return out;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        MakoShStr *name = sh_str_from_cstr(ent->d_name);
        out = mako_sh_slice_append(out, (int64_t)(uintptr_t)name);
    }
    closedir(dir);
#endif
    if (out->len > 1) {
        qsort(out->data, (size_t)out->len, sizeof(int64_t), sh_cmp_str_ptr);
    }
    return out;
}

int64_t mako_sh_is_dir(const MakoShStr *path) {
    char *cpath = sh_to_cstr(path);
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(cpath);
    free(cpath);
    return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) ? 1 : 0;
#else
    struct stat st;
    int rc = stat(cpath, &st);
    free(cpath);
    return (rc == 0 && S_ISDIR(st.st_mode)) ? 1 : 0;
#endif
}

int64_t mako_sh_file_exists(const MakoShStr *path) {
    char *cpath = sh_to_cstr(path);
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(cpath);
    free(cpath);
    return (attr != INVALID_FILE_ATTRIBUTES) ? 1 : 0;
#else
    struct stat st;
    int rc = stat(cpath, &st);
    free(cpath);
    return rc == 0 ? 1 : 0;
#endif
}

/* ---- Assertions, Timing, Stdlib String Primitives, Arena & Drops -------- */

int64_t mako_sh_black_box(int64_t x) {
    volatile int64_t v = x;
    return v;
}

void mako_sh_assert(int64_t cond) {
    if (!cond) {
        fprintf(stderr, "assertion failed\n");
        fflush(stderr);
        exit(1);
    }
}

void mako_sh_assert_eq(int64_t a, int64_t b) {
    if (a != b) {
        fprintf(stderr, "assert_eq failed: %lld != %lld\n", (long long)a, (long long)b);
        fflush(stderr);
        exit(1);
    }
}

void mako_sh_assert_ne(int64_t a, int64_t b) {
    if (a == b) {
        fprintf(stderr, "assert_ne failed: both equal %lld\n", (long long)a);
        fflush(stderr);
        exit(1);
    }
}

void mako_sh_assert_eq_str(const MakoShStr *a, const MakoShStr *b) {
    if (!mako_sh_str_eq(a, b)) {
        char *ca = sh_to_cstr(a);
        char *cb = sh_to_cstr(b);
        fprintf(stderr, "assert_eq_str failed: \"%s\" != \"%s\"\n", ca, cb);
        free(ca);
        free(cb);
        fflush(stderr);
        exit(1);
    }
}

int64_t mako_sh_str_index(const MakoShStr *hay, const MakoShStr *needle) {
    int64_t hl = hay ? hay->len : 0;
    int64_t nl = needle ? needle->len : 0;
    if (nl == 0) return 0;
    if (nl > hl || !hay || !needle) return -1;
    for (int64_t i = 0; i <= hl - nl; i++) {
        if (memcmp(hay->data + i, needle->data, (size_t)nl) == 0) return i;
    }
    return -1;
}

int64_t mako_sh_str_last_index(const MakoShStr *hay, const MakoShStr *needle) {
    int64_t hl = hay ? hay->len : 0;
    int64_t nl = needle ? needle->len : 0;
    if (nl == 0) return hl;
    if (nl > hl || !hay || !needle) return -1;
    for (int64_t i = hl - nl; i >= 0; i--) {
        if (memcmp(hay->data + i, needle->data, (size_t)nl) == 0) return i;
    }
    return -1;
}

int64_t mako_sh_str_contains(const MakoShStr *hay, const MakoShStr *needle) {
    return mako_sh_str_index(hay, needle) >= 0 ? 1 : 0;
}

int64_t mako_sh_str_has_prefix(const MakoShStr *s, const MakoShStr *pref) {
    int64_t sl = s ? s->len : 0;
    int64_t pl = pref ? pref->len : 0;
    if (pl == 0) return 1;
    if (pl > sl || !s || !pref) return 0;
    return memcmp(s->data, pref->data, (size_t)pl) == 0 ? 1 : 0;
}

int64_t mako_sh_str_has_suffix(const MakoShStr *s, const MakoShStr *suf) {
    int64_t sl = s ? s->len : 0;
    int64_t fl = suf ? suf->len : 0;
    if (fl == 0) return 1;
    if (fl > sl || !s || !suf) return 0;
    return memcmp(s->data + (sl - fl), suf->data, (size_t)fl) == 0 ? 1 : 0;
}

int64_t mako_sh_str_count(const MakoShStr *s, const MakoShStr *sub) {
    int64_t sl = s ? s->len : 0;
    int64_t nl = sub ? sub->len : 0;
    if (nl == 0) return sl + 1;
    if (nl > sl || !s || !sub) return 0;
    int64_t cnt = 0;
    for (int64_t i = 0; i <= sl - nl; ) {
        if (memcmp(s->data + i, sub->data, (size_t)nl) == 0) {
            cnt++;
            i += nl;
        } else {
            i++;
        }
    }
    return cnt;
}

MakoShStr *mako_sh_str_to_lower(const MakoShStr *s) {
    int64_t n = s ? s->len : 0;
    char *buf = (char *)xmalloc((size_t)n + 1);
    for (int64_t i = 0; i < n; i++) buf[i] = (char)tolower((unsigned char)s->data[i]);
    buf[n] = '\0';
    MakoShStr *out = (MakoShStr *)xmalloc(sizeof(MakoShStr));
    out->data = buf;
    out->len = n;
    out->owned = 1;
    return out;
}

MakoShStr *mako_sh_str_to_upper(const MakoShStr *s) {
    int64_t n = s ? s->len : 0;
    char *buf = (char *)xmalloc((size_t)n + 1);
    for (int64_t i = 0; i < n; i++) buf[i] = (char)toupper((unsigned char)s->data[i]);
    buf[n] = '\0';
    MakoShStr *out = (MakoShStr *)xmalloc(sizeof(MakoShStr));
    out->data = buf;
    out->len = n;
    out->owned = 1;
    return out;
}

MakoShStr *mako_sh_str_repeat(const MakoShStr *s, int64_t count) {
    int64_t n = (s && s->len > 0) ? s->len : 0;
    if (count <= 0 || n == 0) return sh_str_copy("", 0);
    int64_t total = n * count;
    char *buf = (char *)xmalloc((size_t)total + 1);
    for (int64_t i = 0; i < count; i++) memcpy(buf + i * n, s->data, (size_t)n);
    buf[total] = '\0';
    MakoShStr *out = (MakoShStr *)xmalloc(sizeof(MakoShStr));
    out->data = buf;
    out->len = total;
    out->owned = 1;
    return out;
}

MakoShStr *mako_sh_str_replace(const MakoShStr *s, const MakoShStr *oldv, const MakoShStr *newv) {
    if (!s || s->len == 0) return sh_str_copy("", 0);
    if (!oldv || oldv->len == 0) return sh_str_copy(s->data, s->len);
    MakoShBuilder *sb = mako_sh_sb_new();
    int64_t i = 0;
    while (i <= s->len - oldv->len) {
        if (memcmp(s->data + i, oldv->data, (size_t)oldv->len) == 0) {
            mako_sh_sb_write(sb, newv);
            i += oldv->len;
        } else {
            mako_sh_sb_write_byte(sb, (int64_t)(unsigned char)s->data[i]);
            i++;
        }
    }
    while (i < s->len) {
        mako_sh_sb_write_byte(sb, (int64_t)(unsigned char)s->data[i]);
        i++;
    }
    return mako_sh_sb_string(sb);
}

int64_t mako_sh_parse_int(const MakoShStr *s) {
    if (!s || !s->data || s->len == 0) return 0;
    char *c = sh_to_cstr(s);
    int64_t v = (int64_t)strtoll(c, NULL, 10);
    free(c);
    return v;
}

int64_t mako_sh_str_compare(const MakoShStr *a, const MakoShStr *b) {
    int64_t al = a ? a->len : 0;
    int64_t bl = b ? b->len : 0;
    int64_t m = al < bl ? al : bl;
    if (m > 0) {
        int r = memcmp(a->data, b->data, (size_t)m);
        if (r != 0) return r < 0 ? -1 : 1;
    }
    if (al < bl) return -1;
    if (al > bl) return 1;
    return 0;
}

static int sh_in_cutset(unsigned char c, const MakoShStr *cut) {
    if (!cut || cut->len == 0) return 0;
    for (int64_t i = 0; i < cut->len; i++) {
        if ((unsigned char)cut->data[i] == c) return 1;
    }
    return 0;
}

MakoShStr *mako_sh_str_trim_left(const MakoShStr *s, const MakoShStr *cut) {
    if (!s || s->len == 0) return sh_str_copy("", 0);
    int64_t i = 0;
    while (i < s->len && sh_in_cutset((unsigned char)s->data[i], cut)) i++;
    return sh_str_copy(s->data + i, s->len - i);
}

MakoShStr *mako_sh_str_trim_right(const MakoShStr *s, const MakoShStr *cut) {
    if (!s || s->len == 0) return sh_str_copy("", 0);
    int64_t e = s->len;
    while (e > 0 && sh_in_cutset((unsigned char)s->data[e - 1], cut)) e--;
    return sh_str_copy(s->data, e);
}

MakoShStr *mako_sh_str_trim(const MakoShStr *s, const MakoShStr *cut) {
    if (!s || s->len == 0) return sh_str_copy("", 0);
    int64_t i = 0, e = s->len;
    while (i < e && sh_in_cutset((unsigned char)s->data[i], cut)) i++;
    while (e > i && sh_in_cutset((unsigned char)s->data[e - 1], cut)) e--;
    return sh_str_copy(s->data + i, e - i);
}

MakoShStr *mako_sh_str_trim_space(const MakoShStr *s) {
    if (!s || s->len == 0) return sh_str_copy("", 0);
    int64_t i = 0, e = s->len;
    while (i < e && isspace((unsigned char)s->data[i])) i++;
    while (e > i && isspace((unsigned char)s->data[e - 1])) e--;
    return sh_str_copy(s->data + i, e - i);
}

MakoShSlice *mako_sh_str_split(const MakoShStr *s, const MakoShStr *sep) {
    MakoShSlice *out = mako_sh_slice_make(0, 8);
    if (!s) return out;
    if (!sep || sep->len == 0) {
        for (int64_t i = 0; i < s->len; i++) {
            out = mako_sh_slice_append(out, (int64_t)(uintptr_t)sh_str_copy(s->data + i, 1));
        }
        return out;
    }
    int64_t start = 0;
    for (int64_t i = 0; i <= s->len - sep->len; ) {
        if (memcmp(s->data + i, sep->data, (size_t)sep->len) == 0) {
            out = mako_sh_slice_append(out, (int64_t)(uintptr_t)sh_str_copy(s->data + start, i - start));
            i += sep->len;
            start = i;
        } else {
            i++;
        }
    }
    out = mako_sh_slice_append(out, (int64_t)(uintptr_t)sh_str_copy(s->data + start, s->len - start));
    return out;
}

MakoShStr *mako_sh_str_join(const MakoShSlice *parts, const MakoShStr *sep) {
    if (!parts || parts->len == 0) return sh_str_copy("", 0);
    MakoShBuilder *sb = mako_sh_sb_new();
    for (int64_t i = 0; i < parts->len; i++) {
        if (i > 0 && sep && sep->len > 0) mako_sh_sb_write(sb, sep);
        mako_sh_sb_write(sb, (const MakoShStr *)(uintptr_t)parts->data[i]);
    }
    return mako_sh_sb_string(sb);
}

MakoShSlice *mako_sh_str_fields(const MakoShStr *s) {
    MakoShSlice *out = mako_sh_slice_make(0, 8);
    if (!s || s->len == 0) return out;
    int64_t i = 0;
    while (i < s->len) {
        while (i < s->len && isspace((unsigned char)s->data[i])) i++;
        int64_t st = i;
        while (i < s->len && !isspace((unsigned char)s->data[i])) i++;
        if (i > st) {
            out = mako_sh_slice_append(out, (int64_t)(uintptr_t)sh_str_copy(s->data + st, i - st));
        }
    }
    return out;
}

int64_t *mako_sh_str_cut(const MakoShStr *s, const MakoShStr *sep) {
    int64_t *tup = mako_sh_struct_alloc(3);
    int64_t idx = mako_sh_str_index(s, sep);
    if (idx < 0) {
        tup[0] = (int64_t)(uintptr_t)(s ? sh_str_copy(s->data, s->len) : sh_str_copy("", 0));
        tup[1] = (int64_t)(uintptr_t)sh_str_copy("", 0);
        tup[2] = 0;
    } else {
        int64_t seplen = sep ? sep->len : 0;
        tup[0] = (int64_t)(uintptr_t)sh_str_copy(s->data, idx);
        tup[1] = (int64_t)(uintptr_t)sh_str_copy(s->data + idx + seplen, s->len - idx - seplen);
        tup[2] = 1;
    }
    return tup;
}

int64_t mako_sh_utf8_decode_rune(const MakoShStr *s, int64_t off) {
    if (!s || off < 0 || off >= s->len) return 0;
    unsigned char b0 = (unsigned char)s->data[off];
    if (b0 < 0x80) return (int64_t)b0;
    if ((b0 & 0xE0) == 0xC0 && off + 1 < s->len) {
        return ((int64_t)(b0 & 0x1F) << 6) | (int64_t)((unsigned char)s->data[off + 1] & 0x3F);
    }
    if ((b0 & 0xF0) == 0xE0 && off + 2 < s->len) {
        return ((int64_t)(b0 & 0x0F) << 12) |
               ((int64_t)((unsigned char)s->data[off + 1] & 0x3F) << 6) |
               (int64_t)((unsigned char)s->data[off + 2] & 0x3F);
    }
    if ((b0 & 0xF8) == 0xF0 && off + 3 < s->len) {
        return ((int64_t)(b0 & 0x07) << 18) |
               ((int64_t)((unsigned char)s->data[off + 1] & 0x3F) << 12) |
               ((int64_t)((unsigned char)s->data[off + 2] & 0x3F) << 6) |
               (int64_t)((unsigned char)s->data[off + 3] & 0x3F);
    }
    return (int64_t)b0;
}

int64_t mako_sh_utf8_decode_size(const MakoShStr *s, int64_t off) {
    if (!s || off < 0 || off >= s->len) return 0;
    unsigned char b0 = (unsigned char)s->data[off];
    if (b0 < 0x80) return 1;
    if ((b0 & 0xE0) == 0xC0) return 2;
    if ((b0 & 0xF0) == 0xE0) return 3;
    if ((b0 & 0xF8) == 0xF0) return 4;
    return 1;
}

MakoShStr *mako_sh_utf8_encode_rune(int64_t r) {
    char buf[4];
    int64_t len = 0;
    if (r < 0 || r > 0x10FFFF) r = 0xFFFD;
    if (r < 0x80) {
        buf[0] = (char)r; len = 1;
    } else if (r < 0x800) {
        buf[0] = (char)(0xC0 | (r >> 6));
        buf[1] = (char)(0x80 | (r & 0x3F));
        len = 2;
    } else if (r < 0x10000) {
        buf[0] = (char)(0xE0 | (r >> 12));
        buf[1] = (char)(0x80 | ((r >> 6) & 0x3F));
        buf[2] = (char)(0x80 | (r & 0x3F));
        len = 3;
    } else {
        buf[0] = (char)(0xF0 | (r >> 18));
        buf[1] = (char)(0x80 | ((r >> 12) & 0x3F));
        buf[2] = (char)(0x80 | ((r >> 6) & 0x3F));
        buf[3] = (char)(0x80 | (r & 0x3F));
        len = 4;
    }
    return sh_str_copy(buf, len);
}

int64_t mako_sh_unicode_to_upper(int64_t r) {
    if (r >= 'a' && r <= 'z') return r - 32;
    return r;
}

/* ---- Atomic shared int cell (`share_int` / `share_get` / `share_set` / `share_add`) ---- */

typedef struct {
    int64_t val;
    int64_t refcount;
    sh_mutex_t mu;
} MakoShShareInt;

MakoShShareInt *mako_sh_share_int(int64_t v) {
    MakoShShareInt *s = (MakoShShareInt *)xcalloc(1, sizeof(MakoShShareInt));
    s->val = v;
    s->refcount = 1;
    sh_mutex_init(&s->mu);
    return s;
}

MakoShShareInt *mako_sh_share_clone(MakoShShareInt *s) {
    if (!s) return NULL;
    sh_mutex_lock(&s->mu);
    s->refcount++;
    sh_mutex_unlock(&s->mu);
    return s;
}

void mako_sh_share_drop(MakoShShareInt *s) {
    if (!s) return;
    sh_mutex_lock(&s->mu);
    int64_t rc = --s->refcount;
    sh_mutex_unlock(&s->mu);
    if (rc <= 0) {
        sh_mutex_destroy(&s->mu);
        free(s);
    }
}

int64_t mako_sh_share_get(MakoShShareInt *s) {
    if (!s) return 0;
    sh_mutex_lock(&s->mu);
    int64_t v = s->val;
    sh_mutex_unlock(&s->mu);
    return v;
}

int64_t mako_sh_share_set(MakoShShareInt *s, int64_t v) {
    if (!s) return 0;
    sh_mutex_lock(&s->mu);
    s->val = v;
    sh_mutex_unlock(&s->mu);
    return v;
}

int64_t mako_sh_share_add(MakoShShareInt *s, int64_t delta) {
    if (!s) return 0;
    sh_mutex_lock(&s->mu);
    s->val += delta;
    int64_t v = s->val;
    sh_mutex_unlock(&s->mu);
    return v;
}

/* ---- Additional stdlib primitives (bytes, sort_ints, rune_count, args, env_set, base64, arena_ints) ---- */

MakoShSlice *mako_sh_bytes_from_str(const MakoShStr *s) {
    int64_t n = (s && s->len > 0) ? s->len : 0;
    MakoShSlice *out = mako_sh_slice_make(n, n);
    for (int64_t i = 0; i < n; i++) out->data[i] = (int64_t)(unsigned char)s->data[i];
    return out;
}

static int sh_cmp_i64(const void *a, const void *b) {
    int64_t va = *(const int64_t *)a;
    int64_t vb = *(const int64_t *)b;
    return (va > vb) - (va < vb);
}

MakoShSlice *mako_sh_sort_ints(MakoShSlice *s) {
    if (s && s->len > 1) qsort(s->data, (size_t)s->len, sizeof(int64_t), sh_cmp_i64);
    return s;
}

int64_t mako_sh_rune_count(const MakoShStr *s) {
    if (!s || s->len <= 0) return 0;
    int64_t cnt = 0;
    int64_t i = 0;
    while (i < s->len) {
        int64_t sz = mako_sh_utf8_decode_size(s, i);
        i += (sz > 0 ? sz : 1);
        cnt++;
    }
    return cnt;
}

MakoShSlice *mako_sh_args(void) {
    MakoShSlice *out = mako_sh_slice_make(0, g_mako_argc > 0 ? g_mako_argc : 1);
    for (int i = 0; i < g_mako_argc; i++) {
        out = mako_sh_slice_append(out, (int64_t)(uintptr_t)sh_str_from_cstr(g_mako_argv[i]));
    }
    return out;
}

int64_t mako_sh_env_set(const MakoShStr *k, const MakoShStr *v) {
    char *ck = sh_to_cstr(k);
    char *cv = sh_to_cstr(v);
#ifdef _WIN32
    int rc = _putenv_s(ck, cv);
#else
    int rc = setenv(ck, cv, 1);
#endif
    free(ck);
    free(cv);
    return rc == 0 ? 0 : -1;
}

MakoShStr *mako_sh_base64_encode(const MakoShStr *s) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int64_t n = (s && s->len > 0) ? s->len : 0;
    int64_t out_len = ((n + 2) / 3) * 4;
    char *buf = (char *)xmalloc((size_t)out_len + 1);
    int64_t o = 0;
    for (int64_t i = 0; i < n; i += 3) {
        uint32_t b0 = (unsigned char)s->data[i];
        uint32_t b1 = (i + 1 < n) ? (unsigned char)s->data[i + 1] : 0;
        uint32_t b2 = (i + 2 < n) ? (unsigned char)s->data[i + 2] : 0;
        uint32_t v = (b0 << 16) | (b1 << 8) | b2;
        buf[o++] = tbl[(v >> 18) & 63];
        buf[o++] = tbl[(v >> 12) & 63];
        buf[o++] = (i + 1 < n) ? tbl[(v >> 6) & 63] : '=';
        buf[o++] = (i + 2 < n) ? tbl[v & 63] : '=';
    }
    buf[o] = '\0';
    MakoShStr *out = (MakoShStr *)xmalloc(sizeof(MakoShStr));
    out->data = buf;
    out->len = o;
    out->owned = 1;
    return out;
}

static int sh_b64_val(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

MakoShStr *mako_sh_base64_decode(const MakoShStr *s) {
    int64_t n = (s && s->len > 0) ? s->len : 0;
    char *buf = (char *)xmalloc((size_t)(n + 4));
    int64_t o = 0;
    uint32_t acc = 0;
    int bits = 0;
    for (int64_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s->data[i];
        if (c == '=') break;
        int v = sh_b64_val(c);
        if (v < 0) continue;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            buf[o++] = (char)((acc >> bits) & 0xFF);
        }
    }
    buf[o] = '\0';
    MakoShStr *out = (MakoShStr *)xmalloc(sizeof(MakoShStr));
    out->data = buf;
    out->len = o;
    out->owned = 1;
    return out;
}

/* Deterministic slab arena */
MakoShArena *mako_sh_arena_new(void) {
    MakoShArena *a = (MakoShArena *)xcalloc(1, sizeof(MakoShArena));
    return a;
}

static void *sh_arena_alloc_bytes(MakoShArena *a, size_t sz) {
    sz = (sz + 7u) & ~7u;
    if (!a->head || a->head->used + sz > a->head->cap) {
        size_t cap = sz > 65536u ? sz : 65536u;
        MakoShArenaSlab *slab = (MakoShArenaSlab *)xmalloc(sizeof(MakoShArenaSlab) + cap);
        slab->next = a->head;
        slab->used = 0;
        slab->cap = cap;
        a->head = slab;
    }
    void *p = a->head->data + a->head->used;
    a->head->used += sz;
    return p;
}

MakoShStr *mako_sh_arena_text(MakoShArena *a, const MakoShStr *s) {
    int64_t n = (s && s->data && s->len > 0) ? s->len : 0;
    if (!a) return sh_str_copy(s ? s->data : "", n);
    char *buf = (char *)sh_arena_alloc_bytes(a, (size_t)n + 1);
    if (n > 0) memcpy(buf, s->data, (size_t)n);
    buf[n] = '\0';
    MakoShStr *out = (MakoShStr *)sh_arena_alloc_bytes(a, sizeof(MakoShStr));
    out->data = buf;
    out->len = n;
    out->owned = -1;
    return out;
}

MakoShSlice *mako_sh_arena_ints(MakoShArena *a, int64_t n) {
    if (n < 0) n = 0;
    if (!a) return mako_sh_slice_make(n, n);
    MakoShSlice *sl = (MakoShSlice *)sh_arena_alloc_bytes(a, sizeof(MakoShSlice));
    sl->data = (int64_t *)sh_arena_alloc_bytes(a, (size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    memset(sl->data, 0, (size_t)n * sizeof(int64_t));
    sl->len = n;
    sl->cap = n;
    return sl;
}

int64_t mako_sh_arena_stamp(MakoShArena *a, int64_t v) {
    if (!a) return v;
    int64_t *p = (int64_t *)sh_arena_alloc_bytes(a, sizeof(int64_t));
    *p = v;
    return *p;
}

void mako_sh_arena_destroy(MakoShArena *a) {
    if (!a) return;
    MakoShArenaSlab *s = a->head;
    while (s) {
        MakoShArenaSlab *nxt = s->next;
        free(s);
        s = nxt;
    }
    free(a);
}

void mako_sh_drop_slice(MakoShSlice *s) {
    if (!s) return;
    free(s->data);
    free(s);
}

void mako_sh_drop_map(MakoShMap *m) {
    if (!m) return;
    free(m->entries);
    free(m->order);
    free(m);
}

void mako_sh_drop_sb(MakoShBuilder *b) {
    if (!b) return;
    free(b->data);
    free(b);
}

void mako_sh_drop_str(MakoShStr *s) {
    if (!s || s->owned < 0) return;
    if (s->owned > 0) free((void *)s->data);
    free(s);
}

/* ---- Extended stdlib primitives (bytes/copy/sort/fmt/fs/path/log/metrics/crypto/json/regex/pb/uuid) ---- */

MakoShStr *mako_sh_str_from_bytes(const MakoShSlice *s) {
    int64_t n = (s && s->len > 0) ? s->len : 0;
    char *buf = (char *)xmalloc((size_t)n + 1);
    for (int64_t i = 0; i < n; i++) buf[i] = (char)(s->data[i] & 0xFF);
    buf[n] = '\0';
    MakoShStr *out = (MakoShStr *)xmalloc(sizeof(MakoShStr));
    out->data = buf;
    out->len = n;
    out->owned = 1;
    return out;
}

int64_t mako_sh_slice_copy(MakoShSlice *dst, const MakoShSlice *src) {
    if (!dst || !src) return 0;
    int64_t n = dst->len < src->len ? dst->len : src->len;
    for (int64_t i = 0; i < n; i++) dst->data[i] = src->data[i];
    return n;
}

static int sh_cmp_str(const void *a, const void *b) {
    const MakoShStr *sa = (const MakoShStr *)(uintptr_t)(*(const int64_t *)a);
    const MakoShStr *sb = (const MakoShStr *)(uintptr_t)(*(const int64_t *)b);
    return (int)mako_sh_str_compare(sa, sb);
}

MakoShSlice *mako_sh_sort_strings(MakoShSlice *s) {
    if (s && s->len > 1) qsort(s->data, (size_t)s->len, sizeof(int64_t), sh_cmp_str);
    return s;
}

int64_t mako_sh_int_to_float(int64_t v) {
    double d = (double)v;
    int64_t bits = 0;
    memcpy(&bits, &d, sizeof(bits));
    return bits;
}

int64_t mako_sh_float_to_int(int64_t fbits) {
    double d = 0.0;
    memcpy(&d, &fbits, sizeof(d));
    return (int64_t)d;
}

void mako_sh_print_raw(const MakoShStr *s) {
    if (s && s->data && s->len > 0) fwrite(s->data, 1, (size_t)s->len, stdout);
}

void mako_sh_eprint_line(const MakoShStr *s) {
    if (s && s->data && s->len > 0) fwrite(s->data, 1, (size_t)s->len, stderr);
    fputc('\n', stderr);
}

MakoShStr *mako_sh_dbg_str(MakoShStr *s) {
    fprintf(stderr, "[dbg] %.*s\n", (int)(s ? s->len : 0), (s && s->data) ? s->data : "");
    return s;
}

int64_t mako_sh_dbg_int(int64_t v) {
    fprintf(stderr, "[dbg] %lld\n", (long long)v);
    return v;
}

MakoShStr *mako_sh_fmt_sprintf1(const MakoShStr *fmt, const MakoShStr *a) {
    MakoShBuilder *sb = mako_sh_sb_new();
    int64_t n = (fmt && fmt->data) ? fmt->len : 0;
    int used = 0;
    for (int64_t i = 0; i < n; i++) {
        if (!used && i + 1 < n && fmt->data[i] == '%' && fmt->data[i + 1] == 's') {
            mako_sh_sb_write(sb, a);
            used = 1;
            i++;
        } else {
            mako_sh_sb_write_byte(sb, (unsigned char)fmt->data[i]);
        }
    }
    MakoShStr *res = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    return res;
}

MakoShStr *mako_sh_fmt_sprintf2(const MakoShStr *fmt, const MakoShStr *a, const MakoShStr *b) {
    MakoShBuilder *sb = mako_sh_sb_new();
    int64_t n = (fmt && fmt->data) ? fmt->len : 0;
    int used = 0;
    for (int64_t i = 0; i < n; i++) {
        if (used < 2 && i + 1 < n && fmt->data[i] == '%' && fmt->data[i + 1] == 's') {
            mako_sh_sb_write(sb, used == 0 ? a : b);
            used++;
            i++;
        } else {
            mako_sh_sb_write_byte(sb, (unsigned char)fmt->data[i]);
        }
    }
    MakoShStr *res = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    return res;
}

int64_t mako_sh_mkdir(const MakoShStr *path) {
    char *cp = sh_to_cstr(path);
#ifdef _WIN32
    int rc = CreateDirectoryA(cp, NULL) ? 0 : -1;
#else
    int rc = mkdir(cp, 0755);
#endif
    free(cp);
    return rc == 0 ? 0 : -1;
}

MakoShStr *mako_sh_path_join(const MakoShStr *a, const MakoShStr *b) {
    if (!a || a->len == 0) return sh_str_copy(b ? b->data : "", b ? b->len : 0);
    if (!b || b->len == 0) return sh_str_copy(a->data, a->len);
    MakoShBuilder *sb = mako_sh_sb_new();
    mako_sh_sb_write(sb, a);
    if (a->data[a->len - 1] != '/' && b->data[0] != '/') mako_sh_sb_write_byte(sb, '/');
    mako_sh_sb_write(sb, b);
    MakoShStr *res = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    return res;
}

int64_t mako_sh_now_ms(void) {
    return mako_sh_now_ns() / 1000000LL;
}

void mako_sh_log_level(const char *lvl, const MakoShStr *msg) {
    fprintf(stderr, "%s %.*s\n", lvl, (int)(msg ? msg->len : 0), (msg && msg->data) ? msg->data : "");
}
void mako_sh_log_info(const MakoShStr *m) { mako_sh_log_level("INFO", m); }
void mako_sh_log_warn(const MakoShStr *m) { mako_sh_log_level("WARN", m); }
void mako_sh_log_error(const MakoShStr *m) { mako_sh_log_level("ERROR", m); }

#define SH_MAX_METRICS 64
static int64_t g_sh_counters[SH_MAX_METRICS];
static int64_t g_sh_gauges[SH_MAX_METRICS];
static int64_t g_sh_hist_cnt[SH_MAX_METRICS];
static int64_t g_sh_hist_sum[SH_MAX_METRICS];
static int64_t g_sh_metric_hi = -1;

static void sh_touch_metric(int64_t id) {
    if (id >= 0 && id < SH_MAX_METRICS && id > g_sh_metric_hi) g_sh_metric_hi = id;
}
void mako_sh_metric_inc(int64_t id) { if (id >= 0 && id < SH_MAX_METRICS) { g_sh_counters[id]++; sh_touch_metric(id); } }
void mako_sh_metric_add(int64_t id, int64_t d) { if (id >= 0 && id < SH_MAX_METRICS) { g_sh_counters[id] += d; sh_touch_metric(id); } }
int64_t mako_sh_metric_get(int64_t id) { return (id >= 0 && id < SH_MAX_METRICS) ? g_sh_counters[id] : 0; }
void mako_sh_gauge_set(int64_t id, int64_t v) { if (id >= 0 && id < SH_MAX_METRICS) { g_sh_gauges[id] = v; sh_touch_metric(id); } }
void mako_sh_gauge_add(int64_t id, int64_t d) { if (id >= 0 && id < SH_MAX_METRICS) { g_sh_gauges[id] += d; sh_touch_metric(id); } }
int64_t mako_sh_gauge_get(int64_t id) { return (id >= 0 && id < SH_MAX_METRICS) ? g_sh_gauges[id] : 0; }
void mako_sh_hist_observe(int64_t id, int64_t v) {
    if (id >= 0 && id < SH_MAX_METRICS) { g_sh_hist_cnt[id]++; g_sh_hist_sum[id] += v; sh_touch_metric(id); }
}
int64_t mako_sh_hist_count(int64_t id) { return (id >= 0 && id < SH_MAX_METRICS) ? g_sh_hist_cnt[id] : 0; }
int64_t mako_sh_hist_sum(int64_t id) { return (id >= 0 && id < SH_MAX_METRICS) ? g_sh_hist_sum[id] : 0; }
int64_t mako_sh_hist_avg(int64_t id) {
    if (id < 0 || id >= SH_MAX_METRICS || g_sh_hist_cnt[id] == 0) return 0;
    return g_sh_hist_sum[id] / g_sh_hist_cnt[id];
}
MakoShStr *mako_sh_metrics_export(void) {
    MakoShBuilder *sb = mako_sh_sb_new();
    char line[128];
    for (int64_t i = 0; i <= g_sh_metric_hi; i++) {
        int n = snprintf(line, sizeof(line), "mako_counter_%lld %lld\nmako_gauge_%lld %lld\nmako_hist_count_%lld %lld\nmako_hist_sum_%lld %lld\n",
            (long long)i, (long long)g_sh_counters[i], (long long)i, (long long)g_sh_gauges[i],
            (long long)i, (long long)g_sh_hist_cnt[i], (long long)i, (long long)g_sh_hist_sum[i]);
        for (int k = 0; k < n; k++) mako_sh_sb_write_byte(sb, (unsigned char)line[k]);
    }
    MakoShStr *res = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    return res;
}

/* FIPS 180-4 SHA-256 + RFC 2104 HMAC-SHA256 */
static uint32_t sh_rotr32(uint32_t x, uint32_t n) { return (x >> n) | (x << (32u - n)); }
static void sh_sha256_raw(const uint8_t *msg, size_t len, uint8_t out[32]) {
    static const uint32_t K[64] = {
        0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
        0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
        0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
        0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
        0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
        0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
        0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
        0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
    };
    uint32_t H[8] = {
        0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,
        0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u
    };
    size_t padded = ((len + 9u + 63u) / 64u) * 64u;
    uint8_t *buf = (uint8_t *)xcalloc(padded, 1);
    if (len > 0) memcpy(buf, msg, len);
    buf[len] = 0x80u;
    uint64_t bitlen = (uint64_t)len * 8u;
    for (int i = 0; i < 8; i++) buf[padded - 8 + i] = (uint8_t)((bitlen >> (56 - 8 * i)) & 0xFFu);
    for (size_t off = 0; off < padded; off += 64u) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) {
            w[i] = ((uint32_t)buf[off + i*4] << 24) | ((uint32_t)buf[off + i*4 + 1] << 16) |
                   ((uint32_t)buf[off + i*4 + 2] << 8) | (uint32_t)buf[off + i*4 + 3];
        }
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = sh_rotr32(w[i-15], 7) ^ sh_rotr32(w[i-15], 18) ^ (w[i-15] >> 3);
            uint32_t s1 = sh_rotr32(w[i-2], 17) ^ sh_rotr32(w[i-2], 19) ^ (w[i-2] >> 10);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint32_t a=H[0],b=H[1],c=H[2],d=H[3],e=H[4],f=H[5],g=H[6],h=H[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = sh_rotr32(e, 6) ^ sh_rotr32(e, 11) ^ sh_rotr32(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t t1 = h + S1 + ch + K[i] + w[i];
            uint32_t S0 = sh_rotr32(a, 2) ^ sh_rotr32(a, 13) ^ sh_rotr32(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + maj;
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        H[0]+=a; H[1]+=b; H[2]+=c; H[3]+=d; H[4]+=e; H[5]+=f; H[6]+=g; H[7]+=h;
    }
    free(buf);
    for (int i = 0; i < 8; i++) {
        out[i*4]   = (uint8_t)(H[i] >> 24);
        out[i*4+1] = (uint8_t)(H[i] >> 16);
        out[i*4+2] = (uint8_t)(H[i] >> 8);
        out[i*4+3] = (uint8_t)(H[i]);
    }
}

static MakoShStr *sh_hex_from_bytes(const uint8_t *b, size_t n) {
    static const char hx[] = "0123456789abcdef";
    char *buf = (char *)xmalloc(n * 2 + 1);
    for (size_t i = 0; i < n; i++) {
        buf[i * 2] = hx[(b[i] >> 4) & 0xF];
        buf[i * 2 + 1] = hx[b[i] & 0xF];
    }
    buf[n * 2] = '\0';
    MakoShStr *out = (MakoShStr *)xmalloc(sizeof(MakoShStr));
    out->data = buf;
    out->len = (int64_t)(n * 2);
    out->owned = 1;
    return out;
}

MakoShStr *mako_sh_sha256(const MakoShStr *s) {
    uint8_t dig[32];
    sh_sha256_raw((const uint8_t *)(s && s->data ? s->data : ""), (size_t)(s && s->len > 0 ? s->len : 0), dig);
    return sh_hex_from_bytes(dig, 32);
}

MakoShStr *mako_sh_hmac_sha256(const MakoShStr *key, const MakoShStr *msg) {
    uint8_t kblk[64];
    memset(kblk, 0, sizeof(kblk));
    size_t klen = (size_t)(key && key->len > 0 ? key->len : 0);
    if (klen > 64) {
        sh_sha256_raw((const uint8_t *)key->data, klen, kblk);
    } else if (klen > 0) {
        memcpy(kblk, key->data, klen);
    }
    size_t mlen = (size_t)(msg && msg->len > 0 ? msg->len : 0);
    uint8_t *ibuf = (uint8_t *)xmalloc(64 + mlen);
    for (int i = 0; i < 64; i++) ibuf[i] = kblk[i] ^ 0x36u;
    if (mlen > 0) memcpy(ibuf + 64, msg->data, mlen);
    uint8_t idig[32];
    sh_sha256_raw(ibuf, 64 + mlen, idig);
    free(ibuf);
    uint8_t obuf[96];
    for (int i = 0; i < 64; i++) obuf[i] = kblk[i] ^ 0x5cu;
    memcpy(obuf + 64, idig, 32);
    uint8_t odig[32];
    sh_sha256_raw(obuf, 96, odig);
    return sh_hex_from_bytes(odig, 32);
}

MakoShStr *mako_sh_bin_encode_int(int64_t v) {
    uint8_t b[8];
    uint64_t u = (uint64_t)v;
    for (int i = 0; i < 8; i++) b[i] = (uint8_t)((u >> (56 - 8 * i)) & 0xFFu);
    return sh_hex_from_bytes(b, 8);
}

/* JSON helpers */
MakoShStr *mako_sh_json_object(const MakoShStr *k, const MakoShStr *v) {
    MakoShBuilder *sb = mako_sh_sb_new();
    mako_sh_sb_write(sb, mako_sh_str_lit("{\"", 2));
    mako_sh_sb_write(sb, k);
    mako_sh_sb_write(sb, mako_sh_str_lit("\":\"", 3));
    mako_sh_sb_write(sb, v);
    mako_sh_sb_write(sb, mako_sh_str_lit("\"}", 2));
    MakoShStr *res = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    return res;
}

int64_t mako_sh_json_has(const MakoShStr *j, const MakoShStr *k, const MakoShStr *v) {
    MakoShBuilder *sb = mako_sh_sb_new();
    mako_sh_sb_write_byte(sb, '"');
    mako_sh_sb_write(sb, k);
    mako_sh_sb_write(sb, mako_sh_str_lit("\":\"", 3));
    mako_sh_sb_write(sb, v);
    mako_sh_sb_write_byte(sb, '"');
    MakoShStr *pat = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    int64_t r = mako_sh_str_contains(j, pat);
    mako_sh_drop_str(pat);
    return r;
}

MakoShStr *mako_sh_json_get_str(const MakoShStr *j, const MakoShStr *k) {
    if (!j || !k) return sh_str_copy("", 0);
    MakoShBuilder *sb = mako_sh_sb_new();
    mako_sh_sb_write_byte(sb, '"');
    mako_sh_sb_write(sb, k);
    mako_sh_sb_write(sb, mako_sh_str_lit("\":\"", 3));
    MakoShStr *pat = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    int64_t pos = mako_sh_str_index(j, pat);
    int64_t plen = pat->len;
    mako_sh_drop_str(pat);
    if (pos < 0) return sh_str_copy("", 0);
    int64_t start = pos + plen;
    int64_t end = start;
    while (end < j->len && j->data[end] != '"') end++;
    return sh_str_copy(j->data + start, end - start);
}

int64_t mako_sh_json_get_int(const MakoShStr *j, const MakoShStr *k) {
    if (!j || !k) return 0;
    MakoShBuilder *sb = mako_sh_sb_new();
    mako_sh_sb_write_byte(sb, '"');
    mako_sh_sb_write(sb, k);
    mako_sh_sb_write(sb, mako_sh_str_lit("\":", 2));
    MakoShStr *pat = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    int64_t pos = mako_sh_str_index(j, pat);
    int64_t plen = pat->len;
    mako_sh_drop_str(pat);
    if (pos < 0) return 0;
    int64_t p = pos + plen;
    while (p < j->len && (j->data[p] == ' ' || j->data[p] == '\t')) p++;
    int neg = 0;
    if (p < j->len && j->data[p] == '-') { neg = 1; p++; }
    int64_t val = 0;
    while (p < j->len && j->data[p] >= '0' && j->data[p] <= '9') {
        val = val * 10 + (j->data[p] - '0');
        p++;
    }
    return neg ? -val : val;
}

MakoShStr *mako_sh_json_array_ints3(int64_t a, int64_t b, int64_t c) {
    char buf[128];
    int n = snprintf(buf, sizeof(buf), "[%lld,%lld,%lld]", (long long)a, (long long)b, (long long)c);
    return sh_str_copy(buf, n);
}

MakoShStr *mako_sh_json_array_strings2(const MakoShStr *a, const MakoShStr *b) {
    MakoShBuilder *sb = mako_sh_sb_new();
    mako_sh_sb_write(sb, mako_sh_str_lit("[\"", 2));
    mako_sh_sb_write(sb, a);
    mako_sh_sb_write(sb, mako_sh_str_lit("\",\"", 3));
    mako_sh_sb_write(sb, b);
    mako_sh_sb_write(sb, mako_sh_str_lit("\"]", 2));
    MakoShStr *res = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    return res;
}

int64_t mako_sh_json_array_len(const MakoShStr *j) {
    if (!j || j->len < 2) return 0;
    int64_t i = 0;
    while (i < j->len && j->data[i] != '[') i++;
    if (i >= j->len) return 0;
    i++;
    while (i < j->len && (j->data[i] == ' ' || j->data[i] == '\t')) i++;
    if (i < j->len && j->data[i] == ']') return 0;
    int64_t cnt = 1;
    int in_str = 0;
    for (; i < j->len; i++) {
        char c = j->data[i];
        if (c == '"' && (i == 0 || j->data[i - 1] != '\\')) in_str = !in_str;
        else if (!in_str && c == ',') cnt++;
        else if (!in_str && c == ']') break;
    }
    return cnt;
}

int64_t mako_sh_json_array_get_int(const MakoShStr *j, int64_t idx) {
    if (!j || idx < 0) return 0;
    int64_t i = 0;
    while (i < j->len && j->data[i] != '[') i++;
    if (i >= j->len) return 0;
    i++;
    int64_t cur = 0;
    while (i < j->len && cur < idx) {
        if (j->data[i] == ',') cur++;
        i++;
    }
    while (i < j->len && (j->data[i] == ' ' || j->data[i] == '\t')) i++;
    int neg = 0;
    if (i < j->len && j->data[i] == '-') { neg = 1; i++; }
    int64_t val = 0;
    while (i < j->len && j->data[i] >= '0' && j->data[i] <= '9') {
        val = val * 10 + (j->data[i] - '0');
        i++;
    }
    return neg ? -val : val;
}

MakoShStr *mako_sh_json_array_get_string(const MakoShStr *j, int64_t idx) {
    if (!j || idx < 0) return sh_str_copy("", 0);
    int64_t i = 0;
    while (i < j->len && j->data[i] != '[') i++;
    if (i >= j->len) return sh_str_copy("", 0);
    i++;
    int64_t cur = 0;
    int in_str = 0;
    while (i < j->len && cur < idx) {
        if (j->data[i] == '"' && (i == 0 || j->data[i - 1] != '\\')) in_str = !in_str;
        else if (!in_str && j->data[i] == ',') cur++;
        i++;
    }
    while (i < j->len && j->data[i] != '"') i++;
    if (i >= j->len) return sh_str_copy("", 0);
    i++;
    int64_t start = i;
    while (i < j->len && j->data[i] != '"') i++;
    return sh_str_copy(j->data + start, i - start);
}

MakoShStr *mako_sh_json_array_push_int(const MakoShStr *j, int64_t v) {
    char nbuf[32];
    int nn = snprintf(nbuf, sizeof(nbuf), "%lld", (long long)v);
    MakoShBuilder *sb = mako_sh_sb_new();
    int64_t end = (j && j->len > 0) ? j->len - 1 : 0;
    while (end > 0 && j->data[end] != ']') end--;
    if (!j || end == 0) {
        mako_sh_sb_write_byte(sb, '[');
        for (int k = 0; k < nn; k++) mako_sh_sb_write_byte(sb, (unsigned char)nbuf[k]);
        mako_sh_sb_write_byte(sb, ']');
    } else {
        for (int64_t k = 0; k < end; k++) mako_sh_sb_write_byte(sb, (unsigned char)j->data[k]);
        if (end > 1) mako_sh_sb_write_byte(sb, ',');
        for (int k = 0; k < nn; k++) mako_sh_sb_write_byte(sb, (unsigned char)nbuf[k]);
        mako_sh_sb_write_byte(sb, ']');
    }
    MakoShStr *res = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    return res;
}

/* Protobuf wire primitives */
MakoShStr *mako_sh_pb_encode_varint(int64_t v) {
    uint64_t u = (uint64_t)v;
    char buf[16];
    int n = 0;
    do {
        uint8_t byte = (uint8_t)(u & 0x7Fu);
        u >>= 7;
        if (u) byte |= 0x80u;
        buf[n++] = (char)byte;
    } while (u && n < 10);
    return sh_str_copy(buf, n);
}

int64_t mako_sh_pb_decode_varint(const MakoShStr *s) {
    if (!s || s->len <= 0) return 0;
    uint64_t res = 0;
    int shift = 0;
    for (int64_t i = 0; i < s->len && shift < 64; i++) {
        uint8_t b = (uint8_t)s->data[i];
        res |= (uint64_t)(b & 0x7Fu) << shift;
        if (!(b & 0x80u)) break;
        shift += 7;
    }
    return (int64_t)res;
}

int64_t mako_sh_pb_varint_len(const MakoShStr *s) {
    return s ? s->len : 0;
}

int64_t mako_sh_pb_encode_key(int64_t field, int64_t wire) {
    return (field << 3) | (wire & 7);
}
int64_t mako_sh_pb_key_field(int64_t k) { return k >> 3; }
int64_t mako_sh_pb_key_wire(int64_t k) { return k & 7; }

MakoShStr *mako_sh_pb_encode_simple(const MakoShStr *name, int64_t id) {
    MakoShBuilder *sb = mako_sh_sb_new();
    MakoShStr *idv = mako_sh_pb_encode_varint(id);
    MakoShStr *nlen = mako_sh_pb_encode_varint(name ? name->len : 0);
    mako_sh_sb_write_byte(sb, 0x0A); /* field 1, wire 2 (string) */
    mako_sh_sb_write(sb, nlen);
    if (name) mako_sh_sb_write(sb, name);
    mako_sh_sb_write_byte(sb, 0x10); /* field 2, wire 0 (varint) */
    mako_sh_sb_write(sb, idv);
    mako_sh_drop_str(idv);
    mako_sh_drop_str(nlen);
    MakoShStr *res = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    return res;
}

MakoShStr *mako_sh_pb_simple_name(const MakoShStr *msg) {
    if (!msg || msg->len < 2 || (uint8_t)msg->data[0] != 0x0A) return sh_str_copy("", 0);
    uint64_t n = 0;
    int shift = 0;
    int64_t p = 1;
    while (p < msg->len && shift < 64) {
        uint8_t b = (uint8_t)msg->data[p++];
        n |= (uint64_t)(b & 0x7Fu) << shift;
        if (!(b & 0x80u)) break;
        shift += 7;
    }
    if (p + (int64_t)n > msg->len) n = (uint64_t)(msg->len - p);
    return sh_str_copy(msg->data + p, (int64_t)n);
}

int64_t mako_sh_pb_simple_id(const MakoShStr *msg) {
    if (!msg || msg->len < 2) return 0;
    int64_t p = 0;
    while (p < msg->len) {
        uint8_t k = (uint8_t)msg->data[p++];
        if (k == 0x0A) {
            uint64_t n = 0;
            int shift = 0;
            while (p < msg->len && shift < 64) {
                uint8_t b = (uint8_t)msg->data[p++];
                n |= (uint64_t)(b & 0x7Fu) << shift;
                if (!(b & 0x80u)) break;
                shift += 7;
            }
            p += (int64_t)n;
        } else if (k == 0x10) {
            uint64_t v = 0;
            int shift = 0;
            while (p < msg->len && shift < 64) {
                uint8_t b = (uint8_t)msg->data[p++];
                v |= (uint64_t)(b & 0x7Fu) << shift;
                if (!(b & 0x80u)) break;
                shift += 7;
            }
            return (int64_t)v;
        } else {
            break;
        }
    }
    return 0;
}

/* UUID v4 (represented as canonical 36-char string handle) */
static uint64_t g_sh_rng = 0x9e3779b97f4a7c15ULL;
static uint64_t sh_xorshift64(void) {
    uint64_t x = g_sh_rng ^ (uint64_t)mako_sh_now_ns();
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    g_sh_rng = x;
    return x;
}

MakoShStr *mako_sh_uuid_v4(void) {
    uint8_t b[16];
    uint64_t r1 = sh_xorshift64();
    uint64_t r2 = sh_xorshift64();
    memcpy(b, &r1, 8);
    memcpy(b + 8, &r2, 8);
    b[6] = (uint8_t)((b[6] & 0x0Fu) | 0x40u);
    b[8] = (uint8_t)((b[8] & 0x3Fu) | 0x80u);
    char buf[40];
    snprintf(buf, sizeof(buf),
        "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7],b[8],b[9],b[10],b[11],b[12],b[13],b[14],b[15]);
    return sh_str_copy(buf, 36);
}

MakoShStr *mako_sh_uuid_nil(void) {
    return sh_str_copy("00000000-0000-0000-0000-000000000000", 36);
}

int64_t mako_sh_uuid_parse_ok(const MakoShStr *s) {
    if (!s || s->len != 36) return 0;
    for (int i = 0; i < 36; i++) {
        char c = s->data[i];
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (c != '-') return 0;
        } else {
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return 0;
        }
    }
    return 1;
}

MakoShStr *mako_sh_uuid_parse(const MakoShStr *s) {
    return mako_sh_uuid_parse_ok(s) ? sh_str_copy(s->data, s->len) : mako_sh_uuid_nil();
}

int64_t mako_sh_uuid_is_nil(const MakoShStr *s) {
    return (s && s->len == 36 && memcmp(s->data, "00000000-0000-0000-0000-000000000000", 36) == 0) ? 1 : 0;
}

int64_t *mako_sh_uuid_check(const MakoShStr *s) {
    int64_t *res = (int64_t *)xcalloc(2, sizeof(int64_t));
    if (mako_sh_uuid_parse_ok(s)) {
        res[0] = 0; /* Ok */
        res[1] = (int64_t)(uintptr_t)sh_str_copy(s->data, s->len);
    } else {
        res[0] = 1; /* Err */
        res[1] = (int64_t)(uintptr_t)sh_str_copy("invalid UUID", 12);
    }
    return res;
}

/* Result error helpers (Result layout: int64_t[2] = { tag (0=Ok,1=Err), payload }) */
int64_t *mako_sh_wrap_err_res(const int64_t *r, const MakoShStr *ctx) {
    int64_t *out = (int64_t *)xcalloc(2, sizeof(int64_t));
    if (!r) return out;
    out[0] = r[0];
    if (r[0] == 1) {
        const MakoShStr *orig = (const MakoShStr *)(uintptr_t)r[1];
        MakoShBuilder *sb = mako_sh_sb_new();
        mako_sh_sb_write(sb, ctx);
        mako_sh_sb_write(sb, mako_sh_str_lit(": ", 2));
        mako_sh_sb_write(sb, orig);
        out[1] = (int64_t)(uintptr_t)mako_sh_sb_string(sb);
        mako_sh_drop_sb(sb);
    } else {
        out[1] = r[1];
    }
    return out;
}

int64_t mako_sh_error_is(const int64_t *r, const MakoShStr *needle) {
    if (!r || r[0] != 1) return 0;
    const MakoShStr *msg = (const MakoShStr *)(uintptr_t)r[1];
    return mako_sh_str_contains(msg, needle);
}

MakoShStr *mako_sh_error_string(const int64_t *r) {
    if (!r || r[0] != 1) return sh_str_copy("", 0);
    const MakoShStr *msg = (const MakoShStr *)(uintptr_t)r[1];
    return sh_str_copy(msg ? msg->data : "", msg ? msg->len : 0);
}

/* Regex (POSIX ERE on macOS/Linux) */
#ifndef _WIN32
#include <regex.h>
int64_t mako_sh_regex_match(const MakoShStr *pat, const MakoShStr *s) {
    char *cp = sh_to_cstr(pat);
    char *cs = sh_to_cstr(s);
    regex_t re;
    int rc = regcomp(&re, cp, REG_EXTENDED | REG_NOSUB);
    int matched = 0;
    if (rc == 0) {
        matched = (regexec(&re, cs, 0, NULL, 0) == 0) ? 1 : 0;
        regfree(&re);
    }
    free(cp);
    free(cs);
    return matched;
}

MakoShStr *mako_sh_regex_capture(const MakoShStr *pat, const MakoShStr *s, int64_t grp) {
    if (grp < 0 || grp >= 16) return sh_str_copy("", 0);
    char *cp = sh_to_cstr(pat);
    char *cs = sh_to_cstr(s);
    regex_t re;
    MakoShStr *out = sh_str_copy("", 0);
    if (regcomp(&re, cp, REG_EXTENDED) == 0) {
        regmatch_t pm[16];
        if (regexec(&re, cs, 16, pm, 0) == 0 && pm[grp].rm_so >= 0 && pm[grp].rm_eo >= pm[grp].rm_so) {
            mako_sh_drop_str(out);
            out = sh_str_copy(cs + pm[grp].rm_so, (int64_t)(pm[grp].rm_eo - pm[grp].rm_so));
        }
        regfree(&re);
    }
    free(cp);
    free(cs);
    return out;
}

MakoShStr *mako_sh_regex_find(const MakoShStr *pat, const MakoShStr *s) {
    return mako_sh_regex_capture(pat, s, 0);
}
#else
int64_t mako_sh_regex_match(const MakoShStr *pat, const MakoShStr *s) {
    return mako_sh_str_contains(s, pat);
}
MakoShStr *mako_sh_regex_capture(const MakoShStr *pat, const MakoShStr *s, int64_t grp) {
    (void)grp;
    return mako_sh_str_contains(s, pat) ? sh_str_copy(pat->data, pat->len) : sh_str_copy("", 0);
}
MakoShStr *mako_sh_regex_find(const MakoShStr *pat, const MakoShStr *s) {
    return mako_sh_regex_capture(pat, s, 0);
}
#endif

/* ---- Additional core stdlib & concurrency primitives ---- */

MakoShMap *mako_sh_map_clone(const MakoShMap *m) {
    if (!m) return mako_sh_map_make(0, 8);
    MakoShMap *out = mako_sh_map_make(m->is_str_key, m->cap > 8 ? m->cap : 8);
    for (int64_t i = 0; i < m->order_len; i++) {
        int64_t k = m->order[i];
        if (mako_sh_map_has(m, k)) {
            mako_sh_map_set(out, k, mako_sh_map_get(m, k));
        }
    }
    return out;
}

MakoShStr *mako_sh_str_copy_pub(const MakoShStr *s) {
    return sh_str_copy(s ? s->data : "", s ? s->len : 0);
}

MakoShStr *mako_sh_temp_dir(void) {
#ifdef _WIN32
    char buf[MAX_PATH];
    DWORD n = GetTempPathA(MAX_PATH, buf);
    return sh_str_copy(buf, (int64_t)n);
#else
    const char *t = getenv("TMPDIR");
    if (!t || !t[0]) t = "/tmp";
    return sh_str_from_cstr(t);
#endif
}

MakoShStr *mako_sh_env_get_or(const MakoShStr *k, const MakoShStr *defv) {
    char *ck = sh_to_cstr(k);
    const char *v = getenv(ck);
    free(ck);
    if (v && v[0]) return sh_str_from_cstr(v);
    return sh_str_copy(defv ? defv->data : "", defv ? defv->len : 0);
}

MakoShStr *mako_sh_path_clean(const MakoShStr *p) {
    if (!p || p->len == 0) return sh_str_copy(".", 1);
    int abs_p = (p->data[0] == '/');
    MakoShSlice *parts = mako_sh_str_split(p, mako_sh_str_lit("/", 1));
    MakoShSlice *stk = mako_sh_slice_make(0, parts->len > 0 ? parts->len : 4);
    for (int64_t i = 0; i < parts->len; i++) {
        MakoShStr *seg = (MakoShStr *)(uintptr_t)parts->data[i];
        if (!seg || seg->len == 0 || (seg->len == 1 && seg->data[0] == '.')) continue;
        if (seg->len == 2 && seg->data[0] == '.' && seg->data[1] == '.') {
            if (stk->len > 0) {
                MakoShStr *top = (MakoShStr *)(uintptr_t)stk->data[stk->len - 1];
                if (!(top->len == 2 && top->data[0] == '.' && top->data[1] == '.')) {
                    stk->len--;
                    continue;
                }
            }
            if (!abs_p) stk = mako_sh_slice_append(stk, (int64_t)(uintptr_t)seg);
        } else {
            stk = mako_sh_slice_append(stk, (int64_t)(uintptr_t)seg);
        }
    }
    MakoShBuilder *sb = mako_sh_sb_new();
    if (abs_p) mako_sh_sb_write_byte(sb, '/');
    for (int64_t i = 0; i < stk->len; i++) {
        if (i > 0) mako_sh_sb_write_byte(sb, '/');
        mako_sh_sb_write(sb, (MakoShStr *)(uintptr_t)stk->data[i]);
    }
    MakoShStr *res = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    mako_sh_drop_slice(stk);
    mako_sh_drop_slice(parts);
    if (res->len == 0) {
        mako_sh_drop_str(res);
        return sh_str_copy(".", 1);
    }
    return res;
}

/* FIPS 180-4 SHA-1 hex */
static uint32_t sh_rotl32(uint32_t x, uint32_t n) { return (x << n) | (x >> (32u - n)); }
MakoShStr *mako_sh_sha1(const MakoShStr *s) {
    const uint8_t *msg = (const uint8_t *)(s && s->data ? s->data : "");
    size_t len = (size_t)(s && s->len > 0 ? s->len : 0);
    uint32_t H[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
    size_t padded = ((len + 9u + 63u) / 64u) * 64u;
    uint8_t *buf = (uint8_t *)xcalloc(padded, 1);
    if (len > 0) memcpy(buf, msg, len);
    buf[len] = 0x80u;
    uint64_t bitlen = (uint64_t)len * 8u;
    for (int i = 0; i < 8; i++) buf[padded - 8 + i] = (uint8_t)((bitlen >> (56 - 8 * i)) & 0xFFu);
    for (size_t off = 0; off < padded; off += 64u) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) {
            w[i] = ((uint32_t)buf[off + i*4] << 24) | ((uint32_t)buf[off + i*4 + 1] << 16) |
                   ((uint32_t)buf[off + i*4 + 2] << 8) | (uint32_t)buf[off + i*4 + 3];
        }
        for (int i = 16; i < 80; i++) w[i] = sh_rotl32(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
        uint32_t a=H[0],b=H[1],c=H[2],d=H[3],e=H[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5A827999u; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1u; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6u; }
            uint32_t t = sh_rotl32(a, 5) + f + e + k + w[i];
            e = d; d = c; c = sh_rotl32(b, 30); b = a; a = t;
        }
        H[0]+=a; H[1]+=b; H[2]+=c; H[3]+=d; H[4]+=e;
    }
    free(buf);
    uint8_t dig[20];
    for (int i = 0; i < 5; i++) {
        dig[i*4]   = (uint8_t)(H[i] >> 24);
        dig[i*4+1] = (uint8_t)(H[i] >> 16);
        dig[i*4+2] = (uint8_t)(H[i] >> 8);
        dig[i*4+3] = (uint8_t)(H[i]);
    }
    return sh_hex_from_bytes(dig, 20);
}

int64_t mako_sh_would_overflow_add(int64_t a, int64_t b) {
    int64_t r;
    return __builtin_add_overflow(a, b, &r) ? 1 : 0;
}
int64_t mako_sh_would_overflow_sub(int64_t a, int64_t b) {
    int64_t r;
    return __builtin_sub_overflow(a, b, &r) ? 1 : 0;
}
int64_t mako_sh_would_overflow_mul(int64_t a, int64_t b) {
    int64_t r;
    return __builtin_mul_overflow(a, b, &r) ? 1 : 0;
}

void mako_sh_alloc_track_reset(void) {}
int64_t mako_sh_alloc_track_live(void) { return 0; }
void mako_sh_runtime_stats_reset(void) {}

typedef struct {
    sh_mutex_t mu;
    MakoShMap *inner;
} MakoShCMap;

MakoShCMap *mako_sh_cmap_new(void) {
    MakoShCMap *cm = (MakoShCMap *)xcalloc(1, sizeof(MakoShCMap));
    sh_mutex_init(&cm->mu);
    cm->inner = mako_sh_map_make(1, 16);
    return cm;
}
void mako_sh_cmap_set(MakoShCMap *cm, const MakoShStr *k, int64_t v) {
    if (!cm) return;
    sh_mutex_lock(&cm->mu);
    mako_sh_map_set(cm->inner, (int64_t)(uintptr_t)k, v);
    sh_mutex_unlock(&cm->mu);
}
int64_t mako_sh_cmap_get(MakoShCMap *cm, const MakoShStr *k) {
    if (!cm) return 0;
    sh_mutex_lock(&cm->mu);
    int64_t v = mako_sh_map_get(cm->inner, (int64_t)(uintptr_t)k);
    sh_mutex_unlock(&cm->mu);
    return v;
}
int64_t mako_sh_cmap_has(MakoShCMap *cm, const MakoShStr *k) {
    if (!cm) return 0;
    sh_mutex_lock(&cm->mu);
    int64_t v = mako_sh_map_has(cm->inner, (int64_t)(uintptr_t)k);
    sh_mutex_unlock(&cm->mu);
    return v;
}
void mako_sh_cmap_delete(MakoShCMap *cm, const MakoShStr *k) {
    if (!cm) return;
    sh_mutex_lock(&cm->mu);
    mako_sh_map_delete(cm->inner, (int64_t)(uintptr_t)k);
    sh_mutex_unlock(&cm->mu);
}
int64_t mako_sh_cmap_len(MakoShCMap *cm) {
    if (!cm) return 0;
    sh_mutex_lock(&cm->mu);
    int64_t v = mako_sh_map_len(cm->inner);
    sh_mutex_unlock(&cm->mu);
    return v;
}

/* ---- Wave 2 ecosystem & testing helpers (maps_equal, path, fmt, fs, sha512, tcp/http) ---- */

int64_t mako_sh_map_equal(const MakoShMap *a, const MakoShMap *b) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    if (a->len != b->len || a->is_str_key != b->is_str_key) return 0;
    for (int64_t i = 0; i < a->order_len; i++) {
        int64_t k = a->order[i];
        if (!mako_sh_map_has(a, k)) continue;
        if (!mako_sh_map_has(b, k)) return 0;
        if (mako_sh_map_get(a, k) != mako_sh_map_get(b, k)) return 0;
    }
    return 1;
}

void mako_sh_map_clear(MakoShMap *m) {
    if (!m) return;
    if (m->entries && m->cap > 0) memset(m->entries, 0, (size_t)m->cap * sizeof(MakoShMapEntry));
    m->len = 0;
    m->order_len = 0;
}

void mako_sh_map_copy(MakoShMap *dst, const MakoShMap *src) {
    if (!dst || !src) return;
    for (int64_t i = 0; i < src->order_len; i++) {
        int64_t k = src->order[i];
        if (mako_sh_map_has(src, k)) {
            mako_sh_map_set(dst, k, mako_sh_map_get(src, k));
        }
    }
}

int64_t mako_sh_leak_mark(void) { return 0; }
int64_t mako_sh_leak_check(int64_t mark) { (void)mark; return 0; }
int64_t mako_sh_fn_has_env(const MakoShClosure *c) { return c != NULL ? 1 : 0; }
int64_t mako_sh_abs(int64_t v) { return v < 0 ? -v : v; }

MakoShStr *mako_sh_fmt_sprintf_d(const MakoShStr *fmt, int64_t v) {
    char nbuf[32];
    int nn = snprintf(nbuf, sizeof(nbuf), "%lld", (long long)v);
    MakoShStr *ns = sh_str_copy(nbuf, nn);
    MakoShBuilder *sb = mako_sh_sb_new();
    int64_t n = (fmt && fmt->data) ? fmt->len : 0;
    int used = 0;
    for (int64_t i = 0; i < n; i++) {
        if (!used && i + 1 < n && fmt->data[i] == '%' && (fmt->data[i + 1] == 'd' || fmt->data[i + 1] == 's' || fmt->data[i + 1] == 'v')) {
            mako_sh_sb_write(sb, ns);
            used = 1;
            i++;
        } else {
            mako_sh_sb_write_byte(sb, (unsigned char)fmt->data[i]);
        }
    }
    mako_sh_drop_str(ns);
    MakoShStr *res = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    return res;
}

MakoShStr *mako_sh_fmt_sprintf3(const MakoShStr *fmt, const MakoShStr *a, const MakoShStr *b, const MakoShStr *c) {
    MakoShBuilder *sb = mako_sh_sb_new();
    int64_t n = (fmt && fmt->data) ? fmt->len : 0;
    int used = 0;
    for (int64_t i = 0; i < n; i++) {
        if (used < 3 && i + 1 < n && fmt->data[i] == '%' && fmt->data[i + 1] == 's') {
            mako_sh_sb_write(sb, used == 0 ? a : (used == 1 ? b : c));
            used++;
            i++;
        } else {
            mako_sh_sb_write_byte(sb, (unsigned char)fmt->data[i]);
        }
    }
    MakoShStr *res = mako_sh_sb_string(sb);
    mako_sh_drop_sb(sb);
    return res;
}

MakoShStr *mako_sh_path_base(const MakoShStr *p) {
    if (!p || p->len == 0) return sh_str_copy(".", 1);
    int64_t end = p->len;
    while (end > 1 && p->data[end - 1] == '/') end--;
    int64_t s = end;
    while (s > 0 && p->data[s - 1] != '/') s--;
    return sh_str_copy(p->data + s, end - s);
}

MakoShStr *mako_sh_path_dir(const MakoShStr *p) {
    if (!p || p->len == 0) return sh_str_copy(".", 1);
    int64_t end = p->len;
    while (end > 1 && p->data[end - 1] == '/') end--;
    int64_t s = end;
    while (s > 0 && p->data[s - 1] != '/') s--;
    if (s == 0) return sh_str_copy(".", 1);
    if (s == 1) return sh_str_copy("/", 1);
    return sh_str_copy(p->data, s - 1);
}

MakoShStr *mako_sh_path_ext(const MakoShStr *p) {
    if (!p || p->len == 0) return sh_str_copy("", 0);
    for (int64_t i = p->len - 1; i >= 0; i--) {
        if (p->data[i] == '/') break;
        if (p->data[i] == '.') return sh_str_copy(p->data + i, p->len - i);
    }
    return sh_str_copy("", 0);
}

int64_t mako_sh_remove_all(const MakoShStr *path) {
    char *cp = sh_to_cstr(path);
#ifdef _WIN32
    int rc = DeleteFileA(cp) ? 0 : (RemoveDirectoryA(cp) ? 0 : -1);
#else
    struct stat st;
    if (lstat(cp, &st) != 0) { free(cp); return 0; }
    if (!S_ISDIR(st.st_mode)) {
        int rc = unlink(cp);
        free(cp);
        return rc == 0 ? 0 : -1;
    }
    DIR *d = opendir(cp);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            size_t clen = strlen(cp) + strlen(ent->d_name) + 2;
            char *child = (char *)xmalloc(clen);
            snprintf(child, clen, "%s/%s", cp, ent->d_name);
            MakoShStr *cs = sh_str_from_cstr(child);
            mako_sh_remove_all(cs);
            mako_sh_drop_str(cs);
            free(child);
        }
        closedir(d);
    }
    int rc = rmdir(cp);
#endif
    free(cp);
    return rc == 0 ? 0 : -1;
}

/* FIPS 180-4 SHA-512 hex */
static uint64_t sh_rotr64(uint64_t x, uint32_t n) { return (x >> n) | (x << (64u - n)); }
MakoShStr *mako_sh_sha512(const MakoShStr *s) {
    static const uint64_t K[80] = {
        0x428a2f98d728ae22ULL,0x7137449123ef65cdULL,0xb5c0fbcfec4d3b2fULL,0xe9b5dba58189dbbcULL,
        0x3956c25bf348b538ULL,0x59f111f1b605d019ULL,0x923f82a4af194f9bULL,0xab1c5ed5da6d8118ULL,
        0xd807aa98a3030242ULL,0x12835b0145706fbeULL,0x243185be4ee4b28cULL,0x550c7dc3d5ffb4e2ULL,
        0x72be5d74f27b896fULL,0x80deb1fe3b1696b1ULL,0x9bdc06a725c71235ULL,0xc19bf174cf692694ULL,
        0xe49b69c19ef14ad2ULL,0xefbe4786384f25e3ULL,0x0fc19dc68b8cd5b5ULL,0x240ca1cc77ac9c65ULL,
        0x2de92c6f592b0275ULL,0x4a7484aa6ea6e483ULL,0x5cb0a9dcbd41fbd4ULL,0x76f988da831153b5ULL,
        0x983e5152ee66dfabULL,0xa831c66d2db43210ULL,0xb00327c898fb213fULL,0xbf597fc7beef0ee4ULL,
        0xc6e00bf33da88fc2ULL,0xd5a79147930aa725ULL,0x06ca6351e003826fULL,0x142929670a0e6e70ULL,
        0x27b70a8546d22ffcULL,0x2e1b21385c26c926ULL,0x4d2c6dfc5ac42aedULL,0x53380d139d95b3dfULL,
        0x650a73548baf63deULL,0x766a0abb3c77b2a8ULL,0x81c2c92e47edaee6ULL,0x92722c851482353bULL,
        0xa2bfe8a14cf10364ULL,0xa81a664bbc423001ULL,0xc24b8b70d0f89791ULL,0xc76c51a30654be30ULL,
        0xd192e819d6ef5218ULL,0xd69906245565a910ULL,0xf40e35855771202aULL,0x106aa07032bbd1b8ULL,
        0x19a4c116b8d2d0c8ULL,0x1e376c085141ab53ULL,0x2748774cdf8eeb99ULL,0x34b0bcb5e19b48a8ULL,
        0x391c0cb3c5c95a63ULL,0x4ed8aa4ae3418acbULL,0x5b9cca4f7763e373ULL,0x682e6ff3d6b2b8a3ULL,
        0x748f82ee5defb2fcULL,0x78a5636f43172f60ULL,0x84c87814a1f0ab72ULL,0x8cc702081a6439ecULL,
        0x90befffa23631e28ULL,0xa4506cebde82bde9ULL,0xbef9a3f7b2c67915ULL,0xc67178f2e372532bULL,
        0xca273eceea26619cULL,0xd186b8c721c0c207ULL,0xeada7dd6cde0eb1eULL,0xf57d4f7fee6ed178ULL,
        0x06f067aa72176fbaULL,0x0a637dc5a2c898a6ULL,0x113f9804bef90daeULL,0x1b710b35131c471bULL,
        0x28db77f523047d84ULL,0x32caab7b40c72493ULL,0x3c9ebe0a15c9bebcULL,0x431d67c49c100d4cULL,
        0x4cc5d4becb3e42b6ULL,0x597f299cfc657e2aULL,0x5fcb6fab3ad6faecULL,0x6c44198c4a475817ULL
    };
    uint64_t H[8] = {
        0x6a09e667f3bcc908ULL,0xbb67ae8584caa73bULL,0x3c6ef372fe94f82bULL,0xa54ff53a5f1d36f1ULL,
        0x510e527fade682d1ULL,0x9b05688c2b3e6c1fULL,0x1f83d9abfb41bd6bULL,0x5be0cd19137e2179ULL
    };
    const uint8_t *msg = (const uint8_t *)(s && s->data ? s->data : "");
    size_t len = (size_t)(s && s->len > 0 ? s->len : 0);
    size_t padded = ((len + 17u + 127u) / 128u) * 128u;
    uint8_t *buf = (uint8_t *)xcalloc(padded, 1);
    if (len > 0) memcpy(buf, msg, len);
    buf[len] = 0x80u;
    uint64_t bitlen = (uint64_t)len * 8u;
    for (int i = 0; i < 8; i++) buf[padded - 8 + i] = (uint8_t)((bitlen >> (56 - 8 * i)) & 0xFFu);
    for (size_t off = 0; off < padded; off += 128u) {
        uint64_t w[80];
        for (int i = 0; i < 16; i++) {
            uint64_t v = 0;
            for (int b = 0; b < 8; b++) v = (v << 8) | buf[off + i*8 + b];
            w[i] = v;
        }
        for (int i = 16; i < 80; i++) {
            uint64_t s0 = sh_rotr64(w[i-15], 1) ^ sh_rotr64(w[i-15], 8) ^ (w[i-15] >> 7);
            uint64_t s1 = sh_rotr64(w[i-2], 19) ^ sh_rotr64(w[i-2], 61) ^ (w[i-2] >> 6);
            w[i] = w[i-16] + s0 + w[i-7] + s1;
        }
        uint64_t a=H[0],b=H[1],c=H[2],d=H[3],e=H[4],f=H[5],g=H[6],h=H[7];
        for (int i = 0; i < 80; i++) {
            uint64_t S1 = sh_rotr64(e, 14) ^ sh_rotr64(e, 18) ^ sh_rotr64(e, 41);
            uint64_t ch = (e & f) ^ ((~e) & g);
            uint64_t t1 = h + S1 + ch + K[i] + w[i];
            uint64_t S0 = sh_rotr64(a, 28) ^ sh_rotr64(a, 34) ^ sh_rotr64(a, 39);
            uint64_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint64_t t2 = S0 + maj;
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        H[0]+=a; H[1]+=b; H[2]+=c; H[3]+=d; H[4]+=e; H[5]+=f; H[6]+=g; H[7]+=h;
    }
    free(buf);
    uint8_t dig[64];
    for (int i = 0; i < 8; i++) {
        for (int b = 0; b < 8; b++) dig[i*8 + b] = (uint8_t)(H[i] >> (56 - 8 * b));
    }
    return sh_hex_from_bytes(dig, 64);
}

/* POSIX TCP & HTTP core primitives */
#ifndef _WIN32
int64_t mako_sh_tcp_listen(int64_t port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((uint16_t)port);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(fd, 64) != 0) {
        close(fd);
        return -1;
    }
    return (int64_t)fd;
}

int64_t mako_sh_tcp_accept(int64_t lfd) {
    int cfd = accept((int)lfd, NULL, NULL);
    return cfd >= 0 ? (int64_t)cfd : -1;
}

int64_t mako_sh_tcp_connect(const MakoShStr *host, int64_t port) {
    char *chost = sh_to_cstr(host);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { free(chost); return -1; }
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, chost, &addr.sin_addr) <= 0) {
        struct hostent *he = gethostbyname(chost);
        if (!he || !he->h_addr_list || !he->h_addr_list[0]) {
            free(chost); close(fd); return -1;
        }
        memcpy(&addr.sin_addr, he->h_addr_list[0], sizeof(addr.sin_addr));
    }
    free(chost);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    return (int64_t)fd;
}

int64_t mako_sh_tcp_write(int64_t fd, const MakoShStr *data) {
    if (fd < 0 || !data || data->len <= 0) return 0;
    ssize_t n = send((int)fd, data->data, (size_t)data->len, 0);
    return n >= 0 ? (int64_t)n : -1;
}

MakoShStr *mako_sh_tcp_read(int64_t fd, int64_t max_bytes) {
    if (fd < 0 || max_bytes <= 0) return sh_str_copy("", 0);
    if (max_bytes > 1048576) max_bytes = 1048576;
    char *buf = (char *)xmalloc((size_t)max_bytes + 1);
    ssize_t n = recv((int)fd, buf, (size_t)max_bytes, 0);
    if (n <= 0) { free(buf); return sh_str_copy("", 0); }
    buf[n] = '\0';
    MakoShStr *out = (MakoShStr *)xmalloc(sizeof(MakoShStr));
    out->data = buf;
    out->len = (int64_t)n;
    out->owned = 1;
    return out;
}

int64_t mako_sh_tcp_close(int64_t fd) {
    if (fd < 0) return -1;
    return close((int)fd) == 0 ? 0 : -1;
}

int64_t mako_sh_io_wait(int64_t fd, int64_t timeout_ms) {
    if (fd < 0) return -1;
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET((int)fd, &rfds);
    struct timeval tv;
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (int)((timeout_ms % 1000) * 1000);
    int r = select((int)fd + 1, &rfds, NULL, NULL, &tv);
    return r > 0 ? 1 : (r == 0 ? 0 : -1);
}

MakoShStr *mako_sh_http_get(const MakoShStr *url) {
    if (!url || url->len < 8 || memcmp(url->data, "http://", 7) != 0) return sh_str_copy("", 0);
    int64_t p = 7;
    int64_t host_end = p;
    while (host_end < url->len && url->data[host_end] != ':' && url->data[host_end] != '/') host_end++;
    MakoShStr *host = sh_str_copy(url->data + p, host_end - p);
    int64_t port = 80;
    int64_t path_pos = host_end;
    if (path_pos < url->len && url->data[path_pos] == ':') {
        path_pos++;
        port = 0;
        while (path_pos < url->len && url->data[path_pos] >= '0' && url->data[path_pos] <= '9') {
            port = port * 10 + (url->data[path_pos] - '0');
            path_pos++;
        }
    }
    const char *path_ptr = (path_pos < url->len) ? (url->data + path_pos) : "/";
    int64_t path_len = (path_pos < url->len) ? (url->len - path_pos) : 1;
    int64_t fd = mako_sh_tcp_connect(host, port);
    if (fd < 0) { mako_sh_drop_str(host); return sh_str_copy("", 0); }
    MakoShBuilder *req = mako_sh_sb_new();
    mako_sh_sb_write(req, mako_sh_str_lit("GET ", 4));
    for (int64_t i = 0; i < path_len; i++) mako_sh_sb_write_byte(req, (unsigned char)path_ptr[i]);
    mako_sh_sb_write(req, mako_sh_str_lit(" HTTP/1.0\r\nHost: ", 17));
    mako_sh_sb_write(req, host);
    mako_sh_sb_write(req, mako_sh_str_lit("\r\nConnection: close\r\n\r\n", 23));
    MakoShStr *reqs = mako_sh_sb_string(req);
    mako_sh_tcp_write(fd, reqs);
    mako_sh_drop_str(reqs);
    mako_sh_drop_sb(req);
    mako_sh_drop_str(host);
    MakoShBuilder *resp = mako_sh_sb_new();
    for (;;) {
        MakoShStr *chunk = mako_sh_tcp_read(fd, 4096);
        if (chunk->len == 0) { mako_sh_drop_str(chunk); break; }
        mako_sh_sb_write(resp, chunk);
        mako_sh_drop_str(chunk);
    }
    mako_sh_tcp_close(fd);
    MakoShStr *full = mako_sh_sb_string(resp);
    mako_sh_drop_sb(resp);
    int64_t sep = mako_sh_str_index(full, mako_sh_str_lit("\r\n\r\n", 4));
    if (sep < 0) return full;
    MakoShStr *body = sh_str_copy(full->data + sep + 4, full->len - sep - 4);
    mako_sh_drop_str(full);
    return body;
}
#else
int64_t mako_sh_tcp_listen(int64_t port) { (void)port; return -1; }
int64_t mako_sh_tcp_accept(int64_t lfd) { (void)lfd; return -1; }
int64_t mako_sh_tcp_connect(const MakoShStr *h, int64_t p) { (void)h; (void)p; return -1; }
int64_t mako_sh_tcp_write(int64_t fd, const MakoShStr *d) { (void)fd; (void)d; return -1; }
MakoShStr *mako_sh_tcp_read(int64_t fd, int64_t m) { (void)fd; (void)m; return sh_str_copy("", 0); }
int64_t mako_sh_tcp_close(int64_t fd) { (void)fd; return -1; }
int64_t mako_sh_io_wait(int64_t fd, int64_t t) { (void)fd; (void)t; return -1; }
MakoShStr *mako_sh_http_get(const MakoShStr *u) { (void)u; return sh_str_copy("", 0); }
#endif

MakoShStr *mako_sh_host_os(void) {
#if defined(__APPLE__)
    return mako_sh_str_lit("darwin", 6);
#elif defined(_WIN32)
    return mako_sh_str_lit("windows", 7);
#else
    return mako_sh_str_lit("linux", 5);
#endif
}

MakoShStr *mako_sh_host_arch(void) {
#if defined(__aarch64__) || defined(_M_ARM64)
    return mako_sh_str_lit("arm64", 5);
#elif defined(__x86_64__) || defined(_M_X64)
    return mako_sh_str_lit("x86_64", 6);
#else
    return mako_sh_str_lit("unknown", 7);
#endif
}
