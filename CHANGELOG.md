# Changelog

## Unreleased

### Self-hosting: full 3-stage native bootstrap + IR optimizer + register-backed codegen + CLI + `pull` + `extern "C"` (`makoc`)

Mako now compiles Mako end-to-end through a reproducible 3-stage native bootstrap (`Stage 0 → Stage 1 → Stage 2 → Stage 3`) with **byte-for-byte identical** relocatable object output (`cmp stage2.o stage3.o` = 0 diff), an IR optimizer with struct SROA, closure capture SROA + direct inlining, general CFG-aware escape-safe heap drop insertion (**0 leaks** under `leaks --atExit`, ASan clean), and ARM64 callee-saved register allocation, full CLI (`build`/`run`/`check`/`test`/`lint`/`fmt`/`doc`/`pkg`/`prove`/`version`), stdlib & single-file `pull` module loading, `extern "C"` FFI, `#[derive(json)]`, path-sensitive NLL `hold` checks, Windows x86_64 PE/COFF object emission + `#ifdef _WIN32` runtime shim, cross-OS GitHub Actions `selfhost` CI matrix, and zero Rust/C/Clang/LLVM codegen on the Stage 1+ compiler path:

- **Full CLI & `pull` module loader** (`compiler/main.mko`, `compiler/parser.mko`): added `makoc build`, `makoc run`, `makoc check`, `makoc test` (`test_*`/`Test*` discovery + companion `<stem>.mko` loading), `makoc lint [--identity]`, `makoc fmt [--check]`, `makoc doc` (Markdown API generator with doc comments), `makoc pkg <init|info|check>` (`mako.toml` manifest handling), `makoc prove` (`requires`/`ensures`/`invariant`/`prove` verification with `z3` SMT-LIB2 integration), and `makoc version`, plus `pull "pkg"` / `pull "./file.mko"` / `as alias` (`pack <name>` default alias namespacing) and `extern "C" fn` parsing & auto-linking.
- **IR optimizer, CFG heap drops & register-backed native codegen** (`compiler/zzzzzzz_sh_opt.mko`, `compiler/zzzzzzzz_arm64_emit.mko`, `compiler/zzzzzzzzz_x64_emit.mko`, `compiler/zzzzzzzzzz_coff_emit.mko`): added constant folding, dead-code elimination, `extern "C"` devirtualization, **struct SROA**, **closure capture SROA + 1-capture binary-op inlining**, **general CFG-aware escape-safe heap drop insertion** (`sh_opt_heap_drops` for non-escaping local slices, maps, `StrBuilder`s, and heap strings across reassignments and all exits), superinstruction fusion (`ADD_LOCAL_CONST`, `LOAD_ADD_CONST`, `CMP_JZ`), ARM64 callee-saved register allocation (`x19..x26` for locals `0..7`), register-to-register & `black_box` peephole fusions, inline null-safe `len`/`cap`, plus Mach-O, Linux ELF64 (ARM64 & x86_64), and Windows PE/COFF (`0x8664`) writers. All 8 kernels of `examples/bench/micro.mko` match exact checksums (5-run median vs `rustc -O3 -flto`: `closure_env_create` **0.51×**, `struct1m` **0.97×**, `actor200k` 1.17×, `chan50k` 1.22×, `map50k` 1.77×, `string20k` 1.80×, `slice100k` 2.09×, `fib30x5` 2.62×).
- **Full-language IR, keyed actors, bump-slab `arena` & path-sensitive NLL** (`compiler/zzzzzzz_sh_defs.mko`, `compiler/zzzzzzz_sh_lower.mko`): compiles all 326 functions / 51 structs of `compiler/` plus structs (`..base`, value-copy cloning, `#[derive(json)]`), generics (`[T]`/`<T>`/`List<T>`), `on Type` (`self`/`mut self`), dynamic `interface` vtables & interface-function method dispatch, `enum`/`Option`/`Result`/`error`/`errorf`/`wrap_err`/`error_is`/`error_string`/`?`/`match` (statement & expression position), bare `{ ... }` blocks, labeled loops (`outer: while/for`, `break outer`, `continue outer`), `map[K]V`, slices (`[]byte(...)`, 3-index `a[lo:hi:max]`, `copy`), tuples, `for` (`range`/`for range xs`/`a..b`/int/slice/string/map), LIFO `defer`, `f"..."`, capturing closures (`fn(...)` & `|x| ...`), `crew`/`kick`/`cancel`/`cancelled`/`join`/`fan`/channels/`select`/`chan_select4`, stateful & multi-parameter boxed `actor` (with field default initializers), deterministic bump-slab `arena` (`arena_text`/`arena_ints`/`arena_stamp`), atomic refcounted `share_int`/`share_clone`/`share_get`/`share_set`/`share_add`/`share_drop`, stdlib builtins (`bytes`/`sort_ints`/`sort_strings`/`rune_count`/`args`/`env_set`/`base64_*`/`sha256`/`hmac_sha256`/`json_*`/`regex_*`/`pb_*`/`uuid_*`/`log_*`/`metric_*`/`gauge_*`/`hist_*`/`fmt_*`/`mkdir`/`path_join`/`now_ms`/`sleep_ms`/`dbg`/`dbg_str`/`str_*`/`utf8_*`/scalar casts), and path-sensitive NLL `hold` move checking (incl. const-false edges and post-`continue` dead code).
- **Portable minimal platform ABI shim** (`runtime/selfhost_rt.c`): standalone C11 shim (`-Wall -Wextra -Werror` clean) with both POSIX and `#ifdef _WIN32` thread/sync/fs/clock implementations, interned zero-alloc string literal pool, bump-slab `MakoShArena`, refcounted `MakoShShareInt`, SHA-256/HMAC-SHA256, JSON, protobuf, UUID v4, POSIX ERE regex, metrics/logging, and test assertions.
- **Gate, fixtures & 3-OS CI** (`scripts/selfhost-gate.sh`, `.github/workflows/ci.yml`, `compiler/testdata/selfhost_bootstrap_smoke.mko`, `compiler/testdata/selfhost_lang_parity.mko`, `compiler/testdata/selfhost_bad_hold_move.mko`): verifies Stage 0 → 1 → 2 → 3 byte-identical fixed point (`cmp stage2.o stage3.o`), **55 differential Stage 0 vs Stage 3 fixtures** (`examples/*.mko` sweep: **119 / 156**, `examples/testing/*_test.mko` live pass: **145 / 490**), 8 live `examples/testing/*_test.mko` gate suites (`add_test`, `compound_assign_test`, `raw_array_safety_test`, `chan_string_send_timeout_test`, `actor_nested_state_test`, `iface_multi_test`, `capturing_closure_test`, `map_chan_test`), `makoc lint`/`fmt`/`doc`/`pkg`/`prove`, positive & negative path-sensitive NLL `hold` checks, AddressSanitizer CFG heap drop stress check, `examples/bench/micro.mko` checksums, cross-target ELF64 + Windows PE/COFF full-compiler object emission, and a `selfhost` CI matrix verified **100% GREEN across all 3 OSes** (`ubuntu-latest` ELF64 2,717,960 B, `macos-latest` Mach-O 1,563,392 B, `windows-latest` PE/COFF 2,594,218 B; GitHub Actions run `51368511033`).

### Contracts: `requires`, `ensures`, `invariant`, and `mako prove`

- Functions take `requires` / `ensures` clauses and loops take `invariant`.
  Violations exit with status 1 and name the clause, function and line.
- `mako prove file.mko` proves contracts, index/slice bounds and nonzero
  divisors for all inputs with z3, and prints counterexamples.
- **Fixed:** the native backend silently ignored `prove` clauses; only the C
  backend checked them. `prove` is now another spelling of `requires`, enforced
  on every backend.

### Self-hosting: simple if/else statement emission (print-arms simple if/else)

The stage-1 native machine-code emission path now supports a slightly wider
shape of `fn main()`: a **simple if/else statement whose then and else arms
each contain a single `print_int` call** (void main, one simple `if ... else`,
`let` bindings outside the branch). The verified typed IR lowers the
if/else to a 4-block control-flow graph (entry → then → else → merge) and the
emission converts it to native machine code through a two-pass (scratch-size
then emit) strategy: entry straight-line code + a signed-comparison
conditional branch to the else block, then/else arms emitting a print path
followed by a jump to the merge block, and a void merge block followed by the
exit path. The merge block is emitted as an empty block; the exit syscall is
emitted once at the end.

- **Typed IR support** (`compiler/zzzzzz_ir.mko`): the `print_int`-in-arms
  shape is recognized (`simple_if` + `print_arms`) and lowers to the
  4-block shape with `IR_BRANCH` in the entry, bare `IR_JUMP` in the arms and
  a void `IR_RETURN` merge block. Existing gate fixtures are unaffected.
- **Emission support** (`compiler/zzzzzz_codegen.mko`): a new `codegen_emit_main_code_cfg` path handles the 4-block shape (entry + conditional branch, then block, else block, void merge block) with an honest shape guard — other CFG shapes (return-value merge, `let`-binding merge) and non-main functions are rejected honestly. Signed comparisons lower on both targets: x86_64 (`cmp` + `jle`/`jl`/`jge`/`jg`/`jne`/`je`) and ARM64 (`subs` + `b.le`/`b.lt`/`b.ge`/`b.gt`/`b.ne`/`b.eq`).
- **Shared emission helper** (`codegen_emit_straightline_block`): the straight-line instruction emission (constants, negation, + - * /, comparisons, `print_int` calls) is now a single helper shared by the straight-line path and the CFG path, instead of two copies.
- **`scripts/selfhost-gate.sh`** gains an if/else emission gate: runs stage-1 on `compiler/testdata/if_else_print_arms.mko` and asserts the executable prints `42`.
- Verified end-to-end on macOS ARM64 (Mach-O) and by object inspection on both Linux targets (ELF64, machine 62 x86_64 / machine 183 ARM64). Windows remains unsupported (COFF not implemented).

## 0.7.6

### Self-hosting: native machine-code emission — critical proof + Linux x86_64 (ELF64)

The stage-1 compiler (written in Mako, built by stage-0) now emits native machine code for the **straight-line integer subset**, byte-for-byte in Mako, linked through the system linker, and runs through the raw syscall interface (`write`/`exit`) with no C runtime — no clang/lld/LLVM, no C, and no Rust on the machine-code path.

**Critical proof (macOS ARM64, Mach-O):**

- **Stage-1 self-hosted compiler emits native machine code** (`compiler/zzzzzz_codegen.mko`, `compiler/main.mko`, `compiler/zzzzzz_ir.mko`, `compiler/zzzzz_types.mko`): a single `fn main()` with int literals, `+`, `-`, `*`, `/`, unary negation, local `let` bindings, and one or more `print_int` calls is lowered through the verified typed IR and emitted as a Mach-O relocatable object, then linked with `cc`. Programs that are not straight-line (control flow, multiple functions, structs, `%`/`^`, parameters in `main`, > 7 live SSA values) are rejected honestly, never miscompiled.
- **New builtin-call support in the typed IR**: `print_int(...)` call sites are retained in the straight-line subset (a builtin callee with no IR body); the verifier accepts them (checking argument count/range only) and the type inferencer types `print_int(...)` as `int` when its argument is int-typed.
- **Register allocator**: straight-line values are read at most once, so registers are reused as values die (`[x3..x7, x11, x15]` pool).
- **Negative-sign handling** in the decimal-conversion path (aligned with the C runtime's `print_i64`): sign detection, magnitude via `neg`, '-' prefix write, do-while loop so value 0 prints `0`.
- Exact ARM64 encodings (verified against clang disassembly) for `movz`/`movk` (literals > 65535 via `movk` at shifts 16/32/48), `mov`/`add`/`sub` register and immediate forms, `mul`, `sdiv`, `msub` (modulo), `neg`, `cmp`, `strb` register and immediate offset, `adr`, `svc`, `b.eq`/`b.ge`/`b.ne`, forward/backward unconditional branches.
- **`scripts/selfhost-gate.sh`** gains a straight-line emission gate: runs stage-1 on `compiler/testdata/straight_line_integer.mko`, asserts the emitted executable runs with exit 0 and prints `9\n-95\n-99999`.

**Linux ARM64 (ELF64):**

- **`host_os()` / `host_arch()` builtins** (`src/types/mod.rs`, `src/codegen/mod.rs`, `src/native_ir.rs`, `runtime/mako_rt.h`, `runtime/native_runtime.c`): the compiler now knows its host OS and architecture (`windows`/`darwin`/`linux`/`wasi`/`unknown` × `arm64`/`x86_64`/`x86`/`unknown`) for both the C and the native backends.
- **ELF64 object writer** (`compiler/zzzzzz_codegen.mko`): a 64-bit relocatable object — header, `.text` at offset 64, null/`_main`/`_start` symbols, `.strtab`/`.symtab` — byte-for-byte in Mako, without invoking clang/lld/LLVM.
- **Platform-aware syscall emission**: macOS ARM64 (`x16 = 4` + `svc #0x80`) vs Linux ARM64 (`x8 = 64` + `svc #0`, `x8 = 93` exit) depending on detected platform; ARM64 instructions are identical across platforms.
- `compiler/main.mko` dispatches on the detected platform; `scripts/selfhost-gate.sh` detects the host OS and requires the matching marker (`mach-o:` / `elf:`) from the straight-line gate.

**Linux x86_64 (ELF64):**

- **x86_64 instruction emission**: `mov`/`imul`/`div` register and immediate forms (including `movabs` for values > 2^31), `neg`, `jns`/`jne`, the print path, the exit path — verified against `clang -target x86_64-unknown-linux-gnu` disassembly.
- **x86_64 ELF64 writer**: selects the x86_64 machine type (`e_machine = 62`) on Linux x86_64 hosts alongside the ARM64 type (`e_machine = 183`); object format (header, `.text` at offset 64, `.symtab`/`.strtab`) is identical for both.
- **`codegen_emit_main_code` dispatch**: one code path now selects the SSA register pool (`rbx`, `r10`-`r15`), the instruction emission, the print path and the exit syscall by platform, avoiding a per-platform rewrite of the straight-line emission.
- **Register-indexed x86_64 print path**: the buffer index lives in `r9` (dec-in-register) and the length is derived as `32 - r9` at the end — no `inc`/`dec` on memory operands, no `mov r9, [rsp+N]` in the loop. (The prior `inc dword [rsp+36]` + computed-index byte-store pattern crashed under the qemu-user emulation in alpine Docker even for clang-compiled binaries.)
- **Host detection**: `codegen_host_platform()` recognizes Linux x86_64 (`linux` + `x86_64`) and Windows x86_64 (`windows` + `x86_64`) hosts; Windows x86_64 is still honestly rejected because the COFF container is not implemented.
- **Test hook**: `MAKO_HOST_OVERRIDE_OS=linux` / `MAKO_HOST_OVERRIDE_ARCH=arm64` (and `=x86_64`) forces the detected platform for local emission verification without a Linux host; the override prints the platform-correct marker (`mach-o:` / `elf:` / `coff:`). Unset by default; real hosts are unaffected.
- **Verified**: both Linux fixtures (ARM64 + x86_64) and the macOS Mach-O path print the expected `9\n-95\n-99999` output with exit code 0 under an alpine Linux container (Docker, qemu-user) or natively on macOS; edge cases (`0`, `1`, `-1`, `90000000`, `7500000000`, `-8999999999`, values > 2^31) all correct; `readelf -h/-S/-s` reports no warnings for the x86_64 object.
- Requirements: macOS ARM64 (Mach-O) and Linux (ARM64, x86_64) hosts; `cc` link; unsupported platforms (Windows COFF) are skipped, never miscompiled.

## 0.7.3

### Memory safety, ownership hardening & runtime correctness

- **Native backend double-free on struct-payload slice append (`src/native_ir.rs`, `src/native_codegen.rs`, `src/llvm_codegen.rs`)**: `let grown = append(xs, v)` on `[]Option[T]` / `[]Result[…]` (a struct-element pointer-slice) let the clone and the result share the same heap payload blocks — both owners double-freed them at scope exit. Struct-element `PtrSlice` values now clone through the typed deep clone (`mako_native_ptr_slice_clone_typed`) and drop through the typed element drop (`mako_native_ptr_slice_drop_typed`) on the Cranelift and LLVM paths — the same contract as `[]struct` — so grown and source no longer alias payloads. Regression coverage: `examples/testing/slice_let_bind_append_test.mko`.
- **Nested `[][]T` slices (C + native backends)**: C-side nested helpers (`mako_arr_arr_{int,string,float,bool,byte}_*`) were hand-duplicated across five files-worth of templates with plain-`malloc` outer buffers, so `let grown = append(xs, v)` crashed on `mako_rc_retain` garbage, and native-side nested slabs shallow-copied elements or dropped borrowed inner slices. The five built-in nested-slice families now use one templated macro (`MAKO_NESTED_ARRAY`) with RC-tracked outer buffers end-to-end (`make`/`append`/`clone`/`release_replaced`/`slice_expr`/`free`) — matching the codegen-generated `[][]struct` helpers — and `maps_values` deep-clones slice elements on both backends so a returned `[][]T` is owned (no double-free when it and the map exit together). Regression coverage: `examples/testing/nested_let_bind_append_test.mko`.
- **Nested `[][]byte` literals & appends (C + native backends)**: the `[]byte` annotation was ignored at the nested-literal emission path on the C backend (a `[][]byte = [[1,2],[3,4]]` literal compiled as int-typed inner arrays and failed to link) and at the native fallback in `lower_array_literal_with_type` / the `append` lowering (inner arrays were inferred as `[]int`). Nested `[][]byte` literals and appends now lower through the byte-literal path on both backends — guaranteeing the inner arrays are byte-typed on escape, append, and let-bind. Regression coverage: `examples/testing/nested_let_bind_append_test.mko`. The same nested byte-literal path now applies to **struct-field retention** (`Box { data: [[1, 2]] }` and `let b = Box { data: grown }`): the struct-field typecheck gives literals the declared field type as expected context and the struct-lit emission routes byte literals through `emit_nested_byte_array_lit`, and the C forward-decl block no longer double-typedefs the five built-in `MakoArr_arr_*` types that `MAKO_NESTED_ARRAY` already emits in `runtime/mako_rt.h` (struct fields of any `[][]T` family failed to compile with "typedef redefinition" before).


- **Zero-copy compile-time string literals (`runtime/mako_rt.h`)**: Changed `mako_str_from_cstr` to return an unowned static string view (`_rc = 2`) for compile-time string literals instead of heap-allocating on every literal evaluation, eliminating string literal allocations and hot-path `malloc`/`free` churn while keeping `mako_str_from_buf` for dynamic C string buffers.
- **Format-specifier & ABI fixes after 16-byte `MakoString` transition (`runtime/mako_tls.h`, `runtime/mako_std.h`, `src/tooling.rs`, `examples/testing/plugin_product_test.mko`)**:
  - Fixed 4 `snprintf` calls in `runtime/mako_tls.h` that passed `uint32_t` `MakoString.len` to `%zu` before a subsequent `%s` vararg (which caused stack reading corruption on 64-bit targets).
  - Updated `mako_plugin_load` / `mako_plugin_call_str` in `runtime/mako_std.h`, `src/tooling.rs`, and `examples/testing/plugin_product_test.mko` so dynamic `.dylib`/`.so` plugins match the 16-byte `MakoString` ABI and free temporary `dlerror()` strings cleanly.
- **Comprehensive ownership & leak-check (`MAKO_LEAK_CHECK=1`) fixes (`src/codegen/mod.rs`, `runtime/mako_rt.h`, `runtime/mako_goext.h`)**:
  - Marked `Expr::Fan` results and inline `Expr::Array` call-site arguments as owned values registered for scope-exit drop.
  - Added channel element drops on `break`/`return` inside `for msg in ch` loops (`mako_chan_str_recv` / `mako_chan_arr_recv` / `mako_chan_bytes_recv`).
  - Added deep-clone and element-drop support for nested slices (`MakoArr_Arr_*`), generic `Result[T, E]` / `Option[T]` (`MakoGenRes_*` / `MakoGenOpt_*`) carrying slices/maps/structs, and map value helpers storing slices, bags, or inner maps (`map[K][]V`, `map[K]Option[V]`, `map[K]Result[V, E]`, `map[K]map[K2]V`, `[]map[K]V`).
  - Added `MakoReflectValue` drop support (`mako_reflect_value_free`) for `reflect_of` and `json_parse_value`, plus `OWNED_STRING_BUILTINS` entries for `error_message`, `error_kind`, `error_chain`, `error_root_cause`, `error_trace`, and `hex_dump`.
  - Fixed internal temporary leaks in `mako_hex_dump`, `mako_msgpack_decode`, `mako_cbor_decode`, `mako_yaml_parse`, `mako_toml_parse`, `mako_avro_decode_record`, `mako_queue_pop`, and `mako_priority_pop` in `runtime/mako_goext.h`.
  - Distinguished non-constant borrowed/ring-buffer `MakoString` views (`_rc = 3`) from immortal compile-time literals (`_rc = 2`) in `mako_str_view` / `mako_str_free` / `mako_str_clone` (`runtime/mako_rt.h`, `runtime/mako_std.h`, `runtime/mako_net.h`, `runtime/mako_sip.h`, `runtime/native_bridge.c`) so `mako_str_free` is a safe no-op while `mako_str_clone` deep-copies into an RC-managed heap buffer.
  - Fixed double-free on `Option[map[K]V]` / `Result[map[K]V, E]` pattern bindings (`Some(x)` / `Ok(x)`) by keeping map pointer bindings borrowed within match arms while deep-cloning bare `MakoMap*` arguments passed across `crew.kick(...)` on both C and native backends (`src/codegen/mod.rs`, `src/native_ir.rs`).
  - Added full key and value ownership management (`_key_clone`, `_key_drop`, `_val_clone`, `_val_drop`) for struct-keyed maps (`MakoMapK_*` in `src/codegen/mod.rs`) across insert, overwrite, `delete`, `maps_clear`, `maps_clone`, `maps_copy`, `maps_keys`, `maps_values`, and temporary struct-literal key lookups (`m[K{...}]`, `has(m, K{...})`, `delete(m, K{...})`, `let v, ok = m[K{...}]`), plus loop-scope protection in `ident_used_after_current` so outer owned locals used inside loops are cloned on each iteration instead of moved on iteration 0.
  - Added full value and key ownership management (`_val_drop`, `_val_clone`, `_val_eq`, `_key_clone`, `_key_drop`, `prepare_map_bag_store_rhs`) for `map[K]Option[T]` and `map[K]Result[T, E]` maps storing heap-owned strings, boxed slices (`Option[[]T]` / `Result[[]T, E]`), or boxed structs (`Option[Struct]` / `Result[Struct, E]`), plus borrowed-scrutinee payload cloning in `match m[k]` / `match arr[i]` (`emit_option_some_bind` / `bind_pattern_locals`), `Err(s)` borrowed-string cloning, and scope-exit drop registration for temporary `MakoEnum_*` match scrutinees.
  - Fixed memory leaks and COW aliasing across stdlib collections, error chains, channel `select`, and temporary expressions (`runtime/mako_stdlib.h`, `runtime/mako_rt.h`, `runtime/native_bridge.c`, `src/codegen/mod.rs`, `src/native_ir.rs`):
    - Freed intermediate `mako_path_base` allocation in `mako_path_ext` and prevented double evaluation in `mako_str_from_cstr` / `mako_str_view` macros.
    - Fixed `mako_queue_pop_int` / `mako_queue_pop_str` on empty slices with `cap > 0` and added COW detachment (`mako_rc_shared`) to `mako_list_pop_int`, `mako_list_pop_str`, `mako_list_clear_int`, `mako_list_clear_str`, `mako_heap_pop_int`, and `mako_native_heap_pop_int_ptr`.
    - Fixed `let b = append(a, x)` and consuming collection helpers (`list_push_*`, `list_pop_*`, `list_insert_*`, `list_remove_*`, `list_clear_*`, `stack_push_*`, `stack_pop_*`, `queue_push_*`, `queue_pop_*`, `heap_push_int`, `heap_pop_int`) when bound to a new `let` variable on both `--backend c` and `--backend native` so the source slice is not mutated or double-freed.
    - Returned zero-copy views from `mako_error_unwrap` / `mako_error_root`, freed overwritten inner slices in `mako_arr_arr_*_set` when `old.cap > 0` and `mako_rc_shared(old.data)`, flushed thread-local `select` string recv slots (`mako_select_str_flush_tls`) on task/worker exit and atexit leak check, avoided double-cloning values in `MakoMapSS*` / `MakoMapFS*` / `MakoMapBS*` `IndexAssign` and `return m[k]`, and registered temporary owned receivers/arguments in `len(...)`, `cap(...)`, `expr[i]`, `log(...)`, and method/package calls (`pkg.fn(...)`) for scope-exit drop.
- **Dead-code elimination (`src/dce.rs`), WSI/native bridge parity (`src/native_ir.rs`, `runtime/native_bridge.c`, `runtime/mako_wsi.h`), and C11/C++17 header hygiene**:
  - Preserved `Interface_method` and `Interface_Concrete_method` implementations when an `interface` type is reachable in `src/dce.rs` (fixing `mako build` / `mako run` on dynamic interface dispatch programs such as `examples/iface_dyn.mko`, `examples/iface_multi.mko`, and `examples/iface_unit_dyn.mko`).
  - Hoisted `MakoIface_*` fat-pointer struct declarations ahead of user `struct` typedefs in `src/codegen/mod.rs` so structs holding interface fields compile cleanly on `--backend c`, and added bytewise equality/hash emission (`memcmp` / `mako_hash_bytes`) for runtime C value-struct fields such as `HttpRequest` (`MakoHttpRequest`).
  - Fixed `file_append(fd, data)` arity lowering on `--backend native` (`src/native_ir.rs`, `runtime/native_bridge.c`) so 2-argument file descriptor appends work identically across `--backend c` and `--backend native`.
  - Scoped `<objc/objc.h>`'s `id` typedef and `MSG`/`CLS`/`SEL` macros inside `runtime/mako_wsi.h` on macOS so user functions/identifiers named `id` (e.g. `examples/hold_into_call.mko`) do not collide with Objective-C headers.
  - Added `--backend native` bridge lowers for `gfx_present`, `gfx_event_type`, `gfx_event_key`, `gfx_event_mouse_x`, `gfx_event_mouse_y`, `gfx_event_mouse_button`, `gfx_is_open`, `gfx_asset_size`, `mako_c_abs`, and `mako_c_add` (`src/native_ir.rs`, `runtime/native_bridge.c`).
  - Removed a duplicate `extern "C"` closing brace in `runtime/mako_net.h`, moved `#endif /* MAKO_GOEXT_H */` to the end of `runtime/mako_goext.h`, added C++-compatible pointer casts in `MAKO_MAP_CLONE_STORAGE`, fixed a `goto` bypassing variable initialization in `runtime/mako_gpu.h`, updated `examples/bench/http_bench_server.mko` to `http_bind`/`http_path`, and added `let mut` to mutated slice bindings in `examples/make_bytes.mko`.
- Fix `if let` inside deeply nested blocks (crew, while, if, defer, unsafe) triggering "internal: if let was not desugared".
- Fix `if let` init variable cleanup emitted outside its C scope, causing undeclared identifier errors on the C backend.
- Fix native backend `error_trace` showing `<unknown>` instead of the source filename in error chains.
- Fix Windows `pread_cached`/`pread_line` stubs and `ReadFile` fallback for cache-miss path.

## 0.7.2

### Systems programming, native backend parity & Go 1.21–1.23 ergonomics

- **Native backend (`--backend native`) parity for systems & Go 1.21+ primitives (`src/native_ir.rs`, `runtime/native_bridge.c`)**:
  - Lowered 128-bit integers (`i128` / `u128` binary operators, casts, `u128_from_parts`, `i128_from_parts`, `u128_hi`, `u128_lo`, `i128_hi`, `i128_lo`, `u128_add`/`sub`/`mul`/`div`/`rem`/`shl`/`shr`/`eq`/`cmp`/`to_hex`, `i128_add`/`sub`/`mul`/`div`/`cmp`), raw memory typed and endian accessors (`mem_read_*`, `mem_write_*`, `mem_zero`, `mem_copy`, `mem_cmp`), raw-address hardware atomics (`mem_atomic_*`, `memory_fence`), VM and positional I/O (`mmap_anon`, `munmap`, `mprotect_raw`, `madvise`, `msync`, `pread_raw`, `pwrite_raw`, `flock`, `poll_fd`), 4-lane SIMD vector operations (`simd_f32x4_*`, `simd_i32x4_add`, `simd_i16x8_add`, `simd_fma`), variadic `min`/`max`, polymorphic `clamp`, and `clear(m_or_s)` on `--backend native`.
- **Scatter-gather I/O, shared memory & interactive piped subprocesses (`runtime/mako_stdlib.h`, `runtime/native_bridge.c`, `src/types/mod.rs`, `src/codegen/mod.rs`, `src/native_ir.rs`)**:
  - Added `readv_raw`, `writev_raw`, `preadv_raw`, and `pwritev_raw` for zero-copy vectored I/O across raw pointer/length slices.
  - Added `mprotect_raw`, `shm_open_raw`, and `shm_unlink_raw` for POSIX shared memory and page protection control.
  - Added `proc_spawn_piped`, `proc_write_stdin`, `proc_close_stdin`, `proc_read_stdout`, `proc_wait_nb`, `proc_exit_code`, `proc_kill`, and `proc_close` for interactive non-blocking child process pipes.
- **Hardware bitops, endianness & wrapping/saturating arithmetic**:
  - Added `hton16`/`ntoh16`, `hton32`/`ntoh32`, `hton64`/`ntoh64`, `bit_clz64`, `bit_ctz64`, `bit_popcnt64`, `bit_ffs64`, `bit_rotl64`, `bit_rotr64`, `wrapping_add`, `wrapping_sub`, `wrapping_mul`, `saturating_add`, and `saturating_sub`, plus unaligned endian memory loads/stores (`mem_read_u16_le`/`be`, `mem_read_u32_le`/`be`, `mem_read_u64_le`/`be`, `mem_write_u16_le`/`be`, `mem_write_u32_le`/`be`, `mem_write_u64_le`/`be`, `mem_zero`, `mem_copy`, `mem_cmp`).
- **Go 1.21–1.23 `slices` & `maps` ergonomics builtins**:
  - Added polymorphic `slice_binary_search(s, target) -> (int, bool)`, `slice_compact(s)`, `slice_delete(s, i, j)`, `slice_insert(s, i, v)`, `slice_grow(s, n)`, `slice_clip(s)`, `slice_contains(s, target)`, `slice_index(s, target)`, `slice_equal(a, b)`, `slice_compare(a, b)`, `slice_reverse(s)`, `slice_min(s)`, `slice_max(s)`, `slice_replace(s, i, j, rep)`, `slice_repeat(s, count)`, `map_keys(m)`, `map_values(m)`, `map_equal(a, b)`, `map_clear(m)`, `map_clone(m)`, and `map_copy(dst, src)`.
- **Zero-allocation kernel event poller (`kqueue`/`epoll`), CPU intrinsics & file-backed `mmap_file` (`runtime/mako_stdlib.h`, `runtime/native_bridge.c`)**:
  - Added `poller_new`, `poller_add`, `poller_mod`, `poller_del`, `poller_wait`, and `poller_close` for direct batch kernel readiness multiplexing into caller slices.
  - Added `cpu_ticks`, `cpu_pause`, `prefetch_read`, `prefetch_write`, `mmap_file`, `alloc_aligned` (tracked by `MAKO_LEAK_CHECK=1`), and `free_aligned`.
- **Full `struct` + `enum` concurrency across `crew.kick` / `job.join` (`src/types/mod.rs`, `src/codegen/mod.rs`)**:
  - Enabled structs containing unit or payload `enum` fields, payload `enum` arguments/returns, and user `struct` returns across `crew.kick(...)` / `job.join()` with deep-cloning on spawn and zero-leak cleanup on both C and native backends (closing row 23 of `docs/PAIN_POINTS.md`).
- **Struct alignment attributes & compile-time layout intrinsics (`src/parser/mod.rs`, `src/types/mod.rs`, `src/codegen/mod.rs`, `src/native_ir.rs`)**:
  - Added `#[align(N)]` and `#[cache_aligned]` (64-byte alignment) on struct definitions, `sizeof(T)`, `alignof(T)`, `offsetof(StructType, "field")`, and `static_assert(cond, "msg")` across both C and native backends.
- **Native LLVM backend, actor scaling & nested struct-slice speed optimizations (`src/llvm_codegen.rs`, `src/codegen/mod.rs`, `runtime/mako_rt.h`, `runtime/native_runtime.c`)**:
  - Set non-`main` functions to `Linkage::Internal` in `src/llvm_codegen.rs`, bounded `slow_cap` in inline slice append helpers for LLVM ScalarEvolution, and added inline `map[int]int` make/drop/get LLVM IR fast paths (`native_parity` `0.98x`, `native_fib` `0.97x`, `native_slice` `1.00x`, `native_string_slice` `0.63x`, `native_map` `0.16x`, `native_io` `1.00x` vs Rust).
  - Added a producer-side thread-local write-combining batch buffer (`mako_tls_actor_buf[64]`), O(1) lock-free task registry, and OS thread stack cache fast path in `runtime/mako_rt.h`, beating Rust across all 11 rows of `./scripts/bench-actor-scaling.sh` (`0.04x–0.73x` vs Rust, up to `287 Mmsg/s`).
  - Compacted `MakoString` in `runtime/mako_rt.h` from 24 bytes to 16 bytes (`{ char *data; uint32_t len; uint32_t _rc; }`) and hoisted counted nested struct-slice bounds checks (`arr[r].field[c]`) into the loop preheader with 4-way scalar interleaving in `src/codegen/mod.rs`, beating Rust on `examples/bench/nested_index_read.mko` (`nested_index_scores` `0.82x` Rust, `nested_index_labels` `0.97x` Rust).

## 0.7.0

### Generics parity

- Multi-bound type parameters: `fn f[T: Reader + Closer](x: T)`.
- Bounded generic structs and enums: `struct Repo[T: Storable] { item: T }`.
- Interface inheritance: `interface Printable: Describable { fn format(self) -> string }`.
- Default method bodies in interfaces; types that don't override get the default.
- Methods on generic structs: `on Pair[T] { fn first(self) -> T { return self.a } }`.
- Where clauses: `fn f[T](x: T) where T: A + B { ... }` as alternative to inline bounds.
- Associated types: `interface Iterator { type Item }` / `on Counter: Iterator { type Item = int }`.
- Enum methods via on-blocks: `on Direction { fn name(self) -> string { ... } }`.
- Fixed-size array types: `[int; 8192]` with type-level size enforcement.
- Dynamic dispatch foundation: vtable generation, fat pointers (`MakoIface_*`), and heterogeneous interface array types.

### Systems programming & runtime speed

- **Channel & Actor runtime fast-path (`runtime/mako_rt.h`, `runtime/native_bridge.c`, `src/native_ir.rs`, `src/codegen/mod.rs`)**:
  - Replaced `pthread_mutex_lock` dylib crossings on the `MakoChan` hot path with an inline C11 atomic spinlock (`mako_chan_lock` / `mako_chan_unlock`) and gated `pthread_cond_signal` behind `waiters_recv > 0` / `waiters_send > 0`, cutting `chan50k` to **0.45x Rust (2.2x faster than Rust)**.
  - Added a 128-byte-aligned consumer batch buffer (`batch_buf[64]`) in `MakoChan` for `mako_actor_recv` with adaptive user-space spin/coalesce before kernel `pthread_cond_wait`, cutting `actor200k` from `11.8ms` (`1.28x` Rust) to **1.83ms (0.17x Rust — 6x faster than Rust)**.
  - Added `#pragma clang loop unroll_count(4)` to unlabeled `while` loops in C codegen, cutting `struct1m` from `514us` (`1.00x` Rust) to **269us (0.52x Rust — nearly 2x faster than Rust)**. All 7 kernels in `./scripts/bench-gate.sh` now beat Rust (`0.17x`–`0.73x`).
- **Raw-address hardware atomics & memory fences**: `mem_atomic_load_i64`, `mem_atomic_store_i64`, `mem_atomic_add_i64`, `mem_atomic_sub_i64`, `mem_atomic_exchange_i64`, `mem_atomic_cas_i64`, `memory_fence` for shared-memory IPC and lock-free rings.
- **Zero-copy positional I/O, VM advice & file locking**: `pread_raw`, `pwrite_raw`, `madvise`, `msync`, `flock`, `poll_fd`.
- **Go 1.21+ `clear`, `min`, `max`, `clamp` parity**: `clear(m_or_s)` clears any `map[K]V` or zeroes any `[]T` slice in-place; `min` and `max` are variadic (2+ args) and polymorphic across `int`/fixed-width ints, `i128`/`u128`, `float`/`f32`, and `string`; `clamp` is polymorphic across numeric types.
- Short/long fixed-width and systems scalar aliases (`u8`/`uint8`/`byte`, `i8`/`int8`, `i16`/`int16`, `u16`/`uint16`, `i32`/`int32`/`rune`/`char`, `u32`/`uint32`, `i64`/`int64`/`isize`, `u64`/`uint64`/`usize`/`uintptr`, `f32`/`float32`, `f64`/`float64`/`float`) and matching cast builtins across typechecking, monomorphization, C codegen, and native IR.
- 128-bit integers (`i128`/`int128`, `u128`/`uint128`): native `__int128` / `unsigned __int128` arithmetic, comparisons, bitwise operations, `print` support, casts, and `i128_from_parts`/`u128_from_parts`/`i128_hi`/`i128_lo`/`u128_hi`/`u128_lo`.
- True hardware byte-width fields in `#[packed]` structs (`uint8_t`, `int8_t`, `uint16_t`, `int16_t`, `uint32_t`, `int32_t`, `uint64_t`, `int64_t`, `mako_i128_t`, `mako_u128_t`, `float`, `double`) and `sizeof_val(x) -> int` builtin.
- Raw memory typed accessors: `mem_read_u64`/`mem_write_u64`, `mem_read_u32`/`mem_write_u32`, `mem_read_i16`/`mem_write_i16`, `mem_read_u16`/`mem_write_u16`, `mem_read_f32`/`mem_write_f32`, `mem_read_f64`/`mem_write_f64`.
- Endian & 32/64-bit bit manipulation: `bswap16`, `htons`, `ntohs`, `htonl`, `ntohl`, `rotr64`, `rotl32`, `rotr32`, `clz32`, `ctz32`, `popcount32` (plus shift-by-0 UB guard in `rotl64`).
- 4-lane SIMD vector operations: `simd_f32x4_add`, `simd_f32x4_sub`, `simd_f32x4_mul`, `simd_f32x4_scale`, `simd_i32x4_add`, `simd_i16x8_add`.
- Thread-local storage: `thread_local let counter: int = 0` — emits C11 `_Thread_local`.
- Packed structs: `#[packed] struct PageHeader { ... }` — `__attribute__((packed))` for wire protocols and on-disk layouts.
- Process control: `process_fork`, `process_exec`, `process_wait`, `process_pipe`, `process_dup2`, `process_setsid` — container runtimes and database backends.
- Hypervisor primitives: `ioctl`, `mmap_anon`, `munmap`, `mprotect`, `mem_read/write_i64/i32/byte` — KVM-based virtual machines.
- Scatter-gather I/O: `writev`, `sendmsg`, `sendfile` — zero-copy block transfers for SAN/iSCSI.
- SIMD f32 vector ops: `simd_f32x4_dot`, `simd_f32x4_hadd`, `simd_fma` — auto-vectorizes to NEON/SSE at -O2.
- Bit manipulation: `clz`, `ctz`, `popcount`, `bswap64`, `bswap32`, `rotl64` — codec entropy coding.
- Real-time safety: `#[no_alloc]` annotation rejects heap allocation (RC, malloc, append, string concat) in annotated functions. Forces arena-only patterns for audio/video DSP hot paths.

### Memory safety

- Hold/unique-field move tracking & string field cloning (`src/types/mod.rs`, `src/codegen/mod.rs`, `src/incremental.rs`): removed `Type::String` from `is_copy_type` so `hold let x = "hi"` bindings remain move-checked (restoring all 43 `examples/bad/hold_*.mko` compile-fail checks), while allowing repeated reads of `string` fields on unique structs in `note_unique_field_move` and returning `None` for `MakoString` in `Codegen::prepare_owned_field_move` so assigning/storing a struct's `string` field retains it via `mako_str_clone` instead of zeroing the source field with `memset`. Also included the compiler binary modification timestamp in `.mako/cache` typecheck and object fingerprints (`COMPILER_CACHE_VERSION = "mako-incr-8"`).
- Narrow numeric type completeness (`src/types/mod.rs`, `src/parser/mod.rs`, `src/codegen/mod.rs`, `src/native_ir.rs`): completed `u16`/`uint16`, `u32`/`uint32`, `i16`/`int16`, and `f32`/`float32` support across `type_is_owning`, `is_copy_type`, binary arithmetic/comparison/bitwise typechecking, unary `-`/`~`, literal return/let/struct-literal coercion, channels/`make`/closures/POD/reflection checks, generic monomorphization (`tag_to_type_expr`, `type_from_mono_tag`, `type_expr_mono_tag`), C codegen (`type_expr_c` and `f32` cast/arithmetic/print lowering), and native IR scalar/cast lowering.
- Self-contained runtime headers (`runtime/*.h`): added missing prerequisite `#include` directives across `mako_security.h`, `mako_hpack_huffman.h`, `mako_http.h`, `mako_goext.h`, `mako_leak.h`, `mako_tls.h`, `mako_ws.h`, `mako_db.h`, `mako_domain.h`, `mako_fmt.h`, `mako_game.h`, `mako_mail.h`, `mako_template.h`, `mako_cloud.h`, and `mako_unicode17.h` so all 40 headers in `runtime/*.h` pass standalone `clang -fsyntax-only -x c -std=c11 -Iruntime` with zero errors.
- C++ header compatibility (`runtime/mako_rt.h`): expanded `dtable` from `char[200]` to `char[201]` in `mako_int_to_str` so the trailing NUL byte does not trigger a C++ initializer-string overflow diagnostic under clangd/C++ compilers.
- macOS `_POSIX_C_SOURCE` compatibility (`runtime/mako_stdlib.h`): added explicit `MAKO_SENDFILE_DECL` forward declaration for BSD `sendfile` when `_POSIX_C_SOURCE` hides `<sys/socket.h>`'s declaration.
- Scatter-gather I/O leak fix (`runtime/mako_stdlib.h`): `mako_writev`, `mako_readv`, `mako_sendmsg`, and `mako_recvmsg` now free their temporary `struct iovec` allocations before returning.
- RC allocation tracking (`runtime/mako_rt.h`): `mako_rc_release` and `mako_rc_release_last` now record `mako_rc_free_count` and `mako_rc_free_bytes` using the 4-byte size slot in `MAKO_RC_HEADER`, so `MAKO_LEAK_CHECK=1` accurately tracks reference-counted string and slice frees.
- Slice growth helpers (`runtime/mako_rt.h`, `runtime/mako_stdlib.h`, `runtime/mako_goext.h`, `runtime/mako_std.h`, `runtime/mako_tok.h`): added `mako_slice_push` and `mako_str_array_push` that release the previous RC backing buffer when reallocating, and migrated runtime slice-building functions (`mako_env_keys`, `mako_read_dir`, `mako_filepath_walk_into`, `mako_regex_find_all`, `mako_zip_list`, `mako_gob_decode_strs`, `mako_yaml_get_list`, `mako_yaml_keys`, `mako_toml_keys`, `mako_msgpack_decode_array_int`, `mako_cbor_decode_array_int`, `mako_avro_decode_array_int`, `mako_tok_encode*`).
- String list/slice element ownership (`runtime/mako_stdlib.h`, `src/codegen/mod.rs`): `mako_list_pop_str` and `mako_queue_pop_str` preserve the popped string across element destruction; `mako_list_insert_str`, `mako_list_remove_str`, `mako_slices_reverse_strs`, `mako_strings_copy`, and `mako_list_concat_str` clone retained string elements into new `MakoStrArray` buffers; `Stmt::Assign` string-array diff cleanup frees removed RC strings even when their refcount was 1.
- C backend temporary & borrow tracking (`src/codegen/mod.rs`): sorted `OWNED_STRING_BUILTINS` (fixing binary search lookups) and added `cmap_get2`/`cmap_get3i`; routed `MakoString`-borrowing and slice-borrowing builtin arguments through `emit_str_arg_borrow` and `emit_slice_arg_borrow` so temporary arguments are freed after the call; tracked `Expr::Try` (`?`) results for scope-exit drop and freed `err` on `Option` early return; freed temporary struct/enum operands in `==`/`!=` comparisons, temporary owned strings in relational `<`/`<=`/`>`/`>=` comparisons, and temporary owned strings in string interpolation.
- COW refcount leak fix: struct field replacement with same-pointer COW clones (from `mako_int_array_clone` RC bump) now releases the extra reference. Three codegen sites patched: `write_elem_dest_destroy`, `emit_reassign_free`, `emit_assign_owning_struct`.
- View-to-owned tracking: slice views promoted to owned via `append` are now freed at scope exit via `force_own_drop`.
- JSON derive leak fix: `json_merge`, `json_b`, `json_i`, `json_f`, `json_object_str` now free intermediate key/value temporaries.
- DCE enum retention: unit enum variants used as bare values (`let d = North`) now keep the declaring enum alive.
- DCE method retention: all `TypeName_*` functions on reachable types are BFS-walked so transitive dependencies (e.g. methods called from default interface bodies) survive elimination.
- DCE generic mono retention: monomorphized functions (`show__Dog`) and struct method monos (`Wrapper__Dog_show`) are preserved when their generic template or mono type is reachable.
- GCC 14+ compatibility: const-cast all `mako_arr_*_of` and `mako_str_array_of` call sites to satisfy stricter `incompatible-pointer-types` enforcement.
- LLVM backend: graceful skip when bundled lld is incompatible with updated macOS SDK TAPI files.

## 0.6.38

- CMap integer reads release temporary buffers for stored empty strings before
  returning the fallback, including composite-key reads (issue #77). Linux
  ASan/UBSan/LSan coverage checks missing keys, empty values, and replacements.
- **Refcounted strings**: `mako_str_clone` is O(1) — atomic refcount bump
  instead of `malloc + memcpy`. MakoString gains a `_rc` flag (1 = RC, 0 =
  plain malloc). `mako_str_free` routes by flag. `mako_str_concat` and
  `mako_str_from_cstr` produce RC strings. Non-RC sources (runtime helpers,
  FFI) are promoted to RC on first clone (issue #69).
- DCE: struct types referenced only via another struct's field type (e.g.
  `[]Col` in `Tab.cols`) are no longer eliminated. Previously DCE would remove
  the child struct, causing codegen to lower the field to `MakoIntArray` instead
  of the correct `MakoArr_Col` — breaking nested struct-array access patterns
  like `tabs[ti].cols[ci].cname` (issue #66 follow-up).
- C backend: `__mako_sp_*` element pointers are scoped to the C block that
  declared them. Nested `arr[i].field` reads inside `if`/`else` and `while`
  loops no longer reuse a temp after that brace closes, so sibling arms and
  later statements re-emit a pointer instead of compiling as an undeclared
  identifier (issue #66).
- C backend: array literals with struct-typed variable elements (`[s1, s2]`
  where `s1`/`s2` are idents, not struct literals) now emit `MakoArr_{sn}_of`
  with proper deep cloning of owned fields, preventing double-free when the
  original variables are freed at scope exit.
- C backend: RC string reassignment always releases old reference — fixes
  leak when cloned strings share the same data pointer.
- Native bridge: `bridge_borrow_str` sets `_rc=0`, `bridge_take_str` copies
  RC strings into plain buffers for native ownership.
- Worker pool threads use configurable stack size (8 MB default), matching
  direct-spawned tasks. Fixes stack overflow on recursive SQL evaluation
  in UNION queries (issue #71).
- **Built-in leak detector**: `mako run --leak-check` / `mako test --leak-check`
  / `MAKO_LEAK_CHECK=1`. Tracks RC alloc/free counts via atomics and reports
  leaked allocations at process exit. Cross-platform — works on macOS, Linux,
  and Windows without ASan.
- Windows: SQL/crypto/network tests skip gracefully when platform libraries
  are unavailable. Quarantine reduced from 18 to 15 tests.
- Generated single-port actor loops block on one `actor_recv` per message.
  `actor_try_recv` is a single-message poll (no thread-local prefetch, so named
  ports cannot mix mail). `actor_recv_batch` remains the opt-in drain of up to
  16 ready messages under one lock (issue #64).
- `mako_chan_try_recv` uses the same trylock / wake-only-if-waiters path as
  `mako_chan_recv`. Cap-1 send/recv skip ring-index math. `chan50k` stays a
  1.5× regression budget — a noisy CI host is a rerun, not a quieter bar.

## 0.6.36

- C backend: borrowed `arr[i].field` reads (graphs, routes, records, nested
  `rows[r].cells[c].score`, FayDB columns) emit `&arr.data[i]` after a bounds
  check instead of copying the whole element or the array header. The element
  pointer is reused while the index is live. `builder_write` / `len` of that
  string does not `mako_str_clone`. `let t = arr[i]`, stores, and
  `return col.values[i]` still clone so owners stay distinct. `Some`/`Ok` of a
  nested field or string-index clones the borrow; `s + "x"` uses
  `mako_str_concat` rather than reallocating the container's buffer (issue #66).
- C backend: structs with more than eight owning fields drop and reassign
  through a shared helper instead of inlining one free per field at every
  scope exit. Channel send failures and kick workers use the same helper.

## 0.6.35

- Increase bounded single-port actor prefetch to 64 ready messages to reduce
  mailbox locking under sustained load; FIFO, prompt partial batches, and
  typed shutdown cleanup remain intact (#64).

- Destroy owned fields in unread struct channel messages on final release,
  without adding send/receive overhead (#64).

- Reclaim command-line argument arrays and temporary signal names (#64).

- Preserve owned POD backing on prefix self-reslices and materialize offset
  views before replacement, fixing connection free-slot recycling leaks (#64).
- Reclaim temporary filename prefixes and keep page-write ownership regressions
  portable across platforms with unsupported page managers (#64).

- Release fresh owning struct arguments after borrowed calls, including nested
  database result processing (#64).

- Reclaim replaced owning structs inside indexed fields and temporary page-manager
  write buffers, closing session-slot and checkpoint leaks (#64).

- Reclaim temporary strings consumed by `len`, including channel receive and
  user-function results (#64).

- Release superseded retained channel fields when replacing a struct with a
  returned alias, preventing per-connection handle leaks (#64).

- Reclaim `str_cut` results and temporary strings borrowed by user functions,
  file operations, and case-insensitive slice searches (#64).

- Run element destructors when replacing owned struct-array fields so table and
  column replacement releases nested payloads on the final reference (#64).

- Free the previous string after self-reassignment through allocating string
  builtins such as trim; these functions borrow their input (#64).

- Release superseded owned payloads in nested struct-field assignments, including
  log-array trimming and append growth (#64).

- Fix retained slice-field replacement leaking a reference when the old and new
  headers share backing storage; preserve append ownership and retained aliases.

- C backend: reclaim copied `bytes(string)` buffers on normal and early scope
  exits, preserving returned ownership and borrowed views. Add a dedicated
  LeakSanitizer regression for repeated disk-page-style scans (#64).
- Reclaim temporary strings used by builders and TCP writes and owned token
  arrays from `str_fields`. Avoid the byte-buffer allocation in
  `len(bytes(text))`, including when the source string is temporary (#64).
- Release temporary struct payloads after channel sends have made their owned
  copy, including rejected and timed-out sends (#64).
- Reclaim inline byte-index buffers and temporary conversion/search arguments;
  extend allocation-free byte-length checks to string-array elements (#64).
- Release superseded retained slice references when replacing array/map
  elements, preserving independent snapshots and borrowed views (#64).
- Scalar-key struct maps now release owned value fields on delete, clear, and
  destruction; clones, copies, and value arrays preserve independent ownership.
  String map assignment keys also avoid leaking temporary strings (#64).

- Document release-artifact verification, sanitizer/build-profile differences, and correct pgbench database arguments when investigating application throughput regressions (#64).

- Single-port actor loops batch up to 64 ready messages per receive lock, preserving FIFO, early returns, and typed cleanup of prefetched messages on shutdown. Named ports retain per-message priority checks. `actor_len` excludes the bounded in-flight batch.
- Boolean messages and pairs of integers in the signed 24-bit range avoid envelope allocation; larger pairs fall back to full-width envelopes. Actor payload isolation can transfer exclusive slice backing while continuing to snapshot shared and borrowed storage recursively.
- Add a keyed sharding example, batch/packing boundary tests, and sanitizer/race coverage for batched shutdown. Document mailbox contention measurements and per-shard transaction constraints.
- Reclaim raw `actor_spawn` handles at scope exit and temporary concatenated/interpolated strings passed into generated message constructors.
- Channel slices release their elements after the final reference and retain channels across copy-on-write growth. Native channel aliases and struct fields retain/release the correct mailbox representation. Named-port polling uses allocation-free `actor_try_recv`, avoiding temporary Result allocations; C ownership lookup also preserves mangled port names such as `exec`.

- Native function values now release their wrappers and reference-counted capture environments after calls, scope exit, and worker handoff. Aliases and returned closures retain their storage independently, including after an explicit `fn_drop` of another binding.
- C function-value aliases retain their shared capture environment, preventing double-free; temporary callbacks with immutable captures are reclaimed at scope exit.
- Keep small-function inlining optional so recursive functions compile with GCC. Linux/glibc integer channels with more than one slot use adaptive mutexes to reduce short lock-contention waits.

- Close actor mailboxes before draining to prevent concurrent sends escaping cleanup. Generated send helpers consume and destroy rejected envelopes; `Name_try_send` and `Name_drop_message` cover nonblocking and unsent messages.
- Snapshot mutable slice payloads, recursively through structs, before actor enqueue; reject payload types without an isolation contract. Preserve the zero-allocation scalar path. Buffered channel wakeups now stop issuing redundant signals once all waiting peers have work.
- Preserve closure-local returns inside actor handlers. Add concurrent shutdown, closed/full mailbox, and owned-payload regression tests on both backends.
- Reclaim C string temporaries used by channel sends, map lookups/deletes, and literal comparisons, plus owned unguarded Result error bindings; preserve borrowed payloads. The adversarial string fixture reports zero leaked allocations.
- Add `scripts/bench-actor-scaling.sh`: matched Rust/Mako measurements for 1–8 producers and 1–8 independent actor shards, with bounded queues and checked message totals.
- C backend: struct typedefs emit in field-dependency order, and struct names are registered before field types are lowered, so a handle struct defined after its users (actor ports) is a complete type rather than `int64_t`.
- DCE keeps `Type_method` (`Dog_describe`) and no longer keeps every `*_send` because `send` is a method (`FayEngine_Shutdown_send`).
- `select` channel names that collide with C/POSIX (`exec`, `read`, …) are mangled the same way as locals, so a select on those identifiers compiles.
- Named actor ports: `receive Exec(...) on exec` / `receive Bye on control` give one isolated actor multiple `chan[int]` mailboxes. Spawn returns a handle struct of those ports; `Name_Msg_send(h, …)` and `Name_port_send(h, msg)` post to the right queue. The loop `try_recv`s in port order (a port named `control` is always first) then parks on `select timeout -1`. Single-port actors are unchanged (`chan[int]` mailbox). Tests: `examples/testing/actor_ports_test.mko`.
- Kick Send: structs whose fields are all Send (e.g. a handle of channels) may cross `crew.kick`.
- Actor / channel speed: buffered send/recv wakes a waiting peer on the same lock (no unlock/relock); actor dispatch is an else-if chain; generated message constructors are `always_inline`; `actor_pack` of constant ints is folded. `chan50k` and new `actor200k` (single producer vs Rust `sync_channel(64)`) sit at a 1.5× regression budget.
- Adversarial actor tests: `examples/testing/actor_adversarial_memsafe_test.mko` (early-return reuse, heap envelopes, drain, ctor-stop, pack vs pointer) plus `actor_pack_overflow_abort.mko` in the memory-safety gate.
- Actor envelope lifetime:
  - Labeled `continue` (including `return` in a receive arm) now drops owns between the target loop and the continue site, so early returns no longer leak envelope strings, slices, or channels.
  - Shutdown drain unboxes remaining envelopes by tag and runs field destructors instead of a shallow `free()` of the shell.
  - Envelope pointers are sent as full `int64` values with the tag in the envelope's first field. Scalar `actor_pack` sets bit 63 so packed ints cannot be confused with heap pointers; payloads that do not fit signed 48-bit abort rather than truncate.
  - Constructor-path stop (`tag == 0` before state init) drains and closes the mailbox before returning.
- Fix native typed-actor envelope ownership: queued payloads stay alive until receipt, and receivers release their envelopes and owned fields after handling each message.

- Comprehensive Actor Feature Suite and Memory Safety:
  - Constructor parameters: `actor Name(ctor_params...) { ... }` generates `Name_spawn(ctor_params...)` and `Name_spawn_cap(cap, ctor_params...)`, automatically registering parameters as state fields accessible on `self.param` across all receive arms.
  - Whole-state assignment: `self = new_state` in receive arms allows complete atomic state transitions.
  - Whole-state helper passing: `helper(self)` passes the mutable actor state struct to external functions.
  - Per-arm zero-allocation fast path: 0-parameter messages and single `int`/`int64` scalar messages bypass heap allocations entirely, bit-packing tags and 48-bit payloads (`mako_actor_pack`), enabling Rust-speed scalar message throughput even in mixed actors.
  - Typed message payloads: complex parameters (`string`, `chan[T]`, slices, structs) are automatically packed into typed envelope structs with caller-owns semantics.
  - Labeled early return in receive arms: `return` inside a `receive` arm targets `continue __actor_loop`, cleanly aborting message handling and resuming the actor loop without exiting the function or breaking prematurely from nested `for`/`while` loops.
  - Graceful channel close: detects tag 0 when the actor mailbox is closed (`actor_stop`), cleanly terminating the actor loop without 100% CPU spinning.
  - Mailbox draining on shutdown: unboxes leftover envelopes by tag and drops nested owners (strings, slices, channels) rather than a shallow `free()` of the shell.
  - Fix actor `self.field` resolution in indexed assignments, match guards, interpolated strings, and nested receive bodies in multi-file projects (#63).
  - Expand deferred actors before type checking in `mako check` and `mako lint` so generated actor functions resolve consistently.
- Memory Safety & Slice Allocator Fixes:
  - Added `MakoArr_arr_byte` to `slice_backing_release` using matching `free()`, resolving double-free and invalid-free crashes on nested byte slices.
  - Distinguish slice append buffer growth from reassignments to eliminate double-free of transferred elements.
  - Add comprehensive adversarial actor tests (`examples/testing/actor_comprehensive_test.mko` and `examples/testing/actor_nested_state_test.mko`) passing cleanly under AddressSanitizer.

## 0.6.34

- Prevent iterator invalidation:
  - Mark iterated collections as borrowed during `for` loop body type checking.
  - Mutating, reassigning, or appending to the iterated variable inside the loop body is rejected at compile time (`cannot assign to xs while shared`), preventing heap corruption and segfaults from COW backing invalidation.
- Channel data race elimination & trylock fast path:
  - Replaced spinlock fast path with `pthread_mutex_trylock` (POSIX) and `TryAcquireSRWLockExclusive` (Windows), using the same mutex as the condvar slow path.
  - Eliminates TSan data races where channel count/head/tail were accessed outside mutex synchronization, while keeping uncontended operations fast (chan50k benchmark improved by 14% to 1.21x Rust).
- Stack size safety & configurability:
  - Reverted default thread stack to 8MB, preventing stack smashing in deep execution paths (e.g., FayDB SQL execution).
  - Added `sched_set_stack_size(bytes)` runtime API for configurable stack sizing.
- Single-owner raw array use-after-move enforcement:
  - Compile-time tracking of `raw []T` bindings across function calls.
  - Passing a raw array to a function consumes the binding; subsequent reads are rejected at compile time with actionable diagnostic hints.
- Dead code elimination and struct retention fix (issue #59):
  - Fixed DCE reachability analysis so local variable identifiers do not pollute the function reachability queue, ensuring struct typedefs and return signatures are retained correctly for complex multi-package applications (e.g., FayDB).
- Nonblocking listener accept race fix (issue #58):
  - Linux `tcp_accept_nb` uses `accept4(SOCK_CLOEXEC)` without `SOCK_NONBLOCK`, eliminating the window where accepted sockets could inherit nonblocking state before fcntl configuration.
- Actor mailbox inspection & nonblocking send:
  - Added `actor_try_send(mailbox, msg)` returning 1 on success or 0 if full, enabling nonblocking backpressure handling without task suspension.
  - Added `actor_len(mailbox)` and `actor_cap(mailbox)` builtins for telemetry, load shedding, and supervision health checks.

## 0.6.33

- Fix contextual `raw` keyword (issue #57): `raw` is parsed contextually only in
  type position (`raw []T`), rather than being a hard reserved lexer keyword. Existing
  code using `raw` as a struct field name, function parameter, or local variable
  (e.g. `struct Stmt { raw: string }` or `fn raw(s: string)`) compiles cleanly
  without breaking existing codebases.
- Fix C backend struct/tuple move safety and padding initialization (issue #57):
  - Fix early move zeroing in multi-mention statements: when an identifier is used
    multiple times in the same statement (e.g. `QueryResult { rows: rows, total: len(rows) }`
    or `first: rows[0]`), prevent premature move zeroing (`memset(&rows, 0, ...)`) on
    the first reference. Eliminates null pointer dereference segfaults and corrupted
    zero values on query result paths.
  - Fix struct and tuple stack padding initialization: ensure unconditional `memset`
    of stack temporaries for struct literals and tuple expressions in C codegen,
    preventing uninitialized padding bytes from leaking across calls.
- Fix worker thread hang on nonblocking listener accept (issue #58):
  - In `runtime/mako_net.h`, explicitly clear `O_NONBLOCK` on accepted client fds
    in `mako_tcp_accept`, `mako_tcp_accept_nb`, and `mako_unix_accept`. On BSD, macOS,
    and Windows, `accept()` inherits socket flags from the listening socket; when the
    listener was configured nonblocking (e.g. via `io_poll2`), worker threads calling
    `tcp_read` immediately failed with `EAGAIN` / `EWOULDBLOCK`, causing hangs or
    dropped connections.
  - Added `EINTR` retry loops to `mako_tcp_read` and `mako_tcp_write`.
- Language features:
  - `if let`: single-arm Option/Result pattern matching (`if let Some(v) = opt { ... } else { ... }`),
    desugared before type checking; preserves Go-style if-with-init (`if let x = v; cond`).
  - Iterator combinators: `map`, `filter`, and `reduce` methods on slices `[]T` with
    inline loop codegen.
  - Variadic functions: `...T` in parameter position desugars to `[]T`.
  - Compile-time embed: `embed("file.txt")` and `embed_bytes("file.bin")` resolved at
    compile time, replaced with string or byte slice literals.
  - Conditional compilation: `#[cfg(os = "...")]` and `#[cfg(arch = "...")]` on functions.
  - Raw arrays (`raw []T`): non-COW single-owner arrays using plain `malloc` with zero
    atomic refcount overhead.

## 0.6.32

- Structured crew cancellation policies: first-class language support for `crew:all`,
  `crew:race`, `crew:any`, `crew:fail_fast`, and `crew(fail_fast=true)`. First task to
  complete in a race cancels remaining sibling tasks and joins all; fail-fast cancels
  immediately upon child error, guaranteeing 100% structured concurrency with zero orphan tasks.
- Deep developer tracing and execution tree (`MAKO_TRACE=tree`): hierarchical call tree
  with automatic nesting indentation, ANSI duration color-coding (green/yellow/red),
  source file and line mapping, and nanosecond/microsecond duration metrics.
- Google Chrome Trace / Perfetto export (`MAKO_TRACE_JSON=<path>`): timeline event
  export capturing complete event phases (`ph="X"`), monotonic timestamps, execution
  durations, thread IDs (`tid`), and process IDs (`pid`) for flamecharts in `chrome://tracing`
  and Perfetto UI (`ui.perfetto.dev`).
- Concurrency and channel tracing (`MAKO_TRACE_CHAN=1` / `MAKO_TRACE_CONCURRENCY=1`):
  real-time channel operation telemetry logging channel pointer addresses, sent/received
  payloads, and buffer fill level `(len/cap)`.
- Zero-allocation small channels: inline 4-slot ring buffer (`inline_buf[4]`) in `MakoChan`
  eliminates dynamic heap allocation for small and unbuffered rendezvous channels.
- Struct literal `memset` elision: codegen analyzes field completeness and completely
  elides redundant `memset(..., 0, ...)` overhead when all struct fields are explicitly initialized.
- Channel drop memory safety fix: `mako_native_chan_drop` delegates directly to
  `mako_chan_free`, correctly distinguishing inline buffers from heap buffers and
  preventing invalid interior pointer frees in native Cranelift channel drops.
- Zero-cost release contract: all developer tracing hooks compile down to `((void)0)`
  no-op macros under `-DNDEBUG`, ensuring zero runtime cost and zero binary bloat in production.
- Benchmark verification: beats or matches Rust across all standard performance kernels
  under strict 1.5× gate (`fib30x5` at 0.20×, `struct1m` at 0.92×, `slice100k` at 0.62×,
  `map50k` at 0.16×, `string20k` at 0.62×).

## 0.6.31

- Fix conditional loop exit ownership drop: `emit_loop_exit_cleanup` along `break`
  and `continue` branches no longer mutates or clears compiler tracking scopes
  (`own_drop_scopes`, `fn_env_scopes`, `share_scopes`). Preserves tracking for
  subsequent statements in the loop body so per-iteration temporaries (such as
  UDP receive buffers and string allocations) are freed on non-taken breaks (issue #56).
- Fix temporary string argument leaks in builtin calls: restore `scope_drop_safe`
  registration in `emit_str_arg` while disarming immediate-free drops in
  `MakoStrArray` `append`, `emit_str_array_lit`, `print`, and channel send-take
  operations (`chan_str_send_take`/`chan_str_try_send_take`) to eliminate double-free
  hazards (issue #55).
- Fix transient struct field extraction: register extracted owned struct fields
  for scope drop when evaluating transient struct expressions (e.g. `call().field`),
  preventing memory leaks when chaining field accesses or extracting owned fields
  (issue #55).
- Fix nested struct field array append reassign: `emit_assign_owned_value` routes
  through `emit_reassign_free`, releasing only the old slice backing buffer
  without double-freeing string elements that were moved into the newly grown slice
  during `append`.
- Disarm temporaries in binary string concat (`+` / `mako_str_concat_own`) and
  GraphQL query resolution (`graphql_schema_resolve`), preventing double-free
  when temporary values are both freed/reallocated immediately and tracked for scope drop.
- Zero-cost function tracing in release builds: `mako_trace_enter` and `mako_trace_exit`
  are no-ops under `NDEBUG` unless `MAKO_ENABLE_TRACE` is set, eliminating call-stack
  and TLS check overhead on hot paths and satisfying the 1.5× performance contract.
- Structured crew cancellation policies: support `crew:all`, `crew:race`, `crew:any`,
  and `crew:fail_fast` (or `crew(fail_fast=true)`), enabling declarative cancellation
  propagation when racing tasks or stopping on first failure.

## 0.6.30

- Escape every JSON control byte in shared runtime string serialization,
  including `#[derive(json)]` output and object keys. Tabs and carriage returns
  use `\t`/`\r`, other controls use JSON short escapes or `\u00xx`; UTF-8 is
  preserved (#54).
- Mako-level stack traces on panic: `mako_abort` prints function names and
  source locations instead of just "use lldb".
- Function tracing: `MAKO_TRACE=1 ./binary` prints entry/exit with source
  locations. Zero overhead when disabled.
- Generic `dbg()`: accepts any type (int, float, bool, string), prints
  `[dbg] file:line: name = value` to stderr, returns value unchanged.
- Debugger (DAP): codegen temporaries prefixed `__mako_` and filtered from
  the variables pane — only user variable names visible.
- Position-aware last-use move: owned locals (including strings) are moved
  instead of deep-copied when no further use exists after the current
  statement.
- Updated `llms.txt` and `llms-full.txt` with ownership model, debugging,
  key rules for generating correct Mako code, and common patterns.

## 0.6.29

- COW string array (`MakoStrArray`): clone is O(1) RC retain; `set` copies the
  backing buffer only when the refcount is shared, matching `[]int`/`[]struct`
  semantics.
- Register inline-call arg temps (`append`, `make`, etc.) for scope-exit free
  (issue #53). Immediate free was unsafe because append may return the same
  backing pointer.
- Fix scope-exit free for temps inside short-circuit `||`/`&&` bodies: push/pop
  a share scope so owned temps are freed before the if-block closes (issue #53).

## 0.6.27

- Nested `arr[i].field = append(arr[i].field, v)` dest-destroys the previous
  slice header. The append helpers leave the old backing for the caller;
  skipping dest-destroy leaked one full column/`xmin` copy per FayDB
  INSERT/DELETE (~63 MB/op on a 23.5K-row table, issue #53). Struct-array
  append no longer frees the old header (same contract as `[]string`/`[]int`).
  Coverage: `nested_indexed_field_append_destroys_old_array`,
  `nested_field_append_dest_destroy_test.mko`.
- Fix struct-return `transfer_own_on_return` double-disarming cloned locals in
  struct literal returns, leaking one RC per cloned field per return (issue #53
  ASan regression). Struct literal emission handles move/clone via
  `prepare_own_store_rhs`; `transfer_own_on_return` no longer recurses into
  struct literal fields.

## 0.6.26

- Fix ownership transfer when moving an owned field out of a call-result struct; prevents RC leaks in repeated `db = result.db` assignments.

## 0.6.25

- Top-level `[]struct` clone is an O(1) RC retain of the outer buffer, matching
  `[]int` and nested struct arrays. The previous deep copy of every element's
  owned fields made `ExecResult { db: db }` (FayDB `db_exec`) allocate a second
  copy of every table/column on each query — 100K rows went to ~24 GiB and the
  kernel OOM-killed pgwire (issue #51). Append still COWs when the buffer is
  shared. Coverage: `top_level_struct_array_clone_is_rc_retain`,
  `struct_array_clone_rc_test.mko`.
- `crew.kick(f(ch, …))` RC-clones channel handles (atomic retain, not a
  mailbox copy) into the task box. A raw pointer pack let the worker's
  by-value drop free the parent's `req_ch`. Maps/arrays are not cloned on
  spawn (not Send; a deep copy would be O(n)). Coverage:
  `kick_chan_retain_test.mko`.
- Assigning an owning struct (`db = result.db`, `*db = f(db)`) overwrites
  first and frees previous owned fields only when backing storage changed.
  Dest-destroy-before-assign used-after-free'd nested `[]Table` / `[]Index`
  strings when the replacement still aliased them (issue #51).
- Appending an indexed owning struct (`append(dst, src[i])`) clones the
  element's owned fields. A shallow header copy aliased `Index.name` with
  the source array, so `table.indexes = dst` then `db = f(db)` used-after-free'd
  those strings (issue #51, FayDB `exec_create_index`).
- Field-assign of an owning array (`db.tables = replace_table(db.tables, …)`)
  overwrites first and frees the previous array only when `.data` changed, so
  an in-place slot update that returns the same header is not freed out from
  under the replacement (issue #51, FayDB `exec_update`).
- Binding an indexed owning struct (`let mut table = db.tables[i]`) clones
  owned fields. A shallow header copy made `table.name = s` free the live
  array element's string (issue #51).
- Index assignment of owning values (`xs[i] = v`) dest-destroys the previous
  element's owned fields when backing storage changed, so replacing a struct
  or string slot no longer leaks the old allocation. Native `[]struct` stores
  drop the previous heap element when the pointer changes.
- Map overwrite (`m[k] = v`) dest-destroys the previous owning value when
  backing storage changed. Native `map[int]T` / `map[string]T` heap values
  drop the previous pointer when it changes.
- Storing a unique owning ident clones when the name is used again in the
  function and moves (zeroing the source) on last use, so `t.name = acc;
  t.name = acc` cannot use-after-free. Coverage:
  `owning_struct_exec_reassign_test.mko`.

## 0.6.23 - 2026-09-01 (concurrent handle lifetime safety)

- Native builds now require the compiler and installed runtime headers to come
  from the same release. If `mako_chan_*_clone` is reported as undeclared,
  update the installed runtime with `mako update --from .` (or reinstall the
  matching release); do not mix a newer compiler with an older runtime.

- Make int, string, and aggregate channel handles atomically reference-counted. Struct copies retain channel fields, final release uses acquire/release ordering, and retain-after-release/refcount overflow abort instead of wrapping. This prevents a returned or copied client/session struct from freeing a channel while another task is blocked in `recv` (issue #51).
- Fix native calls with bare nullary enum arguments (`classify(Point)`): fresh enum blocks are no longer mistaken for borrowed identifier lvalues and now drop exactly once after the call.

- Restore the v0.6.22 ownership/runtime safety implementation and fix C codegen
  pointer/value lowering for borrowed owning-struct parameters (issue #50).
  Whole-value assignment destroys the destination's previous owned fields once
  before writing through the borrow; array/map stores deep-clone owned fields
  once before taking ownership; opaque `void*` handles remain by-value.

## 0.6.22 - 2026-09-01 (owned field-move completeness)

- Borrow owning struct parameters on the C backend instead of cloning every
  owned field at each call (issue #46). Non-mut params always pass by pointer;
  mut params with four or more owned fields do the same and mutate in place
  on both C and native. Smaller mut structs keep clone-at-entry so `w = f(w)`
  stays value-semantic. Escaping a borrow (return, `Some`/`Ok`, append,
  struct-field store, if/match arm, tuple, functional update) clones owned
  fields so the new owner and the caller never share a destructor. Indexed
  mut args pass `*_get_ptr` so writes land in the array. Coverage:
  `owning_struct_param_borrow_test.mko`,
  `owning_struct_param_borrow_adversarial_test.mko`.
- Typecheck rejects passing the same place to a `mut` parameter and another
  argument of the same call (`f(h, h)`, `h.stamp(h)`, `f(h.inner, h)`,
  `f(xs[0], xs[0])`, generic `swap(h, h)`). Two non-mut borrows of the
  same value remain allowed. Compile-fail: `examples/bad/mut_alias_*.mko`.
- Kick boxing deep-clones every owned struct field (not just strings) and
  drops the worker copy after the callee returns, so the parent destructor
  stays disjoint. Native spawn packs the same clone and the trampoline drops
  it. Coverage: `TestKickStructCloneIndependent`.
- Kick of a void function compiles: the spawn helper calls then returns
  NULL instead of casting `void` to `int64_t`. Native trampolines emit a
  void call and return 0.
- Interface vtable wrappers pass `mut self` and pointer extra-args as
  pointers (not a dereferenced copy), so dyn `s.apply(xs[0])` mutates the
  array element. Native iface extra-args borrow large-mut lvalues.
- Typecheck rejects a second read of an owned field moved out of a unique
  owning struct local (call/method result or struct literal), including
  nested paths (`result.detail.label`).
- Move unique-owner fields instead of cloning on the C and native backends.
  Cloning those fields aliases the parent destructor.
- Move nested field paths and treat a nested struct moved out of a unique
  owner as a unique owner so further extracts do not clone.
- Clone enum-typed owned fields through `mako_enum_*_clone` only when a
  true alias must duplicate payload storage.
- Negative tests: `examples/bad/own_field_after_move.mko`,
  `examples/bad/own_nested_field_after_move.mko`,
  `examples/bad/own_struct_lit_field_after_move.mko`.
- Destroy previous owned struct fields on `db = result.db` so function-return
  field extraction cannot leak the old Database (issue #49).
- Coverage: `exec_result_field_move_test.mko` (reassign, partial extract,
  nested field assign, many queries), compile-fail `own_field_after_assign`
  / `own_related_field_after_move`, native IR move-without-clone.

## 0.6.21 - 2026-09-01 (owned field moves)

- Move owned fields out of fresh call-returned local structs without cloning,
  zeroing the source field so parent and destination destructors remain
  disjoint while ordinary struct locals keep value semantics.
- Discover owned fields recursively through nested structs for clone and drop.
- Add a Linux LeakSanitizer gate for return-struct field extraction.

## 0.6.20 - 2026-09-01 (aggregate channel ownership)

- Deep-clone owned fields when boxing aggregate channel payloads so sender and
  receiver destructors never free the same allocation.
- Recursively clean the cloned payload when normal, timeout, or try-send fails
  before the channel accepts ownership.

## 0.6.19 - 2026-09-01 (owned struct-local destruction)

- Emit scope-exit destructors for fresh struct locals containing owned fields,
  including structs returned from calls.
- Destroy the previous owned fields before whole-struct reassignment, closing
  repeated-update leaks without freeing indexed borrowed structs.
- Validate nested clone, mutation, return, reassignment, and discard paths with
  Linux AddressSanitizer and LeakSanitizer.

## 0.6.18 - 2026-09-01 (append ownership transfer)

- Treat struct/enum array append as a consuming ownership boundary for
  identifier elements; fresh temporaries transfer directly.
- Clone existing element fields only during COW detach, eliminating insertion
  leaks without restoring source-alias use-after-free.

## 0.6.17 - 2026-09-01 (owned temporary transfer)

- Move fresh owned values into struct-literal fields and clone only borrowed
  aliases, eliminating discarded bag payload leaks without reintroducing UAFs.
- Validate the transfer boundary with the Ubuntu discarded-bag LeakSanitizer
  gate and the struct-slice AddressSanitizer fixtures.

## 0.6.16 - 2026-09-01 (recursive ownership hardening)

- Give top-level struct slices independent outer buffers and clone each owned
  element field, then recursively destroy fields exactly once on final release.
- Retain mutable owning parameters for their function scope so borrowed buffers
  cannot be reclaimed while caller aliases remain live.
- Add deep clone helpers for every built-in map shape, including owned string
  keys and values.
- Make shared `StrBuilder` lifetime atomic; `finish` copies when aliases exist
  and steals the buffer only for the unique owner.
- Keep the Ubuntu LeakSanitizer regression gate for nested struct clone/drop
  cycles, in addition to the full AddressSanitizer corpus.

## 0.6.15 - 2026-08-31 (top-level struct-array cleanup)

- Apply the O(1) COW retain and final-owner recursive element destruction rules
  to top-level generated struct arrays as well as nested array helpers.
- Add a mandatory Ubuntu LeakSanitizer gate for repeated nested struct-array
  clone/drop cycles.

## 0.6.14 - 2026-08-31 (nested struct-array ownership)

- Make nested struct-array clones retain their copy-on-write backing buffer
  instead of recursively allocating copies at function boundaries.
- On the final release, recursively destroy owned fields in every struct element
  before freeing the backing buffer.
- Document the clone/free symmetry, last-owner rule, and remaining balanced RC
  cost for read-only by-value struct parameters.

## 0.6.13 - 2026-08-31 (LLVM error propagation ABI)

- Split error-tracing bridges by backend ABI: Cranelift/native keeps pointer
  string headers while LLVM passes strings as two-field values.
- Propagate from an owned clone so result-field replacement drops the original
  value exactly once; allocation failure aborts instead of creating an alias.

## 0.6.12 - 2026-08-31 (LLVM error propagation ownership)

- Fixed the native error-tracing bridge so LLVM result-field replacement borrows
  the original field and propagates from an owned clone. The field store now
  remains the sole owner responsible for dropping the replaced value.

## 0.6.11 - 2026-08-31 (LLVM trace predicate normalization)

- Normalize the native runtime's integer trace predicate through `!= 0` before
  branching, producing the LLVM-required `i1` condition while preserving the
  Cranelift behavior.

## 0.6.10 - 2026-08-31 (LLVM traced-result ownership)

- Branch before replacing a native/LLVM `Result` error field: plain errors keep
  their original header, while explicitly traced errors alone receive a new
  propagation frame. This prevents LLVM self-assignment from invalidating the
  error string and fixes the `examples/result.mko` CI crash.

## 0.6.9 - 2026-08-31 (string ownership safety rollback)

- Restore allocator-matched string ownership: owned strings use `malloc`/`free`,
  while borrowed and static strings are never passed to the owning destructor.
- Remove the unsafe pre-pointer allocation-marker probe, which could read outside
  an object for literals, borrowed buffers, foreign strings, or page-boundary data.
- Retain conservative whole-struct cloning for mutable value parameters after the
  attempted field-level optimization proved capable of memory corruption.
- Preserve exact file/line/column data in tooling lexer and parser diagnostics.
- Add automatic file:line trace frames when `?` propagates explicitly traced
  `Result` errors, consistently across the C and native backends; plain error
  strings remain byte-for-byte unchanged.
- Make tracing allocation fallbacks independently owned, preventing aliasing,
  double-free, and use-after-free under allocation failure.
- Fix issues #44/#45: attach the enclosing source statement to previously
  spanless type errors and deterministically allow zero-cost `bool`-to-`int`
  widening at function-call boundaries (including FayDB predicate flags).

## 0.6.8 - 2026-08-30 (interface type hardening + consolidation plan)

- Require interface implementations to match every declared non-receiver
  parameter and return type.
- Add an adversarial negative fixture and claims-gate coverage for interface
  signature mismatches.
- Publish the v0.7 consolidation plan for ownership, concurrency, Unicode,
  runtime, performance, CI, and external-review hardening.

## 0.6.7 - 2026-08-30 (consuming View detach portability)

- Preserve consuming slice-View detach (`v = append(v, x)`) while keeping the
  base frozen for every non-consuming mutation, move, reassign, or alias.
- Make refcount fault probes request portable POSIX/GNU declarations under
strict C11 CI builds.

## 0.6.6 - 2026-08-30 (normative slice safety)

- Made the slice aliasing contract normative: slices and Views are non-Send,
  Views are NLL borrows, and refcount uniqueness never authorizes
  concurrent mutation.
- Hardened slice backing refcounts against overflow, underflow, and retaining a
  released allocation; invalid transitions now abort instead of wrapping.

**Next:** v0.6.23 → v0.7 consolidation — no new features. Freeze COW spec,
property-based ownership testing, channel model-check, Unicode conformance
suites, C runtime modularization, application benchmarks, CI automation,
external review. See [docs/CONSOLIDATION.md](docs/CONSOLIDATION.md).

## 0.6.5 - 2026-08-30 (PQC + error tracing + JSON + Unicode 17)

### ML-DSA post-quantum signatures (FIPS 204)

- Added `mldsa44_keygen`, `mldsa65_keygen`, `mldsa87_keygen` for all three
  NIST security levels, wrapping OpenSSL 3.5+'s native ML-DSA via the EVP API.
- Added `mldsa_sign` / `mldsa_verify` for post-quantum digital signatures.
- Added `mldsa_public_key` extraction and `mldsa_algorithm_name` inspection.
- Added `mldsa_self_signed_cert` for X.509 certificates with ML-DSA signatures
  and `mldsa_verify_cert` for certificate chain verification.
- Added `mako_tls_server_pqc` / `mako_tls_enable_pqc` for TLS 1.3 with ML-DSA
  signature schemes (MLDSA44/65/87).
- Graceful compile-time stubs for OpenSSL < 3.5; `pqc_available()` runtime probe.
- New file: `runtime/mako_pqc.h`. 11 adversarial tests in `mldsa_pqc_test.mko`.

### Error tracing

- Added `error_trace(msg)` and `error_wrap_trace(err, context)` builtins that
  automatically embed source file:line in error strings via codegen injection.
- Added `error_message`, `error_cause`, `error_chain` for extracting and
  formatting error context chains with source locations.
- Wire format uses `\x01`/`\x02` delimiters invisible to normal string ops;
  `error_chain` renders `"context: message [file.mko:42 → caller.mko:10]"`.
- New file: `runtime/mako_errtrace.h`. 5 tests in `error_trace_test.mko`.
- Added native-runtime bridges for trace construction and inspection; native
  traces retain the chain using a backend marker while C emits exact call-site
  file and line metadata.

### UUID expansion (RFC 9562)

- Added `uuid_v1` (time + random node, RFC 4122).
- Added `uuid_v6` (reordered time for natural sort order, RFC 9562).
- Added `uuid_v8` (custom/experimental 122-bit data, RFC 9562).
- Added `uuid_timestamp` to extract 60-bit timestamps from v1/v6 UUIDs.
- 7 tests in `uuid_v1v6v8_test.mko` including sort-order and cross-version.
- Fixed native `uuid_cmp` to return true three-way ordering instead of treating
  every unequal UUID as greater.

### JSON marshalling

- Extended `#[derive(json)]` to support `float`, `bool`, and nested struct
  fields (previously only `string` and `int`).
- Added `json_f` (float field), `json_b` (bool field) emitters.
- Added `json_get_float`, `json_get_bool` extractors.
- Fixed use-after-free in `json_get_float`/`json_get_bool` (`strlen` after
  `free` on the pattern buffer).
- 5 tests in `json_marshal_test.mko`.
- Added native-runtime parity for float and bool JSON emitters/extractors.

### Unicode 17

- **Unicode 17 identifiers:** the lexer now accepts any Unicode XID_Start /
  XID_Continue scalar in identifiers (`let π = 3.14`, `let 变量 = 1`).
  Emoji and digit-leading names are still rejected per UAX #31.
- **Unicode 17 normalization:** added `unicode_nfc`, `unicode_nfd`,
  `unicode_nfkc`, `unicode_nfkd` builtins and `std/unicode` wrappers
  (`nfc`, `nfd`, `nfkc`, `nfkd`).
- Upgraded `unicode_is_letter`, `unicode_is_digit`, `unicode_is_space`,
  `unicode_is_punct`, `unicode_is_symbol`, `unicode_is_control` to use the
  full Unicode 17 UCD tables when available, falling back to the legacy
  regex-derived ranges.
- Fixed `mako_unicode17.h` not being included in the default (non-lean)
  header set, which caused C test-backend builds to fail with undeclared
  normalization functions.
- Added native-runtime parity for all four normalization forms and ML-DSA.

### C backend

- Fixed C test-backend method lowering for string and aggregate channels so
  `try_send` and `send_timeout` call the matching typed runtime helpers instead
  of passing `MakoString` or boxed values to the integer-channel API (#43).
- Added `mako_chan_str_send_timeout` and `mako_chan_str_recv_timeout` runtime
  functions for string-channel timeout operations.
- Verified FayDB's `TestTransactionWalCommitOnly` through `mako test --backend c`.

## 0.6.3 - 2026-08-30 (C backend ownership)

- Fixed C-backend copy-on-write slice detachment to preserve existing capacity
  when backing storage is shared, preventing exponential capacity growth and
  `rc_alloc` OOMs when slices round-trip through returned aggregates and nested
  struct fields (#42).

- Fixed C-backend range loops to release owned body temporaries at the end of
  every iteration, preventing unbounded memory growth and `rc_alloc` OOMs in
  durable string, channel, map, and iterator workloads (#42).
- Fixed unbuffered channel rendezvous deadlocks by waking both free-slot and
  handoff-acknowledgement sender waiters after a receive; buffered channels
  retain one-peer signaling.
- Hardened allocation provenance: owned strings consistently use plain
  `malloc`/`free`, while only slice backings use refcount headers. Removed the
  out-of-bounds allocation-tag probe and rejected a partial string-RC migration.
- Pinned sanitizer sweeps to the checkout runtime and the instrumentable C
  backend so installed runtimes cannot produce misleading audit results.
- Made memory-safety gates ignore ambient `MAKO_RUNTIME` overrides so compiler
  and runtime headers always come from the same checkout under review.
- Pinned performance gates to the checkout runtime for the same compiler/header
  consistency, preventing stale installations from invalidating benchmarks.
- Fixed the native benchmark gate on macOS Bash 3.2 when no optional Cargo
  feature arguments are selected under `set -u`.
- Fixed sanitizer C-backend linkage for `kick` stubs by emitting a unique
  translation-unit-local anti-folding marker for each generated stub.
- Made default integer wrap semantics defined in C codegen for arithmetic,
  division edge cases, and masked shifts instead of relying on signed C UB.

## 0.6.2 - 2026-08-28 (copy-on-write slice ownership)

- Changed heap-backed int, byte, string, float, bool, and generated slices to
  atomic refcounted backing storage so clones are O(1).
- Added copy-on-write append behavior for shared slices, preserving value
  semantics without repeated deep copies in collection-heavy loops.
- Updated C and native ownership lowering to retain and release shared slice
  storage consistently across calls, returns, struct fields, and generated
  array helpers.
- Added adversarial refcount and copy-on-write coverage for aliasing,
  reassignment, function boundaries, struct fields, and clone storms.
- Fixed allocator and ownership mismatches between refcounted and plain or
  pool-backed slice storage, including generated struct helpers.
- Fixed native call and return ownership for nested slice temporaries and
  cleanup of discarded struct values containing slices.
- Kept atomic refcount operations distinct under native code folding and
  validated the release with ASan/LSan, TSan, UBSan, native differential
  tests, memory-safety gates, and long-running RSS soaks.

## 0.6.1 - 2026-08-27 (native LLM bridge hardening)

- Added parser/type/codegen plumbing for `prove` function contracts. Contract
  clauses must type-check as `bool`; C output emits entry assertions for them.
- Added pipe-forward expression sugar: `value |> f(args)` parses as
  `f(value, args)`.
- Added `live fn` parsing/AST propagation for future hot-reload lowering. This
  is accepted syntax, but runtime hot-swap semantics are not complete yet.
- Fixed `std/grpc` wrappers to match the checked builtin signatures for message
  limit checks and unary request construction.

- Fixed C backend forward declarations for generated struct/enum slice helpers
  so imported routes, nested struct slices, and map fields compile under clang,
  GCC, ASan, and UBSan.
- Fixed tooling smoke checks to match the `makori version makoriX.Y.Z` release
  line.
- Fixed Windows native direct-link runtime support for generated libc imports
  plus mkdir, remove-file, and environment-set builtins used by tooling-quality
  smoke tests.
- Fixed native linker diagnostics to include both stdout and stderr so Windows
  link failures expose the unresolved symbol instead of only the warning stream.
- Fixed Windows native links for fixed-point helpers by avoiding compiler-rt
  `__int128` division helper imports on that target.
- Wired the missing hosted LLM builtins into the native backend bridge so
  `llm_ask`, `llm_chat`, `llm_chat_stream`, `llm_embeddings`, and
  `llm_https_post` are no longer C-backend-only surfaces.
- Hardened the native/C LLM string bridge ownership boundary so returned strings
  are transferred through the same checked `MakoNativeString` path as the rest
  of the native builtin surface.
- Removed the recovered Windows quarantine for
  `examples/testing/deterministic_sim_test.mko`; Windows CI now fails if that
  fixture regresses again.
- Fixed Linux native linking by dropping the GNU-ld-incompatible `--no-icf`
  flag while keeping per-kick anti-ICF markers in generated native stubs.
- Added Windows pthread-attribute shims used by strict cross/native builds.
- Fixed official installer manifest version parsing for the `makoriX.Y.Z`
  version line so `makori doctor` accepts fresh installs.
- Kept release gates strict: performance contract, sanitizer sweep,
  memory-safety gate, native platform suites, product claims, and CI honesty are
  hard CI checks before the release tag moves.

## 0.5.15 - 2026-08-26 (tooling polish)

### Tooling

- Added `makori fmt --check` as a failing formatter gate for CI and editors.
- Made `makori lint` fail clearly when a target contains no `.mko` sources.
- Hardened `makori doctor` to validate native runtime support sources and parse
  install manifests as structured JSON with version, binary, runtime, and stdlib
  fields.
- Fixed semantic type errors, including equality mismatch diagnostics from
  issue #39, so human and JSON check output include source line/column when the
  typechecker can infer the offending expression.
- Tightened the integer channel hot path by avoiding unnecessary global select
  notifications, modulo ring advancement, and repeated global peak-depth CAS
  after the local high-water mark is known.

- Integer channels now avoid condition-variable syscalls when no peer is
  blocked and wake one peer per enqueue/dequeue; close still wakes all waiters.

- Added adversarial channel wakeup regression coverage for uncontended traffic,
  blocked senders/receivers, multi-waiter progress, rendezvous, and close.
- Fixed native Cranelift lowering when a kicked function returns a boolean whose
  runtime ABI value is already widened to 64 bits.
- Made C-runtime task/channel telemetry pay-for-use: codegen retains exact atomic
  counters for programs using runtime stats and removes their CPU cost otherwise.
- Restored recognized release-native Fibonacci and generated slice-reduction CPU
  fast paths that shared-IR-first selection had accidentally bypassed.
- Fixed a platform-independent string-slice COW double-free: detached backings
  now clone element buffers while the caller retains ownership of the old header.
- Fixed nested indexed-field append lowering so in-capacity append results are
  not freed before being stored back into their destination field.

### Packaging

- Updated official install manifests to split plain `version` from full
  `versionLine` and include the installed binary path.
- Added `share/mako/package-metadata.json` to release archives so packaged
  builds report the same product facts as installed builds.
- Kept official shell and PowerShell installer output plain and consistent.

### Networking

- Added POSIX path-based Unix-domain stream sockets: `unix_listen`,
  `unix_accept`, `unix_connect`, and `unix_unlink`.
- Added adversarial Unix socket path tests for empty/oversized paths, stale path
  refusal, failed connect, invalid fd operations, and explicit cleanup.

## 0.5.14 — 2026-08-25 (stdlib safety completion)

### Safety

- Added package-local safety evidence for every `checked-native` stdlib package
  in the 144-file matrix.
- Made unsafe-boundary stdlib packages explicitly excluded from default-safe
  claims until they are hardened into checked wrappers.
- Tightened `scripts/stdlib-safety-audit.sh` so releases fail if checked-native
  packages lack package-local evidence or unsafe-boundary rows lack explicit
  default-safe exclusions.

### Testing

- Added `examples/testing/stdlib_package_local_safety_test.mko` as the
  machine-checked package-local evidence fixture.
- The stdlib safety audit now reports package-local evidence alongside matrix,
  contract-family, and lifecycle fixture coverage.
- Split Windows full-suite quarantine into deterministic and explicitly flaky
  lists after CI proved three recovered entries still fail on another runner.

## 0.5.13 — 2026-08-25 (performance contract)

### Performance

- Added `benchmarks/performance-contract.json` as the release source of truth
  for workload-specific speed budgets.
- Extended the Rust comparison microbench from fib/slice/map to include
  stack-struct field access, string conversion/concat/length, and bounded
  channel send/recv.
- Added `scripts/performance-contract.sh`, which enforces the strict
  faster-than-Rust workloads and parser hot-path budgets in one CI gate.
- Kept channel send/recv honest as a regression-only budget: it is measured
  against Rust but is not claimed faster than Rust until the channel runtime is
  tightened.

### CI

- Replaced the strict bench job with the performance-contract gate so CI checks
  runtime ratios and parser budget metadata together.
- Made missing `rustc` a hard failure for `scripts/bench-gate.sh`; the Rust
  comparison can no longer silently skip.

## 0.5.12 — 2026-08-24 (flake and CI honesty)

### CI

- Removed workflow-level `continue-on-error` soft failure paths from the main CI workflow.
- Added a hard CI honesty policy job that rejects future `continue-on-error` usage and verifies quarantine plumbing.
- Replaced the Windows warning-only full suite with an explicit quarantine gate: known platform failures live in `ci/windows-quarantine.txt`, unknown failures fail CI, and recovered quarantines fail until removed.
- Seeded the Windows quarantine with the current 20 platform failures from CI.
- Made Windows LLVM/clang setup fail honestly when clang cannot be installed or found.

### Testing

- Added `scripts/windows-quarantine-gate.sh --self-test` so quarantine parsing is tested locally without a Windows runner.
- Kept environmental smoke tests separate from hard gates; optional external dependency skips must stay explicit diagnostics, not green evidence.

### 0.5.11 CI follow-up

- 0.5.11 CI follow-up: native `fn(int)->bool` callback dispatch now reads the
  Cranelift 8-bit bool return ABI, fixing the Ubuntu native
  `strings.fields_fn` parity failure.
- 0.5.11 CI follow-up: Unix test fixtures now run in their own process group so
  timed-out/orphaned descendants cannot hold captured stdout/stderr pipes open.

## 0.5.11 — 2026-08-23 (native backend hardening)

### Backend policy

- Removed the remaining implicit native-to-C mode fallback: unsupported
  native/LLVM modes now hard-error everywhere and point users at explicit
  `--backend c`.
- Added Rust policy tests covering native `--emit-c`, `--target wasm32-wasip1`,
  `--static-link`, and `--sanitize thread` refusal, while keeping native
  `--sanitize address|leak` on the direct backend.

### CI

- Promoted the Linux/macOS native backend full `examples/testing` suite from a
  warning-only CI step to a hard gate.
- Added focused native/C regression coverage for `strings.fields_fn` callback
  splitting across ASCII and UTF-8 input.
- Pinned CI stdlib resolution to the checked-out `std/` tree so native/C gates
  cannot accidentally run a new compiler against stale installed stdlib files.

### Verification

- Full native backend suite passed locally: `421 passed, 0 failed`.
- Fixed the Linux native full-suite failure where `strings.fields_fn` could
  return an empty result under the native backend.
- Normalized `strings.fields_fn` predicate results through a typed bool local so
  native callback ABI differences cannot corrupt separator detection.
- Hardened native first-class `fn(int)->bool` condition calls so Linux ABI
  high bits cannot make a false callback result read as true.
- C remains the oracle backend, but the compiler no longer silently swaps a
  direct backend request to C.

## 0.5.10 — 2026-08-23 (package-local malformed codec coverage)

### Runtime

- Hardened `base64_decode` on C and native runtime paths so malformed input,
  invalid characters, impossible padding, and partial groups fail closed instead
  of skipping bad bytes and returning garbage.

### Testing

- Added `stdlib_codec_malformed_test.mko` with package-local malformed-input
  coverage for archive, image, binary codec, mail, XML, GraphQL, and gRPC
  surfaces.
- Strengthened `scripts/stdlib-safety-audit.sh` so the codec/parser safety
  family requires the new package-local malformed-input fixture.

### Verification

- `stdlib_codec_malformed_test.mko` passed on default and C backends.
- Full memory-safety, examples, claims, and strict Rust speed gates remain
  mandatory for the 0.5.10 tag.

## 0.5.9 — 2026-08-22 (stdlib safety contracts)

### Tooling

- Strengthened `scripts/stdlib-safety-audit.sh` so every `checked-native` and
  `unsafe-boundary` stdlib matrix row must classify into exactly one enforced
  safety contract family.
- Added fixture-marker checks for the three contract families:
  `codec-parser`, `crypto-secret`, and `handle-lifecycle`.
- The audit now reports contract-family coverage alongside stdlib file and tier
  counts.
- Fixed `scripts/long-run-soak.sh` to measure RSS stability after the warmup
  sample, matching the documented years-up gate and avoiding cold-start baseline
  noise.

### Documentation

- Added [STDLIB_SAFETY_CONTRACTS.md](docs/STDLIB_SAFETY_CONTRACTS.md), the
  release contract for parser/codec, crypto/secret, and handle/lifecycle
  native-backed stdlib surfaces.
- Updated release/status/roadmap/version docs for the 0.5.9 safety-contract
  release train.

### Verification

- `stdlib-safety-audit.sh` passed with 144 std files covered, 102
  checked-native rows, 38 safe rows, 4 unsafe-boundary rows, and 3 enforced
  contract families.
- This release keeps the 0.5.8 memory-safety and faster-than-Rust gates as
  mandatory release checks.

## 0.5.8 — 2026-08-22 (memory safety, claims CI, faster-than-Rust gates)

### Tooling

- Added `makori lint --security`, which fails on known insecure helper calls
  unless the exact line explicitly opts in with `// mako: allow-insecure`.
- Hardened HTTP client DNS/connect against sanitizer-visible unaligned
  `gethostbyname` address loads by using `getaddrinfo`.
- Fixed native IR ownership for mutable slice/string parameters so cloned
  by-value headers are dropped by the callee instead of leaking.
- Added `scripts/stdlib-safety-audit.sh` and wired it into claims and
  memory-safety gates so stdlib safety coverage cannot drift from the checked-in
  package matrix.
- Fixed the release object-cache claim check to pin the C backend and keep
  default `-O3 -flto` distinct from `MAKO_NO_LTO=1`.
- Made Zig cross-artifact checks use writable local and global cache directories
  under the gate temp root.

### Documentation

- Added the stdlib memory-safety gate: Mako parity means safe capability
  coverage in Makori's own syntax, not cloning Go/Rust unsafe surfaces.
- Added a package-by-package stdlib safety matrix covering every checked-in
  `std/**/*.mko` file.
- Documented the secure-default footgun prevention policy: insecure helpers
  must be loud, opt-in, and paired with verified alternatives.

### Bug fixes

- Made `makori test` run graphics tests headless by default and fixed native
  task-return lowering for string-backed `Uuid` values.
- Fixed native backend mutable slice argument lowering by passing borrowed
  non-owning headers for named mutable slice locals, preventing caller/callee
  double-drop while preserving mutations to caller backing storage.
- Made restricted loopback/socket fixtures soft-skip when sandbox setup denies
  bind/connect, while preserving hard assertions once a socket is live.
- Stopped Linux cross builds from pulling host X11 link flags into musl targets.

### Verification

- `claims-gate.sh` passed, including full examples, cross artifacts, identity
  lint, and strict speed gate.
- `memory-safety-gate.sh` passed: no GC path, ASan contract fixture, slice RSS
  soak, and long-run ownership/RSS soak.
- Strict speed gate versus Rust passed: fib `0.20x`, slice `0.38x`, map `0.16x`
  Mako/Rust on the 2026-08-22 local run.

## 0.5.7 — 2026-08-18 (stdlib expansion, string ops, Go parity push)

### Compiler

- **`str_slice(s, start, end)` builtin** — substring extraction, both backends.
- **String comparison operators** — `<`, `>`, `<=`, `>=` via strcmp.
- **`str_compare(a, b)` builtin** — returns -1/0/1.

### Standard library (wave 3 — remaining memory-safe surface)

- **New packs:** `crypto/rand` (CSPRNG over `random_bytes`), `crypto/hkdf`
  (RFC 5869 SHA-256 C), `crypto/pbkdf2` (HMAC-SHA256 C), `testing/quick`
  (seeded property checks; predicates return `int` 1/0 — native cannot
  lower `fn(...) -> bool` callbacks), `testing/fstest` (in-memory MapFS;
  empty names rejected), `testing/slogtest`, `image` (Point / half-open
  Rectangle), `regexp/syntax` (literal/meta + `quote`),
  `net/http/httptrace` (event log).
- **Filled:** `context.with_value` / `value` (string-pair chain; later
  key shadows; packed `key\\tval\\n` so it persists across backends),
  `math/rand.shuffle` / `perm`, `time.load_location` / `in_named` /
  `location_known` (fixed-offset table, not IANA tzdb).
- **Tests:** `stdlib_parity_wave3_test` (C + native) — HKDF RFC 5869 A.1,
  EST = −18000, perm is a permutation of `0..n-1`, context shadow,
  image half-open bounds, fstest overwrite/empty name.
- **stdlib-gate:** 144 package files type-check.

### Standard library (gap close — memory-safe, low-latency)

Closed the remaining application-stdlib gaps that can stay memory-safe.
Compress/hash hot paths are C (zlib/flate/LZW/SHA3/MD5). No `unsafe`,
`weak`, `go/*`, or `debug/*` binary parsers.

- **compress:** `flate` (raw DEFLATE), `zlib` (RFC 1950), `lzw` (9–12 bit),
  `bzip2` (optional libbz2).
- **crypto:** `md5`, `sha3` (SHA3-256), `subtle` (constant-time eq),
  `ecdsa` (ES256), `rsa` (RS256 verify + DigestInfo).
- **Also:** `math/big.Rat`, `hash/crc64`, `hash/maphash`, `expvar`,
  `unique`, `iter`, `image/color`, `image/draw`, `net/textproto`,
  `net/rpc` (JSON-RPC 2.0), `net/http/cookiejar`, `net/http/httputil`,
  `testing/iotest`, `encoding/asn1` (DER integers), `log/syslog` (PRI lines).
- **Tests:** `stdlib_parity_gap_test`, `stdlib_parity_adversarial_test` (C + native).
- **Adversarial fixes:** CRC-64 moved to C (Mako `uint64` `>>` is arithmetic on
  the sign bit, so a bit-by-bit CRC in Makori cannot match Go). Cookie jar
  refuses single-label hosts (`com` no longer matches `ex.com`). JSON-RPC
  escapes `"` / `\` in method/message. `rsa.can_sign()` is 0 (verify only).
  `unique` documents content-set, not pointer identity. ASN.1 uses `[]byte`
  so 0x80–0xFF are not UTF-8. LZW no longer inserts a prefix-`-1` entry for
  the first byte.

### Standard library (Go-equivalent wave)

Mako-shaped equivalents of the Go standard library — snake_case, no
panic-on-OOB, `Result` instead of nil. Not a syntax clone.

- **New packs:** `cmp`, `math/bits`, `math/cmplx`, `math/big`,
  `unicode/utf16`, `encoding/ascii85`, `encoding/pem`,
  `mime/quotedprintable`, `hash/crc32`, `hash/adler32`, `hash/fnv`,
  `text/tabwriter`, `text/scanner`, `io/fs`, `os/env`, `os/user`,
  `net/netip`, `index/suffixarray`.
- **Filled gaps:** `strings` (cut/split_n/fields_fn/quote-adjacent
  search), `bytes` ([]byte index/compare/clone), `slices`
  (binary_search/compact/insert/delete), `path`/`filepath` (glob
  `matches`, rel/abs/volume), `io` (Limit/Section/copy_n), `os`
  (expand_env/lookup/uid/home), `strconv` (quote/unquote), `time`
  (`parse_duration`), `bufio.scan_lines`, `sync.once`, `net`
  host/port, `maps.has_key`/`remove`, `sort.search_*`.
- **Tests:** `stdlib_parity_core_test`, `stdlib_parity_packs_test`,
  `stdlib_parity_io_test`, `stdlib_parity_os_test`,
  `stdlib_parity_net_test`, `stdlib_parity_time_sync_test`.
- **Out of scope on purpose:** `unsafe`, `go/*` toolchain, `debug/*`
  binary formats, `weak` (GC), `compress/{flate,zlib,bzip2,lzw}`
  (need codecs), public-key `crypto/{rsa,ecdsa}` product surface.

## 0.5.6 — 2026-08-17 (native backend ownership fix)

### Bug fixes

- **fix: native backend double-free on heap arguments to user functions.**
  Strings, slices, and maps passed to user-defined functions were shared by
  raw pointer between caller and callee. If the callee consumed the argument
  (e.g. via `strings_copy` or `append`), the caller's local became dangling
  and was freed again at scope exit — causing SIGSEGV or heap corruption in
  large programs. The caller now clones borrowed heap arguments before
  passing, and the callee owns its parameters (matching C backend
  pass-by-value semantics).

## 0.5.5 — 2026-08-16 (CI fixes, OpaqueHandle, backend regressions)

### Bug fixes

- **fix: C backend MakoString/MakoIntArray type mismatch (#34).** Reserved names
  like `bind`/`read`/`index` now preserve correct type metadata in the C backend.
- **fix: CMap composite-key stack-use-after-return.** `cmap_concat2`/`concat3i`
  used a stack buffer that went out of scope — always malloc now (ASan verified).
- **fix: TLS reload cert mutex.** Used `pthread_mutex` (`mu`) instead of
  non-existent `rwmutex` (`ref_gate`) — fixes Linux CI compile error.
- **fix: stdlib gate.** `slices.fill` mut param, `os.exists` bool return,
  removed string ordering comparison in `sort`.

### New features

- **OpaqueHandle type (#35).** Opaque values can now be stored in maps and arrays.
- **Missing builtins (#36).** `base64url_encode/decode`, `jwt_sign_es256_header`,
  `jwt_sign_custom`, CMap composite-key helpers, `nb_udp_bind_reuseport_addr`,
  `tls_server_pool_*` aliases.

## 0.5.4 — 2026-08-15 (stdlib expansion, TLS server pool, self-contained macOS)

### New features

- **TLS server handle pool** — `tls_srv_pool_accept/send/recv/fd/close` API
  returning int handles for server-side TLS connections. 1024-slot ABA-safe
  table with inflight I/O tracking. Eliminates need for extern "C" bridge
  code when multiplexing TLS connections (#33).
- **CMap composite-key helpers** — `cmap_has2/get2/del2`, `cmap_has3i/get3i/del3i`,
  `cmap_set_int/get_int`. Zero-allocation stack-buffer key construction for
  high-throughput concurrent map lookups (#33).
- **UDP SO_REUSEPORT** — `udp_bind_reuseport(port)` and
  `udp_bind_reuseport_addr(ip, port)` for multi-worker kernel-distributed
  UDP ingress (#33).
- **TLS cert hot-reload** — `tls_reload_cert(srv, cert, key)` for Let's Encrypt
  rotation without restart (#33).
- **Complete math stdlib** — 40+ functions: trig (sin/cos/tan/asin/acos/atan/atan2),
  logs (log/log2/log10/exp), rounding (round/trunc/floor/ceil), classification
  (is_nan/is_inf/inf/nan), float min/max/clamp/fmod/hypot.
- **Expanded stdlib packages** — std/os (file I/O, env, process), std/sort,
  std/slices (reverse/unique/contains/copy/sum/min/max), std/collections
  (list/set/heap/queue/ring), std/maps.
- **Self-contained macOS release** — bundled LLD linker, no clang or Xcode needed.
- **`mako update`** — self-update from GitHub releases without source checkout.
- **base64url_encode/decode** — RFC 4648 §5 URL-safe base64.
- **Indirect call arity 4–8** — function pointers and closures support up to 8 args.
- **150+ built-in function registrations** — math, encoding, crypto, buffer,
  circuit breaker, rate limiter, consistent hash, debug, TLS, SIP, SMTP, etc.
- **28 new adversarial stdlib tests** — all ASan-verified.

### Bug fixes

- Struct clone/drop for all owned field types in Cranelift + LLVM backends (#32).
- C backend `mut` struct param deep-clone for all owned types.
- Chained index+field assignment (`w.routes[0].path = "x"`).

## 0.5.3 — 2026-08-14 (native backend completeness & memory safety)

### Bug fixes

- **fix: native backend SIGSEGV in struct clone/drop (#32).** `emit_struct_clone`
  and `emit_struct_drop` in both the Cranelift and LLVM backends were missing
  match arms for `StructSlice`, `PtrSlice` (3 sub-variants), `MapIPtr`, and
  `MapSPtr` field types. Owned aggregate fields inside structs fell through to
  bitwise-copy (clone) or no-op (drop), causing shared pointers and
  use-after-free when structs with `[]Struct` or pointer-map fields were passed
  by value. Also added missing `FloatSlice`/`ByteSlice`/`BoolSlice` arms to
  the LLVM backend.

- **fix: C backend `mut` struct param deep-clone.** Mutable struct parameters
  shared interior pointers (strings, slices) with the caller. Reassigning an
  owned field freed the caller's data. The codegen now deep-clones owned fields
  at function entry for `mut` struct params.

### New features

- **feat: chained index+field assignment.** `w.routes[0].path = "x"` now works.
  The parser accepts `Index` nodes as field-assign bases; the C codegen emits a
  bounds-checked `_get_ptr` accessor for in-place mutation of struct array
  elements. The native IR path already handled this via `StructFieldStore`.

- **feat: indirect call arity raised to 8.** Function-pointer and closure calls
  previously capped at 3 arguments; `fn_call4`–`fn_call8` runtime helpers and
  IR dispatch now support up to 8.

- **feat: 20+ missing built-in functions registered in native IR.**
  `str_trim_left`, `str_trim_right`, `format_pad`, `duration_us_as_ms`,
  `duration_days`, `duration_to_seconds`, `file_append`, `syscall_chmod`,
  `syscall_kill`, `syscall_symlink`, `syscall_setrlimit_nofile`, `btree_len`,
  `btree_get_all`, `btree_range_str`, `store_del`, and others — all with
  corresponding native bridge wrappers where needed.

### Real source-level debugger (DAP + lldb)

- **`mako dap` is now a real DAP adapter.** It speaks the Debug Adapter
  Protocol over stdio (Content-Length framing), builds the `.mko` program
  named in the `launch` request's `program` field (debug flags `-O0 -g`, C
  backend, output in `$TMPDIR/mako_dbg_<stem>_<pid>`), and proxies the
  session to a spawned `lldb-dap`. Stack frames and breakpoints resolve to
  `.mko` source via per-statement `#line` directives. A `program` that
  already points at a binary is used as-is; a failed build returns a DAP
  error. On disconnect the lldb-dap child and inferior are killed — no
  orphans. lldb-dap discovery: `$MAKO_LLDB_DAP`, then `xcrun -f lldb-dap`
  (macOS), then `lldb-dap` / `lldb-dap-21..16` on `PATH`.
- **New `mako debug [path] [-p member] [-- args]`**: builds with debug info
  and launches an interactive lldb session with the Mako data formatters
  preloaded. lldb discovery: `$MAKO_LLDB`, `xcrun -f lldb`, `lldb` on `PATH`.
- **lldb data formatters** (`editors/lldb/mako_formatters.py`): `MakoString`
  prints as a quoted UTF-8 string; `Mako*Array` / `MakoArr_*` print as
  `[e0, e1, ...]` (first 16 elements) with expandable synthetic children.
  Auto-loaded by `mako dap` and `mako debug` (override with
  `$MAKO_LLDB_FORMATTERS`); installed to
  `$PREFIX/share/mako/mako_formatters.py`.
- **VS Code direct integration**: the `mako-native` debug type now spawns
  `mako dap` itself via a `DebugAdapterDescriptorFactory` — no CodeLLDB or
  Microsoft C/C++ extension, no `preLaunchTask`. The `mako.debug.adapter`
  setting and `adapter` launch property are removed.
- **Debug-info fixes**: incremental C builds now emit `#line` directives and
  generate the macOS dSYM (explicit `dsymutil`); function prologues no longer
  steal user source lines in the line table.
- **Backend caveat**: source-level debugging requires the C backend — the
  default `native` (Cranelift) backend emits no DWARF line info. `mako dap`
  and `mako debug` force the C backend automatically; manual lldb users must
  build with `makori build --backend c`.
- **Breaking**: the old canned-response seed flags are gone — `mako dap
  --request`, `--stdio`, and `--max-messages` no longer exist; `mako dap`
  takes no flags.
- Tests: `scripts/test-dap.sh` (scripted DAP session via
  `scripts/dap_drive.py` against `examples/testing/debug_probe.mko`, skips
  cleanly without lldb-dap, includes a build-failure negative case); unit
  tests in `src/dap.rs`.

### Native-backend ownership fixes

- Moved-from heap locals are now nulled at branch-merge points
  (`null_moved_slots`) instead of eagerly at every ownership transfer. The
  eager null store (0.5.1, #30/#31) also killed bindings the language keeps
  live — a chan placed in a tuple crashed any later use of the chan
  (`pthread_mutex_lock` on a null handle), and plain `let b = a` string
  aliases read back as empty.
- Struct drop no longer frees `StrBuilder` fields: struct clone shares the
  builder pointer (shared handle, like chan), so a by-value method call such
  as `json.new_object().build()` double-freed it. Matches the C backend —
  the builder buffer is owned by explicit builder finish/free.
- Regression coverage: `examples/testing/struct_handle_fields_test.mko`.

## 0.5.2 — 2026-08-12

### Efficient map iteration

- **Auto-shrink on delete:** `MAKO_MAP_MAYBE_SHRINK` rehashes to a smaller
  table when tombstones outnumber live entries, keeping iteration O(len)
  instead of O(cap) after delete-heavy workloads. Applied to all 15 C
  runtime and 6 native runtime map delete functions.
- **Compact-before-iterate:** codegen emits tombstone compaction before
  `for k, v in range m` loops and `maps_keys`/`maps_values` helpers,
  eliminating sparse-table scans.
- New test: `map_iter_shrink_test`.

### Adversarial ownership test suite (ASan-verified)

Six new test files exercising 14 previously untested safety gaps:

- `adversarial_try_owned_struct_test`: `?` on `Result[OwnedStruct]`, `?` in
  loops, `?` after match move, `?` with live capturing closure.
- `adversarial_defer_try_test`: defer + `?` early return, defer + break,
  multiple defers LIFO order.
- `adversarial_nested_cfgdrop_test`: labeled break/continue with owned
  values, `?` inside nested match inside loop.
- `adversarial_nested_string_arr_test`: `[][]string` nested free under
  append + reassign churn.
- `adversarial_discard_bag_test`: `let _ = Result[OwnedStruct]`,
  `let _ = Option[[]string]` deep payload cleanup.
- `adversarial_own_alias_test`: multi-arm conditional reassign, alias-mut
  in loops.

All tests pass under ASan with zero leaks, use-after-free, or double-free.

---

## 0.5.1 — 2026-07-30

### DTLS over UDP + SRTP key export

New `std/dtls` pack and `dtls_*` builtins (`runtime/mako_dtls.h`): DTLS 1.2
over a UDP socket — the WebRTC DTLS-SRTP building block Nalobi-style programs
need.

- **Handshake**: blocking client/server handshake over a datagram fd with
  RFC 6347 retransmit timers; server side runs the stateless cookie exchange
  (HelloVerifyRequest, per-connection HMAC-SHA256 cookie secret).
- **Fingerprints**: `dtls.local_fingerprint` / `dtls.peer_fingerprint` expose
  SHA-256 cert digests (`AA:BB:…`) for SDP `a=fingerprint`.
- **SRTP**: `dtls.export_srtp_keys` returns RFC 5764 keying material
  (`client_key|client_salt|server_key|server_salt`) for the negotiated
  profile; `dtls.srtp_profile` reports it; `dtls.export_srtp_secret` wraps the
  bytes as a wipe-on-drop `Secret`.
- **Interop**: `scripts/dtls-smoke.sh` verifies a Makori echo server against
  `openssl s_client -dtls1_2`; loopback test at
  `examples/testing/dtls_test.mko` (C + native backends).
- **v1 limits**: DTLS 1.2 only, PEM-path certs, one peer per UDP socket,
  POSIX only.

Also fixed along the way:

- **DCE dropped pack functions with `_` in the name** (`src/dce.rs`):
  `alias.method()` reachability only registered the bare method name, which
  never matched `method_names` when it contained an underscore — so calls like
  `dtls.ctx_new(...)` or `tls.server_new(...)` compiled to literal `0`. The
  reachability walk now also pushes the mangled `alias__method` name, mirroring
  the typechecker.
- **Native runtime `print`/`print_int`/`print_bool` flush stdout**
  (`runtime/native_runtime.c`): the Cranelift runtime buffered stdout when
  redirected to a file, so log markers only appeared at process exit; now
  matches the C runtime's unbuffered line semantics.

## 0.5.0 — 2026-07-29

### Native-first default

The default compilation backend is now **native** (Cranelift). `makori build`,
`makori run`, and `makori test` produce native object code directly — no C
intermediate step.

The C backend remains available via `--backend c` and is used **automatically**
for modes the native backend does not support: sanitizers (thread, undefined),
cross-compilation, `--emit-c`, and `--static`. If you explicitly pass
`--backend native` with an unsupported mode, you get a hard error with
guidance.

Both backends pass 394/394 tests.

## 0.4.21 — 2026-07-28

### Public package registry + wildcard version fix

The default public registry (`https://loreste.github.io/mako-packages`) is
now built in — `makori pkg get <name>` works out of the box with no
configuration. Override with `MAKO_REGISTRY_URL` or `[registry] url` in
mako.toml.

- **Default registry**: fallback to GitHub Pages when no env/config is set
- **Wildcard fix**: `version_satisfies` now handles `*` (previously
  rejected all versions when no version requirement was specified)
- **Publish script**: `scripts/publish-registry.sh` for pushing packages
  to the registry

## 0.4.20 — 2026-07-28

### Source mapping (`#line` directives)

Generated C output now includes `#line` directives that map back to the
original `.mko` source file. Debuggers (gdb, lldb) can step through Mako
source lines instead of generated C. Directives are emitted across all
codegen paths: function bodies, if/else, while, for (all variants),
defer, crew, arena, unsafe, select, closures, and block expressions.

- **Memory efficient**: `Block::source_lines` uses `Box<[usize]>` — zero
  heap allocation for synthetic blocks, exact-fit for parsed blocks
- **Propagated through monomorphization**: type substitution and native IR
  lowering preserve source line info
- **Deduplicated emission**: consecutive statements on the same source line
  produce only one `#line` directive

## 0.4.19 — 2026-07-27

### Remote package registry + signed packages

`makori pkg get <name> [version]` fetches packages from an HTTPS registry,
verifies SHA-256 tarball integrity, and adds the dependency to `mako.toml`.
The resolver falls back to the remote registry automatically when local
and git sources miss.

- **Remote registry**: `MAKO_REGISTRY_URL` or `[registry] url` in mako.toml
- **Index format**: `<url>/<name>/index.json` with versions, SHA-256 digests, and tarball URLs
- **Package signing**: `makori pkg sign` signs with ed25519 (`MAKO_SIGN_KEY`);
  `makori pkg verify` checks against `MAKO_VERIFY_KEY`. Signatures are
  verified automatically on remote fetch when the verify key is configured.
- **Tarball integrity**: SHA-256 verified before extraction; extraction into
  staging directory with atomic rename.

## 0.4.18 — 2026-07-27

### Hex, binary, and octal integer literals

`0xFF`, `0b1010`, `0o77` with underscore separators (`0xFF_FF`, `0b1111_0000`).

### Security hardening (white-hat audit)

All three tiers from the security audit scope (`docs/SECURITY_AUDIT_SCOPE.md`):

- **Box freelist**: poison `0xDE` on free, zero on alloc, double-free walk (capped at 64), freelist corruption detection
- **String builder**: null data pointer after free prevents double-free
- **HTTP Connection header**: replaced 64-byte stack buffer with zero-copy view scan — eliminates overflow on long Connection values
- **HTTP connection table**: `mako_http_conn_mu` mutex on slot claim/release; all fields initialized under lock before `live = true` (fixes partial-init race where `select()` could poll fd 0)
- **HTTP idle timeout**: 60-second keep-alive reaping via `accept_ms` timestamp (slowloris mitigation)
- **WebSocket**: `_Thread_local` globals eliminate data race on concurrent recv; cumulative fragment cap at `MAKO_WS_MAX_PAYLOAD` (16 MiB) prevents memory exhaustion
- **TLS pool**: generation counter widened from 16-bit to 32-bit (~4 billion reuses per slot before ABA); insecure client logs stderr warning on first use
- **Framebuffer**: explicit `w * h` overflow guard before pixel allocation
- **Temp files**: PID suffix on all temporary binary and C file paths

Audited and confirmed safe (no changes needed): SCTP/Diameter parsing (bounds-checked), HPACK decode (bounded), `MAKO_CFLAGS` (no shell, `Command::arg`).

## 0.4.17 — 2026-07-27

### Ownership: a returned value that cannot alias no longer suppresses the drop

`transfer_own_on_return` marks a returned local as moved so it is not freed
before `return`. Its `Expr::Call` arm is written for the bag constructors
(`Ok`/`Err`/`Some`) but matched every call shape, so any `return f(local)`
disarmed that local's drop. `return len(a)` yields an `int64_t`, which cannot
alias the backing array, yet the array was never freed: 1.6 MB leaked per call,
813 MB over 500 calls where it now holds at 8 MB.

The same shape appeared four more times, each fixed by cloning a borrow while
leaving a live owner alone:

- a builtin that allocates its result borrows its arguments, so
  `return str_to_upper(a)` must still free `a` (236 MB → 6.7 MB over 2000 calls)
- struct literals stored a borrowed parameter verbatim, so
  `fn wrap(s: string) -> Holder { return Holder{ s: s } }` returned a struct
  holding the caller's buffer
- bag payloads and tuple elements did the same (`mako_some_str` is `o.ok_s = s`)
- `is_field_borrow_return` covered `Expr::Field` but not `Expr::Index`, so
  `return a[0]` handed back a borrow of a slice element

With every escape path cloning, `return user_fn(local)` is finally safe to free.
A first attempt at the top-level guard used a blocklist and aborted five
C-backend fixtures with SIGTRAP; the shipped guard is a whitelist over scalar C
types, so anything that might carry ownership keeps transferring.

This also closed the whole append gap against C. A 10M-element append loop ran
6.5 ms against C's 3.2 ms purely because every call faulted in fresh pages; it
now measures 3.20–3.57 ms against C's 3.16–3.39 ms.

The gate could not have caught any of it: its RSS check is a ratio across runs,
and every run leaked the same amount, so the ratio stayed flat at 800 MB. Adds
`examples/bench/slice_drop_soak.mko` and a gate step with an absolute peak-RSS
bound. `run_backend` now checks every fixture — the script has no `set -e` and a
bash function returns only its last command's status, so failures mid-list were
discarded.

### Windows: static mutexes were unusable, and crypto silently produced garbage

`pthread_mutex_t` mapped to `CRITICAL_SECTION` and `pthread_mutex_lock` called
`EnterCriticalSection`, but entering a zeroed CRITICAL_SECTION is undefined and
faults. `MAKO_MUTEX_INIT` resolves to `{0}` on Windows, and fifteen runtime
mutexes are declared that way and never passed to `pthread_mutex_init`. Each
faulted on first lock, which was the entire SIGSEGV group in the Windows suite —
the owners line up one-to-one with the crashing fixtures. Mapped to `SRWLOCK`,
whose documented static initializer is `{0}`.

`sha256_hex` smeared a 64-bit FNV hash across 32 bytes and returned it formatted
as a digest; `hmac_sha256_raw` parsed that back into "MAC" bytes; `hmac_sha1`
returned `""`; `pbkdf2_sha256` had no fallback at all. An empty MAC compares
equal to an empty MAC, so a signature check built on any of these passed for
every input, on the platform where that is hardest to notice. Adds RFC 3174
SHA-1, FIPS 180-4 SHA-256, RFC 2104 HMAC and RFC 2898 PBKDF2, verified against
published vectors and cross-checked against CommonCrypto.

Windows went from 38 failing fixtures to 21. The remainder is unported platform
surface — filesystem semantics, socket address behaviour, signals, the sampling
profiler, AEAD/HKDF — so the full suite now reports with an annotation carrying
the count rather than gating, while the core language tests still gate.

### join_timeout did not bound its wait

`mako_await_timeout_ms` polled in 2 ms steps and advanced its own counter by 2
per hop, assuming every `nanosleep` returned on schedule. Under contention it
does not, so the loop ran past the caller's timeout and the final check reported
the now-finished task as success: `join_timeout(40)` against 400 ms of work
returned `Ok`. Now measured against the monotonic clock, with the last hop
clamped so the wait cannot overshoot.

### Array literals build from the element type

The literal-shape checks only matched `Expr::String` / `Expr::Float` /
`Expr::Bool` / `Expr::Array`, so `[s]` holding a string *variable* fell through
to the int-family path and emitted `int64_t lit[] = { s }`, which does not
compile. Dispatches on the emitted element type instead. The nested case moves
rather than copies, since `mako_arr_*_of` takes ownership of the element headers.

### LSP completes from the real builtin table

Completion offered a hand-written seed of thirteen builtins against a type
checker table of roughly 2500, so almost nothing the language provides was
discoverable and the seed drifted every time a builtin landed. Now read from
`TypeChecker::builtin_signatures()`, with each item carrying its rendered
signature. `serverInfo` advertised a hardcoded 0.5.0 while the crate was 0.4.16;
it now reports `CARGO_PKG_VERSION`.

### Dead code

Removed ~20,200 lines: 103 `emit_builtin_call_*` functions and 5
`check_builtin_call_*` functions that were an unreachable second copy of the live
emit and check paths, the two macros that fed them, `const_len`, and
`MapValKind::StructKeyPtr`. `native_ir::lower` only looked unused in a default
build — it is used by the LLVM backend and the `native_ir` unit tests — and is
now gated on `any(feature = "llvm-backend", test)`.


### CI reports failures instead of swallowing them

Three steps ran with `continue-on-error`, so their failures never blocked a
merge. The native suite's comment blamed "missing backend services" for the
proxy and SQL failures; those were a `free()` on a handle owned by SQLite and a
SIGPIPE the native test harness never ignored, both fixed in 0.4.16. The
Windows default suite and its recursive-depth test were suppressed too, leaving
a platform that ships release artifacts unable to block anything.

Removing the suppressions immediately surfaced a real bug: the compiler thread
reserved a release-sized 16 MB stack, and a debug build — which inlines nothing
and carries full locals per frame — overflowed it on Windows, whose default
thread stack is 1 MB against Linux's 8 MB. Debug now defaults to 64 MB.

### Memory

`MakoHttp2Conn` is over 4 MB (`stream_body` alone is 64 × 64 KB) and
`mako_http2_conn_new` declared one as a stack local, overflowing the thread
stack. Found by Valgrind on Linux; macOS survived it by luck of stack layout.

`str_builder` leaked its struct and buffer on every call — 88 bytes plus
growth. `mako_str_builder_free` already existed; nothing emitted a call to it.
Measured over 500 iterations: 48000 bytes in 1500 allocations before, zero
after on the native backend, and 4000 on the C backend, the remainder being the
literal-argument leak still tracked as open.

`Type::Builder` separates handles this runtime owns from the `Type::Opaque`
catch-all, which cannot be dropped because it also holds handles owned by
foreign libraries — a `SqlDB` is the `sqlite3*` pointer itself. This is the
pattern the remaining opaque leaks need.

### Modules

`makori pkg imports` lists every `pull` in a module, classified as relative,
stdlib, internal or external, and reports where the manifest disagrees. It
parses rather than matching text, so aliases and blank imports are handled by
the grammar.

`makori pkg tidy` reconciles `[dependencies]` with what the source imports.
Additions are automatic; removal is behind `--prune`, because the scan skips
files that fail to parse and a needed dependency can be invisible to it.
`--check` reports without writing, for CI.

Dependencies are keyed by the **full import path**, matching
`resolve_module_import_path`, not by the first path segment.

### Packages

`makori pkg publish` now refuses a breaking API change under a version that
claims compatibility. `mako api diff` and `publish` both existed and nothing
connected them, so a module could ship a changed signature as a patch and
consumers resolving by SemVer range would take it. A break needs a major bump,
or a minor bump while major is 0. Additions are not breaking.

### Networking

`wss_client_connect_headers` exposes the extra-header handshake that existed in
the runtime but was never wired to a builtin, so Makori code could not send
Origin, User-Agent or Cookie on an upgrade. The header block is validated
against request splitting.

### Known

Rebuilding `libquiche` from source produces an archive that exports BoringSSL's
`SSL_*` symbols, which collide with OpenSSL and segfault TLS setup. See
`runtime/third_party/quiche/BUILD_NOTES.md`. Quiche is optional; without the
archive, H3 falls back to header stubs.

---

## 0.4.16

### Memory-safety and security audit (runtime-wide)

A sweep of every runtime header, the native bridge, and the ownership
classifier. Findings are grouped by what they cost, not by file.

**Regression fixed — double-free on a success path.** The previous release's
"free json_escape temps" change appended a second `mako_str_free` to five
`mako_llm.h` builders that *already* freed after `snprintf`, aborting on the
normal path of every `llm_message` / `llm_chat_body` / `llm_embed_body` call.
Confirmed under Valgrind and AddressSanitizer. `examples/testing/llm_test.mko`
and `json_mako_test.mko` are now in `scripts/memory-safety-gate.sh` — the gate
did not previously cover them, which is why the regression shipped green.

**Bounds and overflow on untrusted input.**

- `mako_proxy.h` — chunked decoder guarded the hex accumulator *before* the
  shift, so 16 `F` digits reached `size == SIZE_MAX`; the length check then
  wrapped, the capacity check wrapped, and no buffer was allocated, reaching a
  `memcpy` with `SIZE_MAX`. Reachable from both proxy directions. Both chunked
  paths now use the non-wrapping `size > len - i` form.
- `mako_quiche.h` — `h3_free_conn` left a dead connection's ready-queue slots
  marked live; 64 aborted requests permanently wedged the server, and slot
  reuse could route a response to the wrong connection.
- `mako_tls.h` — `free()` on the shared empty singleton (a static address)
  when `SSL_get_finished` produced no data, reachable via SCRAM channel bind.
- `mako_sip.h` — six decimal accumulators over unbounded wire digits were
  signed-overflow UB, and the wrapped negative made message framing fail
  *open*. All saturate now.
- `mako_diameter.h` — inbound-queue budget check underflowed for a wire length
  larger than the limit.
- `mako_httpengine.h` — off-by-one admitted a read one byte past the request
  buffer.
- `mako_goext.h` — zip reader trusted `usize` while bounds-checking `csize`
  (heap over-read); `mako_db.h` — a >2 GiB URL made an `int`-cast length check
  pass negative and overrun a stack buffer; `mako_domain.h` — framebuffer
  `w * h` overflowed past its cap while pixel writes bounds-checked the
  unclamped dimensions, and a b-tree split failure allowed a write past the key
  array.
- `mako_template.h` — `printf` with a template-supplied format string (`%n` is
  an arbitrary write); now restricted to a single `%s`.
- `mako_model.h` — signed overflow let a crafted model file pass its size cap.
- `mako_std.h` — `graphql_schema_sdl` returned a length covering uninitialized
  heap bytes on truncation, and a non-NUL-terminated buffer for an empty
  schema.

**Correctness.**

- Struct-key maps rehashed by the raw key pointer while lookups probed by
  content hash: a 40-entry `map[Point]int` returned wrong values for 22 of 40
  keys. Now content-hash aware, with the cloned keys freed on delete.
- Regex match state was file-static and shared across threads; now
  thread-local.
- `mako_fail` stored the caller's message pointer without copying, leaving a
  dangling read after `longjmp`.
- `mako_str_eq` passed NULL to `memcmp`, which is declared non-null even for
  zero length.

**Per-call leaks.** Reclaimed owned temporaries across the JSON, GraphQL,
OpenAPI, auth, YAML/TOML, SIP, HTTP/2, DB, and LLM builders — including
`json_get_string`, the highest-fan-in accessor in the runtime, and the
per-element leaks in `yaml_get_list` / `yaml_keys` / `toml_keys` that grew with
document size. Eleven native-bridge shims violated the compiler's
`consumes_first` contract by never freeing the argument the compiler had
already released: a 200k-iteration loop over the affected list builtins went
from 45.1 MB to 6.6 MB peak RSS.

**Ownership classification.** 797 string-returning builtins were classified
against their C implementations by walking every return path, rather than by
name convention. 122 were previously classified owned; **650 more were leaking
one buffer per call**. The default is unchanged — an unclassified builtin is
still treated as borrowed, so the failure mode stays "may leak" and never
"double free". A live invalid-free was fixed in the same pass: `print(...)` of
a borrowed builtin such as `http_path` or `tcp_read_fast` emitted a
`mako_str_free` on a connection-table field or a static buffer.

**Verified.** On Linux, all 57 builtins that previously leaked one buffer per
call now measure 0 bytes/call under LeakSanitizer, with none regressed. The
double-free is gone, confirmed independently by a plain build, AddressSanitizer
and Valgrind. UndefinedBehaviorSanitizer is clean across 113 fixtures, and
there are no use-after-free, double-free or out-of-bounds errors anywhere in
the ASan sweep. Total leaked bytes across the fixture suite fell from 2,103,705
to 1,756,957; `ws_api_test` dropped 75% and `diameter_conn_test` went from
4,249 bytes to 48. The 391-fixture suite passes on both the C and native
backends. `env_keys` and `read_dir` both measure 0 bytes per call under
LeakSanitizer and Valgrind; `read_dir` was leaking 271 bytes per call in
shipped code, so this closes a pre-existing leak as well as the new one.

Sanitizers do not run on the native backend — `--sanitize` is rejected there —
so all sanitizer evidence above is C-backend only. The native backend was
exercised as a plain functional run, and no memory-safety claim for it should
rest on this audit.

**Known open** (tracked, not fixed here): string *literals* passed to builtin
call sites leak the `mako_str_from_cstr` temporary — 4–13 bytes per call
(`str_trim` 13, `str_len` 11, `str_replace` 10, `sha256` 8, `json_object` 4).
Pre-existing and unchanged by this release; bound arguments and user-defined
functions are unaffected. The fix needs a shared argument-emission path that
does not exist yet: builtin arms are spread across ~100 generated emitters with
no common place to reclaim an argument temporary. Emitting literals as borrowed
views instead would free static storage, and tagging them with an immortal bit
would require masking every length read in the runtime — the bug class that
produced a `str_join` abort. `sip_test` still accounts for 1.54 MB of
residual leak across 140k allocations; it barely moved here, so it is a
different class and remains untriaged. Channels have no destructor, and a
naive one is a use-after-free whenever a spawned task outlives the creating
scope — the documented leak is the safer trade until a refcount or a
shutdown-drained registry exists; `buf_to_string` is proven owned but left
borrowed (one buffer per call) rather than flipped in a release-blocking
change; `plugin_call` is genuinely two-valued depending on whether the plugin
exports `free_string`, so it stays borrowed; the aliasing string-array helpers
share buffers, so freeing both input and output would be a double free;
`sctp_connectx` passes a non-packed address array.

**Native typed drops.** The shared IR now distinguishes runtime-owned opaque
values from foreign handles. Interface boxes are reference-counted,
`http_request_parse` results are deep-cloned and dropped, and foreign database,
registry, and OS handles remain on their explicit close paths. Content-keyed
struct maps also clone values returned by reads and release stored keys and
values on overwrite, delete, copy, clear, and final drop. Interface boxes retain
the concrete type's compiler-generated recursive destructor, including slices,
maps, nested structs, and owned handles. The focused native fixture and the full
struct-key map suite pass under LeakSanitizer and AddressSanitizer.

### General networking primitives (protocol-agnostic)

These are the building blocks for **any** backend — not one application.

- **`timer_heap_*` / `std/timer`** — deadline min-heap; kind/id are opaque app tags
  (`runtime/mako_timer.h`).
- **`peer_table_*` / `std/peer`** — named peers + string-key routes + conn/state
  handles; `capacity` / `alive` for scanning (`runtime/mako_peer.h`).
- **`tls_pool_*`** — pooled outbound TLS/mTLS with **caller-supplied** connect/I/O
  timeouts (`open_timeout`, `open_mtls`, `open_mtls_full`, `set_timeout`).
- **`sctp_*` / `std/sctp`** — one-to-one SCTP: streams, PPID, heartbeats, RTO,
  multihoming where the kernel allows. Linux real path; soft stubs elsewhere.
- **No invented defaults:** callers pass timeouts/caps; `<=0` does not invent
  30s / 16 streams / 5 retrans.

Tests: `timer_heap_test`, `peer_table_test`, `tls_pool_test`, `sctp_api_test`.

### Diameter — optional protocol pack (not the general layer)

- `runtime/mako_diameter.h` / `std/diameter`: RFC 6733 framing, AVP helpers, HbH
  multiplex, optional `diameter_mgr_*`, TCP/SCTP pools, auto base CER/CEA/DWR.
- **`diameter_tcm_*`** is a thin Diameter facade that **composes** general
  `peer_table` + `timer_heap` (plus Origin/Tw/DWR only). Prefer the general
  primitives for multi-protocol services.
- `diameter_limits_set` for wire caps; absolute ceilings only for allocator DoS.
- Out of scope: Gx/S6a SMs, full AVP dictionary.

### Adversarial / memory-safety hardening

- Diameter framing fail-closed; message/reassembly/inq caps; CEA needs Origin;
  txn match `{hbh,app,cmd}`; conn generation (ABA).
- **Handle generation (ABA)** on `timer_heap`, `peer_table`, `tls_pool`,
  `diameter_tcm` — free+reuse rejects stale handles.
- **Timer cancel by stable token** (not heap index after reorders).
- **TLS pool inflight** — close concurrent with send/recv defers free (no UAF).
- TLS pool rejects host/path CR/LF/NUL; SCTP read requires explicit max;
  SCTP resolve rejects host NUL/CR/LF.

### Memory safety — JSON builder internal leaks

- Many JSON-building runtime helpers (`json_object_str`, `json_si`, `json_ss`,
  `json_i`, `graphql_request`/`_vars`, LLM message builders, …) escaped their
  arguments via `mako_json_escape` (which always allocates) into a temp used
  only for `snprintf`, but never freed the temp — one buffer leaked per call on
  JSON-serialization hot paths. Reclaimed the escape temps across ~20 flat
  builders in `mako_std.h` / `mako_llm.h`. Verified: `json_object_str` etc. now
  CLEAN under LeakSanitizer; json/adapters/graphql suites pass under
  AddressSanitizer (no double-free). Loop-based / guarded-return builders (7
  in `mako_std.h`) are left for a follow-up careful pass.

### Memory safety — owned string temporaries reclaimed

- **String-concat right operand:** an owned string used as the right side of `+`
  (e.g. `"row-" + int_to_string(n)`) was copied by `mako_str_concat` but never
  freed — one buffer leaked per concat. It is now reclaimed after the concat
  when it is an unambiguously owned temporary (gated by `expr_is_scope_drop_safe`,
  which excludes literal views / index / method borrows — no double-free).
- **Owned-string builtin results (ownership-metadata classifier):** replaced the
  hand-maintained per-name allowlist with `builtin_returns_owned_string(name)` —
  a conservative classifier keyed on operation families whose output is freshly
  computed and can never be a borrowed view (`_encode`, `_decode`, `_to_string`,
  `_hash`, `_sign`, `_hex`, `_json`, `_sdl`, `format_*`, `base64_*`, `base32_*`).
  Their dropped results now free instead of leaking per call; any unclassified
  builtin stays not-owned (may leak, never double-free). View-returners
  (`str_as_view`, `bytes_as_str`, `buf_to_string`) and polymorphic `string(x)`
  are excluded. Covers ~90+ builtins (was ~10); a new encode/format builtin is
  handled by its family with no code change. Full suite green under ASan
  (390/0). New `examples/testing/owned_string_builtin_test.mko`.
- Verified on Linux: leaks eliminated over 500-call churns; full suite green
  under AddressSanitizer (no double-free/UAF). New
  `examples/testing/concat_owned_operand_test.mko`. A residual leak *inside* a
  few builtin implementations (e.g. `base64_encode`) is a separate runtime-level
  issue tracked apart from scope-drop ownership.

## 0.4.16 — 2026-07-23 (tip; tag when packaging cut)

**Theme:** Real GraphQL query executor; native backend `List[T]` for non-scalar
`T`; name the adaptive-optimization loop **Anneal**. Version bump 0.4.15 →
0.4.16.

### GraphQL — full query executor

- Replaced the placeholder resolver with a real recursive executor behind the
  existing `graphql_schema_resolve` API (both C and native backends, no ABI
  change). Now supports: nested selection projection over object and array
  results, field aliases, arguments with operation variable defaults,
  `__typename`, `__schema` / `__type` introspection, named and inline fragments,
  field validation, and spec-shaped `{"data":…,"errors":[…]}` output.
- Fixed a pre-existing per-request memory leak: `graphql_schema_resolve` results
  and owned query-argument temporaries were never reclaimed. String-returning
  builtins are now allowlisted in scope-drop cleanup; the resolve hot path is
  leak-free per request (verified flat under LeakSanitizer over 500 calls).
- New `examples/testing/graphql_exec_test.mko` (13 cases; ASan/UBSan clean).

### Memory safety — owned values returned from user functions

- Fixed a pervasive pre-existing leak: an owned **leaf value** (string, slice,
  map) returned from a user-defined function and bound to a local was never
  reclaimed when dropped — one allocation leaked per call, which accumulates in
  a long-running server. Such call results are now recognized as owned producers
  in scope-drop cleanup, so they free at scope exit (move analysis still
  suppresses the drop when the value is returned/passed on/stored). Enums are
  excluded (they are `match`-consumed; an unconditional free would double-free),
  as are structs (freed field-by-field). New
  `examples/testing/owned_return_drop_test.mko`. Verified: full suite green under
  AddressSanitizer (no double-free/UAF), leak eliminated for `[]int` / `string`
  / `List[Struct]` returns, generic-enum tests still pass.

### Native backend — `List[T]`

- `List[T]` now lowers on the native backend for **any** element type (structs,
  nested `List[List[int]]`, strings, pointer arrays) by aliasing `[]T`, instead
  of erroring for non-scalar `T`. New `examples/testing/native_list_generic_test.mko`,
  differentially valid vs the C backend.

### Anneal — adaptive optimization

- Named the adaptive-optimization loop **Anneal**: ship a compiled binary, read
  hot-site guidance from real traffic, fold it into the *next* offline build —
  no live recompile, no warmup, no collector. See `docs/ADAPTIVE_OPT.md`.
- Added `scripts/anneal-cycle.sh` (product-named entry point over
  `scripts/adaptive-opt-cycle.sh`; same args/env). Stable `hot_site_*` API and
  `/debug/hot_sites` export unchanged.
- Broadened `hot_site_test.mko`: boundary ids, top reassignment, enable-mode
  transitions, and concurrent atomic-counter tallies (single- and multi-site).

## 0.4.15 — 2026-07-22 (tag when packaging cut)

**Theme:** NATS + Redis messaging adapters, GraphQL schema/resolvers, gRPC
service registry, OpenAPI builders — backend API surface, no GC.

### Messaging adapters

- **NATS:** `nats_new` / `sub` / `pub` / `try_next` / `len` + wire frames
  (`pub_frame`, `sub_frame`, `connect_frame`, `ping_frame`).
  Package: `std/messaging/nats.mko`.
- **Redis lists:** in-process `redis_mq_*` (LPUSH/RPOP/LLEN shapes) plus live
  `redis_conn_lpush` / `rpop` / `llen` and host/port one-shots.
  Package: `std/messaging/redis.mko`.

### GraphQL schema + resolvers

- `graphql_schema_new` / `add_type` / `add_field` / `set_resolver` /
  `resolve` / `sdl` / `has_type` / `has_resolver`.
- Package: `std/graphql/schema.mko`; HTTP helpers extended.

### gRPC + OpenAPI

- **gRPC service registry:** `grpc_service_new` / `add_method` / `handle` /
  `methods` (unary framed responses). Package: `std/grpc`.
- **OpenAPI:** `openapi_paths_merge` / `operation` / `response` / `info` /
  `doc_full`. Package: `std/openapi`.

### Tests / docs

- `examples/testing/adapters_api_test.mko`
- [docs/MESSAGING_GRAPHQL.md](docs/MESSAGING_GRAPHQL.md) rewritten for all surfaces.
- `makori test --json` emits a versioned report with per-file results, captured
  output, structured failures, repeat runs, and optional coverage data.
- `makori check --json=v1` adds a stable diagnostics envelope while bare
  `--json` retains the original array for existing integrations.

## 0.4.14 — 2026-07-22

**Theme:** Adaptive optimization — longer-running services get better via
**offline** feedback, not in-process code rewrite. No GC.

### Adaptive opt (LR-4b)

- **`hot_site_*` builtins** — opt-in relaxed atomic counters (256 sites).
  Default **off** (hit is one load + branch). Export `mako.hot_sites.v1` and
  HTTP `/debug/hot_sites` via `profile_http_route`.
- **Docs:** [docs/ADAPTIVE_OPT.md](docs/ADAPTIVE_OPT.md) — traffic *learning*
  without warmup/deopt/code-cache tax; contract is AOT always + offline PGO.
- **Script:** `scripts/adaptive-opt-cycle.sh` (AOT + guidance + `pgo-build.sh`).
- **Test:** `examples/testing/hot_site_test.mko`.
- LONG_RUNNING / PERFORMANCE / BUILTINS updated.

## 0.4.13 — 2026-07-23

**Theme:** Language-level `queue[T]` and `Graphql` (not only free functions).

### Language

- **`queue[string]`** type with `make(queue[string], n)` and methods:
  `.publish` / `.push`, `.try_take` / `.take`, `.len`, `.purge`, `.free` / `.close`.
- **`Graphql`** type via `graphql_parse(body)` and methods:
  `.query`, `.fields`, `.has` / `.has_field`, `.arg`, `.data`, `.error`,
  `.is_query` / `.is_mutation`.
- Tests: `examples/testing/lang_queue_graphql_test.mko`.
- Docs: [MESSAGING_GRAPHQL.md](docs/MESSAGING_GRAPHQL.md).

## 0.4.12 — 2026-07-23

**Theme:** Messaging queues + GraphQL HTTP — backend API surface seeds (no GC).

**Theme:** Messaging queues + GraphQL HTTP — backend API surface seeds (no GC).

### Messaging (`mq_*` / `std/messaging`)

- In-process broker: `mq_new` / `mq_free` / `mq_declare` / `mq_publish` /
  `mq_try_take` / `mq_len` / `mq_purge` (mutex-safe, owned string payloads).
- Package: `std/messaging/messaging.mko`.
- Tests: `examples/testing/messaging_queue_test.mko`.
- Demo: `examples/messaging_worker.mko`.

### GraphQL

- HTTP body helpers: `graphql_query_from_body`, `graphql_variables_from_body`,
  `graphql_fields` (root field list).
- Expanded `std/graphql` (`handle_http_body` seed resolver).
- Tests: `graphql_http_test.mko` (+ existing `graphql_seed_test.mko`).
- Demo: `examples/graphql_http_server.mko` (POST `/graphql`).
- Docs: [docs/MESSAGING_GRAPHQL.md](docs/MESSAGING_GRAPHQL.md).

## 0.4.11 — 2026-07-23

**Theme:** HTTP long-run soak + production allocator/PGO knobs (years-up LR-3/4/6).

**Theme:** HTTP long-run soak + production allocator/PGO knobs (years-up LR-3/4/6).

### HTTP soak (LR-6)

- `examples/bench/http_long_run_server.mko` — accept budget + per-request map/string work.
- `scripts/http-long-run-soak.sh` — concurrent clients, server RSS under load, clean exit.
- Wired into Unix CI (1200 requests default in CI).

### Allocator + PGO (LR-3 / LR-4)

- `MAKO_ALLOCATOR=mimalloc|jemalloc|system` or path to a static `.a`.
- `MAKO_LDFLAGS` for extra link flags (fingerprinted; bypasses incremental).
- `scripts/pgo-build.sh` — instrument → train → `llvm-profdata merge` → rebuild.
- Docs: [LONG_RUNNING.md](docs/LONG_RUNNING.md), [howto/09-release-builds.md](docs/howto/09-release-builds.md).

## 0.4.10 — 2026-07-22

**Theme:** Years-up foundation — long-running services (no GC, stable p99/RSS).

### Long-running / production

- **[docs/LONG_RUNNING.md](docs/LONG_RUNNING.md)** — north star: multi-year backends
  on **p99 + RSS** with **no GC**; honest about evidence gaps.
- **`examples/bench/long_run_soak.mko`** — compressed request cycles (map/slice/string).
- **`scripts/long-run-soak.sh`** — ownership live-delta + multi-sample RSS stability.
- ROADMAP **0.5.2** expanded with years-up / **52-G** evidence track.

## 0.4.9 — 2026-07-22

**Theme:** LLVM CI job (macOS) + install/doctor smoke on primary hosts.

### CI

- **`llvm-backend` job** on `macos-latest`: brew LLVM 21, cache static lld,
  `scripts/bootstrap-native-toolchain.sh`, then `scripts/llvm-backend-test.sh`.
- **Skip policy:** non-Darwin / missing toolchain exits 0 when
  `MAKO_LLVM_SKIP_IF_UNAVAILABLE=1` (documented in the script + BUILD.md).
  The macOS CI job fails hard when the toolchain is expected.
- Differential fixtures include `examples/bench/native_map.mko` and `native_fib.mko`.

### Install smoke

- **`scripts/install-smoke.sh`**: version + `makori doctor` + init/run.
- Wired into the main CI matrix on Linux/macOS/Windows after release build.

## 0.4.8 — 2026-07-22

**Theme:** Map + I/O native bench workloads, map hot-path speed, regression budget.

### Map performance

- Faster native `map[int]int`: identity-key open addressing, 75% load / `grow_at`,
  hand-C-matched header `{keys*, vals*, state*, cap, lenp*}` (separate `len`
  allocation so insert stores do not alias table-pointer loads), non-recursive
  rehash that actually doubles capacity.
- **LLVM inlines** `map_ii_set` / `map_ii_get` with hand-C probe shape (empty →
  insert, full+match → update; cold `set_ptr` only when the table is full).
- Bench `native_map` uses **1e6** entries. On Apple arm64 (LLVM release):  
  **~0.25× Rust**, **~1.7× hand-C** (hand-C wins on stack-resident tables with
  register-hoisted pointers; heap-equivalent hand-C is closer). Residual gap is
  mostly LICM of header loads vs fully exploded stack maps.

### Bench

- Fixtures: `examples/bench/native_map.{mko,c,rs}` and `native_io.{mko,c,rs}`.
- Gate includes map/io; baselines in `scripts/native-bench-baselines.json`
  (regression ≤ recorded × **1.15**). Absolute bars: map ≤ **2.00×**, io ≤ **2.00×**.

## 0.4.7 — 2026-07-22

**Theme:** Modes truth table — fail closed on native/LLVM.  
**Depends on:** 0.4.6 residual work in tree.

### Modes (fail closed)

- Central `validate_direct_backend_modes` for native/LLVM: hard-error on
  `--sanitize`, `--static-link`, `--target` / wasm, `--emit-c`; llvm requires
  `--release` and `--features llvm-backend`.
- Errors always point at `--backend c` (no silent hybrid).
- `makori doctor` prints the backend / modes matrix.
- Docs: [BUILD.md § Modes matrix](docs/BUILD.md).
- Test harness uses release opt level for `--backend llvm`.

## 0.4.6 — 2026-07-22

**Theme:** Post-`v0.4.5` residual patch — smaller ship, not a mega-0.5.  
**Versioning:** [docs/VERSIONING.md](docs/VERSIONING.md) — prefer patches (`0.4.6`,
`0.4.7`, …) over waiting for `0.5.0`.  
**Next patches:** 0.4.7 modes truth table · 0.4.8 map/I/O gates · then **0.5.0**
CLI default flip.

### Performance

- **Immortal string share (pointer ABI):** `mako_native_string_clone_ptr` returns
  the static header pointer; drop is a full no-op (no per-clone header malloc).
- **LLVM `[]string` append:** inline immortal/static check so literal append skips
  the runtime clone call on the hot path; fast-path header kept in registers
  (phi merge, no stack store/load).
- **LLVM `[]string` index:** immortal share for element loads (no runtime clone
  for static payloads).
- **`[]string` drop:** inlined immortal check (no N external drop calls for
  literal-filled slices).
- **Binary size:** compile runtime with `-ffunction-sections`/`-fdata-sections`;
  link with `-dead_strip` (macOS/lld) / `--gc-sections` (Linux); strip release
  binaries by default (`MAKO_NO_STRIP=1` to keep symbols). Bench binaries drop
  from ~**36×** slim hand-C to ~**1.01×**.
- **Bench gate defaults:** runtime ≤ **1.25×** baselines; binary ≤ **1.05×**;
  slice RSS ≤ **1.25×** (honest residual ship bars).

### Platform

- **Backend policy** documented in [docs/BUILD.md](docs/BUILD.md) (c default;
  recommend native for debug, llvm for release when available).
- **`MAKO_BACKEND`** env for `build` / `run` / `test` when CLI is still default
  `c`; `MAKO_TEST_BACKEND` still preferred for tests. Explicit `--backend`
  always wins. No silent native→C hybrid. (**Default CLI flip is 0.5.0**, not this patch.)

### Packaging note

- Homebrew + winget seeds remain on **v0.4.5** until `v0.4.6` is tagged and
  `fill-release-packaging.sh v0.4.6` is run.

## 0.4.5 — 2026-07-22

**Theme:** Native compiler product path. Integration branch: `native-compiler`.  
**After 0.4.5:** patch train **0.4.6+** then minor **0.5.0** (default flip). Full
map: [docs/ROADMAP.md](docs/ROADMAP.md) · [docs/VERSIONING.md](docs/VERSIONING.md).

### Native compiler

- Shared ownership-explicit IR → Cranelift debug object path; LLVM release path
  when built with `--features llvm-backend` + bundled lld.
- Full `examples/testing` native gate: **367/367** (0 failures).
- Portable IO bridges: `file_seek`, `file_read_exact`, `file_append3`, `fdatasync`, `fallocate`.
- Concurrent select: TLS select state; `recv_timeout` distinguishes `closed` vs `timeout`.
- Language residual pack: mut-self `for` iterators; multi-stmt outer mut captures
  (kick still ShareInt/Sync-only); const string index `s[i]`.

### Performance (honest, Apple arm64 host, 2026-07-22)

`./scripts/native-bench-gate.sh` with LLVM release when available (3 samples):

| Workload | vs Rust (median wall) | Notes |
|----------|----------------------|--------|
| `native_fib` | **~1.01×** | Matches hand C / Rust |
| `native_parity` | **~1.01×** | Within gate |
| `native_slice` | **~1.12×** | Within 1.25× ship bar; RSS higher than hand C |
| `native_string_slice` | **~1.35×** at tag | Tightened post-tag residual pack (see Unreleased) |
| Compile latency (native vs C backend) | **~0.22×** | Faster compiles |
| Binary size (some LLVM/native benches) | **~36×** at tag | Fixed post-tag via dead_strip (~1.01×) |

### Packaging

- `scripts/package-release.sh --slim` produces host tarball + `.sha256`.
- Install smoke: `install-release.sh` from `file://dist` → `makori doctor` ok.
- CI: add `makori test examples/testing --backend native` on Linux/macOS.

### Residuals (0.5.0+)

- Further string-slice SSA (register-level headers) toward ≤1.00×; map/I/O gates;
  multi-OS depth; homebrew-core / winget-pkgs external merges.

## 0.4.1 — 2026-07-22

### Build

- Keep debug type checking and code generation within the default Windows stack limit.
- Add reproducible 1k, 10k, and 100k compiler-scaling fixtures for single-file,
  multi-file, generic-heavy, and backend-shaped projects.
- Use the system temporary directory in portable filesystem tests and make the
  corrected Windows cases blocking in CI.
- Fix Windows CI: skip plugin compilation test when `cc` is unavailable.

### Runtime

- Preserve task return values when joining native Windows worker threads.
- Support file-descriptor I/O, memory maps, and write-ahead logs on Windows.
- Supply aligned buffers for Windows direct I/O when size and offset are aligned.
- Reject writes through read-only memory maps instead of faulting.
- Zero-alloc `print(f"...")`, `log_*(f"...")`, `http_respond(f"...")`: f-string
  bodies consumed directly from the stack buffer (no malloc/free).
- `writev` print: single syscall for data+newline on Unix.
- Stored hashes in string-keyed maps: skip `memcmp` on hash mismatch during probing.
- Result/Option constructors use `= {0}` aggregate init instead of `memset`.
- Fix memory leaks in `wrap_err`, `error_join`, `error_tag` (separator strings).
- Map probe branch hints (`MAKO_LIKELY` on `FULL` state).
- Faster integer hash (splitmix64 replaces wyhash for int-keyed maps).

### Performance

- Sort integer slices with inline introsort and linear sorted/reverse fast paths.
- Avoid cloning map keys for literals, interpolation, concatenation, and integer
  string conversions while retaining borrowed-key safety.
- Zero-alloc `len(f"...")`: compute length from stack buffer without materializing.
- Codegen skips redundant old-pointer save on `s = append(s, v)` self-append.

## 0.4.0 — 2026-07-20

**mako0.4.0** (`CARGO_PKG_VERSION`). 362 Mako tests + 80 Rust tests, 0 failures.

### Performance

- **Dead code elimination** — removes unreachable functions/structs/enums (default-on)
- **99.8% C output reduction** — hello.mko: 30,184 → 64 lines generated C
- **Demand-driven type helpers** — tuple/array/channel helpers only when used
- **Fast int-to-string** — direct digit extraction, 24x faster than snprintf path
- **Realloc string concat** — `mako_str_concat_own` reuses buffer on chained ops
- **Compile-time string folding** — concat, contains, prefix, suffix, len, repeat, replace
- **Compile-time boolean folding** — `true && false` → `false`
- **Literal len folding** — `len("hello")` → `5`
- **Demand-driven includes** — opt-in `MAKO_LEAN_INCLUDES=1`

### Lint (`makori lint`)

- **Unused imports** — warn when pull/import contributes no reachable functions
- **Unreachable code** — warn on statements after return/break/continue
- **Unused variables** — warn on unused `let` bindings (skip `_` prefix)
- **Shadowed variables** — `makori lint --shadow` or `MAKO_LINT_SHADOW=1`

### Concurrency

- **Seeded channel/select stress:** thread-local select state, replayable seeds under TSan
- Initialize shared select wakeup once without a data race

### Build

- **`--strip`** flag for smaller deploy binaries
- **`MAKO_NO_DCE=1`** escape hatch to disable dead code elimination

### Ownership free

- **Discarded bag free:** explicitly ignored `Option` and `Result` values free
  resolved string, slice, map, struct, nested bag, and error payloads. Borrowed
  bags from fields and indexes remain owned by their container.
- Evidence (ASan): `discarded_bag_drop_test`, `discarded_bag_borrow_test`.

## 0.3.0 — 2026-07-19

**mako0.3.0** (`CARGO_PKG_VERSION`). 360 Mako tests + 79 Rust tests, 0 failures.
**All 11 CI jobs pass** (ubuntu, macOS, Windows, ASan, UBSan, GCC, TSan,
cross-compile, bench gates, claims gate).

### Cross-platform (all CI green)

- Cross-compile to Windows, Linux musl (static), WASI — all pass
- GCC compilation — full suite passes (`_XOPEN_SOURCE 700` for `stack_t`)
- Windows CI expanded: full suite (soft) + 17 core tests (strict)
- ASan with `detect_leaks=0` (focused on use-after-free / out-of-bounds)
- UBSan full suite passes
- IPv6 test timeouts fixed (non-blocking accept, socket timeouts)
- `clock_gettime` shim for Windows cross-compile

### Ownership free (SAFE-006 depth) — no double-free / path-local free

- **Match Own free:** Result/Option pattern payloads (string, slice, map, Err
  string, struct Own fields) free at arm exit unless moved into the match result.
- **Bind-scope free:** Own free records attach to the binding’s scope, not a
  nested if/match arm (fixes early free of outer muts like `out = b` in `if`).
- **Move vs clone on store / arm value:** live registered Own **moves**; aliases
  and field/index borrows **clone** (no double-free of one buffer by two freers).
- **Alias mut freer flag:** `let mut out = path` emits `out__own`; free is
  `if (out__own) …` so path-insensitive free never frees a still-aliased
  caller/param buffer when a reassign arm is not taken.
- **Path-local early-return free:** free only names whose bind scope is still
  active; rebind `own_bind_scope` when sequential arms reuse `let blob`; clear
  arm freer flags on arm exit.
- Evidence (ASan): `match_own_free_test`, `double_free_guard_test`,
  `early_return_path_free_test`, `own_branch_regress_test`; leba `main.mko` build.

### Package integrity (PR #5 hardening)

- V2 digest format with reserved `PACKAGE.sha256` name
- Registry verification integrated into build-time dep resolution
- `collect_program_inputs` propagates verification errors
- Legacy unversioned digests remain readable

### Other

- String slice return allowed for params (str_slice always clones)
- Channel element type inference from field receivers
- Merged PRs #5, #6, #7

## 0.2.5 — 2026-07-19

**mako0.2.5** (`CARGO_PKG_VERSION`). 357 Mako tests + 75 Rust tests, 0 failures.

### Memory safety audit

- 10 codegen ownership bugs fixed (return-from-field clone, consumed-argument
  transfer, arena scope suppression, stack-view boxing in Result/Option,
  Ok/Err/Some transfer_own_on_return, struct-borrow from indexing, string array
  reassign shallow-free, save/restore own_drop_live across if-branches, source
  temp moved on reassign, consumed-arg restricted to known functions)
- Full suite passes under AddressSanitizer with zero errors
- Proven regression test: `own_branch_regress_test` fails on pre-fix compiler,
  passes on fixed compiler (verified both directions)

### Package integrity (PR #4 + hardening)

- Immutable publication: reject same name+version republish
- PACKAGE.sha256 content digest computed in staging before atomic rename
- Digest verified on resolution — tampered packages block dependency resolution
- Fail closed on missing digest (deleted = rejected)
- Staged manifest revalidation before publication
- `makori pkg seal` for legacy package migration (TOFU)
- Lockfile content_hash as independent trust anchor
- Scoped package names, symlink rejection, input validation

### LSP v0.5.0

- Hover with real type info (fn signatures, struct definitions, inferred types)
- Inlay hints (inferred types on let bindings without annotations)
- Signature help with ParameterInformation objects

### Infrastructure

- Per-test timeout (60s default, MAKO_TEST_TIMEOUT_SECS override)
- ASan + UBSan + GCC CI jobs added
- Windows CI corrected (valid test paths, core subset)
- Installer: `tar --no-same-owner`, graceful read-only shell RC handling
- Release tarballs normalized (`--owner=0 --group=0`)

### Documentation

- Removed all language comparisons and overstated claims
- Explicitly marked as experimental/alpha
- No unverified performance claims
- Test categories documented (core vs soft-fallback vs live integration)
- Repo description and website meta updated for honesty

## 0.2.4 — 2026-07-18

**mako0.2.4** (`CARGO_PKG_VERSION`).

Soundness and efficiency release after 0.2.3: memory-safe drops by construction,
stack POD array lits, closed SAFE/RT residuals, build-time lockfile verification.

### Soundness (SAFE / RT)

- **Always-on release bounds** (SAFE-001); ownership categories in the language
  spec (SAFE-002).
- **Owning slice/map free** at scope exit, reassign, break/continue, return
  transfer + materialize-before-free (SAFE-003/004/006); nested `[][]T`
  free-on-reassign via `*_release_replaced` (no shared-inner UAF).
- **`string_view`** surface + `str_as_view` / `str_to_owned` (SAFE-005); owning
  strings free on reassign/scope exit.
- **`?` early-return** frees live owns (SAFE-006).
- **Capture matrix** for kick/fan (SAFE-008); arena/slice escape rejects
  (SAFE-007); CMap gate (SAFE-009); concurrency memory model (SAFE-010).
- **RT-001…006:** crew cancel; opt-in `sched_set_workers` pool +
  `mako_spawn_blocking`; channel take-send ownership; census; select stress seed.
- **Struct Own free:** deep free of string/slice fields on drop.

### Speed

- Stack POD array literals (`cap==0` views); empty slices allocate nothing.
- Escape heapify (`mako_*_array_to_owned`); cold free (`MAKO_UNLIKELY`).

### Packages

- Build-time verification of locked dependencies (PR #3): content hashes,
  verified snapshots, fail-closed merge.

### Other

- Complete TLS certificate chains (`SSL_CTX_use_certificate_chain_file`).
- Field/index mut roots; empty `[]` lit; chained slice index assign.

Tests: `string_view_test`, `struct_own_drop_test`, `sched_pool_test`,
`capture_matrix_test`, `channel_ownership_test`, `nested_arr_drop_test`,
`try_drop_test`, `string_drop_test`, `stack_array_lit_test`, `own_drop_*`,
`pkg::` unit suite.

## 0.2.3 — 2026-07-18

**mako0.2.3** (`CARGO_PKG_VERSION`).

Security patch after 0.2.2: fail-closed JWT JSON/JWKS parsing, safer JWT
sign/verify resource handling, dual-stack HTTP listen, and docs for the
verified HTTPS contract.

### JWT / JWKS

- **Strict JSON value skip** — numbers, `true`/`false`/`null`, objects, and
  arrays with depth limiting; reject trailing junk after a complete object.
- **JWKS fail-closed** — malformed JSON and unknown primitives no longer skip
  as harmless metadata (`jwt_verify_jwks` returns 0).
- **`jwt_sign` / `jwt_verify`** — payload size cap, HMAC length checks, free
  signature buffers on all exit paths.

### HTTPS / listen

- Dual-stack HTTP listen via the shared TCP backlog helper (wildcard binds).
- TLS live tests use free ports and assert SNI listeners bind.

### Docs

- Document verified HTTPS vs cleartext `http_*`, OIDC, and JWT SNI contracts.

## 0.2.2 — 2026-07-18

**mako0.2.2** (`CARGO_PKG_VERSION`).

Security and packaging patch after 0.2.1: concurrent-safe multi-cert SNI,
verified TLS hostnames, HTTPS/OIDC client helpers, JWT RS256/JWKS verify, and
SHA-256 package lock integrity.

### TLS / SNI

- **Copy-on-write SNI sets** — `tls_server_sni_add` rebuilds and swaps the full
  certificate set under the server mutex so accept callbacks never see a
  half-updated table.
- **`tls_server_sni_update` / `tls_server_sni_remove`** — strict replace and
  remove of named SNI certificates (exact or `*.example.com` wildcards).
- **Hostname verification** — when peer verify is enabled, client connect sets
  `X509_VERIFY_PARAM_set1_host` from the SNI hostname.

### HTTPS / OIDC / JWT

- **`https_request` / `https_get` / `https_post`** — TLS HTTP client with optional
  CA PEM path and timeout; `https_last_status` / `https_last_header` for the
  last response.
- **`oidc_discovery` / `oidc_token`** — OpenID Connect discovery document and
  token endpoint helpers over HTTPS.
- **`jwt_verify_rs256` / `jwt_verify_jwks`** — strict base64url JWT signature
  verification with PEM public keys or JWKS JSON.

### Packaging

- **Lockfile integrity v2** — deterministic SHA-256 digests over package sources;
  `pkg install` fails closed on mismatch (from 0.2.1 tip merges).

### Prior tip notes (0.2.1 and earlier)

See sections below for generics, stdlib-in-Mako, and match safety.

### v0.1.10 — Deepen generics

- **Package lock integrity v2** — manifests and recursive `.mko` sources are
  hashed with deterministic SHA-256 digests over normalized relative paths.
  `pkg install` now verifies every reused lock entry and fails closed on source
  changes and missing, modified, or unreadable content. Malformed lockfiles,
  unsafe serialized paths, and unreadable transitive manifests are rejected;
  legacy v1 locks require an explicit `pkg update`.
- **Multi-certificate TLS SNI** — `tls_server_sni_add` preloads exact and
  left-most wildcard certificate contexts. Exact names win, then the longest
  wildcard suffix; malformed/duplicate hostnames and invalid key pairs fail
  closed. Selection is synchronized for concurrent accept loops.
- **Cross-target artifact verification** — Windows GNU PE32+, x86-64/ARM64
  Linux musl static ELF, WASI WebAssembly, and Intel macOS Mach-O outputs are
  checked for target architecture in CI. Windows-GNU cross builds no longer
  collide with MinGW's `clock_gettime`/`nanosleep` declarations, and WASI uses
  explicit portability fallbacks for unsupported POSIX process APIs.
- **Stdlib surface gate** — all 71 checked-in stdlib package files are
  type-checked in the claims gate; fixed stale `slog` and boolean-print wrappers.

- **Multi-statement lambda bodies** — lambdas can now contain `let` bindings,
  assignments, `if`/`else`, `while` loops, and nested control flow. Previously
  only single expressions were supported. Enables real callbacks in stdlib.
- **`mut self` on methods** — `on Type { fn m(mut self) { self.field = v } }`
  passes the receiver by pointer so mutations persist in the caller. Enables
  real iterators and any method that modifies state.
- **Generic enum variant disambiguation** — multiple instantiations of the
  same generic enum (e.g. `MyBox[int]` and `MyBox[string]`) no longer collide
  on shared variant names. Qualified lookup uses return type context to resolve
  the correct instantiation in both type checker and codegen.

### v0.2.1 — Safety & correctness

- **Match exhaustiveness** — compiler error when match arms don't cover all
  enum variants, Option (Some/None), Result (Ok/Err), or Bool (true/false).
  Extended to generic enums via `Type::Named` resolution.
- **Match guards** — `pattern if condition => body`. Guard condition combined
  with pattern into single if-condition. `Some(n) if n > 10 => "large"`.
- **Fix: guarded arms no longer exhaust** — `Some(n) if n > 10` alone does not
  cover all `Some`; missing unguarded arm was a compile-time hole that aborted
  at runtime (`non-exhaustive match`).
- **Fix: `Some(struct)` / nested struct match** — track struct payload names for
  builtin `Some`/`Ok` so `match o { Some(Point { x, y }) => … }` codegen unboxes
  the heap payload correctly (was treating it as `int64_t`).
- **Fix: SQL pool double-release** — `Pool.release` ignores duplicate idx.
- **Fix: HTTP router longest path match** — prefer longer path prefixes over
  first-registered shorter ones.
- **JSON `escape_str`** — also escapes `\b` `\f` and other C0 controls as `\u00XX`.
- **Use-after-move detection** — 48 test cases verify that `hold` values
  produce compiler errors on use after move, partial moves, moves across
  control flow branches (break/continue/if).
- **Compile-time race detection** — mutation of locals while kicked tasks may
  use them is flagged as a compiler error.

### v0.2.0 — Stdlib in Makori

- **io package** (`std/io`) — `StringReader` with `read(mut self)` advancing
  position, `ByteWriter` with `write(mut self)` appending bytes, `drain()`
  reads to completion. Written in Makori, not C wrappers.
- **collections** (`std/collections/stack.mko`) — `IntStack`, `StrStack`,
  `IntQueue` with `push`/`pop`/`enqueue`/`dequeue` using `mut self`. Returns
  `Option` for empty cases. Queue auto-compacts on dequeue.
- **context** (`std/context`) — `Context` struct with `background()`,
  `with_timeout(ms)`, `with_deadline(ms)`, `with_cancel()`, `done()`,
  `err()`, `remaining()`. Deadline propagation and cancellation.
- **encoding/json** (`std/encoding/json`) — `ObjectBuilder` and `ArrayBuilder`
  for constructing JSON incrementally. `set_string`/`set_int`/`set_bool`/
  `set_null`/`set_raw` with proper escaping. Parser wrappers for extraction.
- **net/http** (`std/net/http`) — `Request`/`Response` types, `Router` with
  `add()`/`match_route()` for method+path routing, `text_response`/
  `json_response`/`html_response` constructors.
- **database/sql** (`std/database/sql`) — `Pool` with `acquire()`/`release()`
  slot management, `begin_tx`/`commit_tx`/`rollback_tx` transaction helpers.

### Channels

- **`chan_len` / `chan_cap` on any `chan[T]`** — type-check accepts struct,
  tuple, enum, and string channels (not only `chan[int]`). Runtime helpers
  `mako_chan_ptr_len` / `mako_chan_ptr_cap` and `mako_chan_str_len` /
  `mako_chan_str_cap` back the pointer and string rings.
- **`chan[tuple]` codegen** — `TypeExpr::Tuple` and generic `chan[T]` forms
  register correctly in `chan_ptr_elems` so len/cap and ptr helpers stay
  consistent with `chan[Struct]`.

## 0.1.9 — 2026-07-16

**mako0.1.9** (`CARGO_PKG_VERSION`).

Patch after 0.1.8: **generic types**, **interface bounds**, and seed **iterator /
mutable-closure** infrastructure — the foundation for writing the stdlib in Makori.

### Generics

- **Generic structs** — `struct Pair[T] { a: T, b: T }`, multi-param
  `struct Triple[A, B] { … }`. Monomorphized at compile time to one C struct
  per concrete instantiation (`Pair__int`, `Pair__string`, …).
- **Generic enums** — `enum MyBox[T] { Val(T), Nothing }` with match on
  monomorphized variants.
- **Generic functions returning / accepting generic types** — e.g.
  `fn make_pair[T](a: T, b: T) -> Pair[T]`.
- **Nested generics** — `Box[Pair[int]]` and multi-instantiation in one unit.

### Interface bounds

- **`fn f[T: Iface](…)`** — type parameters may name a structural interface
  bound; call sites check method sets (`on T { fn m… }` satisfies `Iface`).
- Negative: `examples/bad/generic_bound_fail.mko` rejects types that lack
  required methods.

### Iterator protocol (seed)

- Types with a `Type_next` method returning `Option[…]` participate in
  `for … in` codegen.
- **Limitation:** by-value `self` does not mutate the outer iterator; loops that
  only return `Some(self.current)` without advancing will not terminate.
  Prefer explicit mut patterns until mut-self iterators land.

### Mutable closures (seed)

- Codegen detects assignments to captured locals and routes them through a
  heap cell (`malloc` + pointer in env).
- Existing by-value captures and struct captures remain supported.
- Full multi-statement mutable lambdas remain residual polish.

### Docs / packaging

- Roadmap rewritten around 0.1.9 → 1.0 themes; `ROADMAP_IMPL.md` is the
  implementation plan for agents.
- Tests: `generic_*_test`, `iterator_test`, `mutable_closure_test`.

## 0.1.8 — 2026-07-16

**mako0.1.8** (`CARGO_PKG_VERSION`).

Patch after 0.1.7: **speed-first** runtime and codegen wave — hashing, strings,
channels/select, HTTP table scale, and compiler allocation cuts. Memory-safety
and concurrency correctness retained (or tightened) on every change.

### Speed optimizations

- **wyhash replaces FNV-1a** — map hashing now processes 8 bytes at a time
  instead of byte-by-byte. 4-8x faster for string-keyed maps on typical
  workloads. Uses 128-bit multiply mixing (hardware `__uint128_t` where
  available, portable fallback elsewhere).
- **Stack-based f-string builder** — string interpolation (`f"..."`) uses a
  256-byte stack buffer instead of two heap allocations (struct + buffer).
  Short interpolated strings (routes, log lines, error messages) never touch
  the allocator.
- **Compile-time constant folding** — integer binary expressions with literal
  operands (`1 + 2`, `flags & 0xff`, `size > 0`) are folded at compile time.
  No runtime code emitted for arithmetic on constants.
- **Zero-copy string comparisons** — `x == "literal"` and `x != "literal"` use
  `mako_str_view` for the literal side (zero allocation, points directly into
  read-only data). Extends to `str_eq`, `str_has_prefix`, `str_has_suffix`,
  `str_contains`, `match` arm string patterns, and `print("literal")`.
  Previously every string literal in these contexts allocated via
  `malloc + memcpy`.
- **Codegen `want_map` lookup** — demand-driven monomorph checks use a joined
  key set instead of allocating `String` pairs on every call. Cuts thousands
  of heap allocations during compilation of map-heavy programs.
- **Codegen `emit_line`** — hot emission paths write with `format_args!` into
  the output buffer (no intermediate `String` per line).
- **HTTP connection table scaled** — `MAKO_HTTP_CONN_MAX` raised from 32 to
  1024. Active connection count tracked via atomic counter instead of O(n)
  linear scan.
- **HTTP header interning optimized** — length-bucketed `switch` dispatch
  replaces sequential string comparison. Headers of non-matching length are
  skipped without any comparison.
- **`select` condvar wakeup** — channel `select` waits on a shared condition
  variable instead of 2 ms nanosleep polling. Send/close notify waiters for
  near-zero wakeup latency (50 ms max wait slice covers race windows).

### Memory safety & concurrency

- **Channel `cap` lock-free** — `chan_cap()` no longer takes the mutex to read
  an immutable field. Removes unnecessary contention on high-throughput
  channel workloads.
- **Slice append aliasing safety** — append grow path correctly uses
  `malloc + memcpy` (not `realloc`) to preserve sub-slice interior pointer
  safety. `realloc` on a sub-slice's aliased pointer is undefined behavior.

### Bug fixes

- **`http_active_connections` always returned 0** — the atomic active-count
  added with the 1024-slot connection table was never incremented/decremented
  on accept/close. Live transitions now go through `mako_http_conn_set_live`,
  which keeps the counter in sync. Graceful-shutdown drain paths can rely on
  a correct count again.
- **msgpack test expectations** — fixed `TestBinaryFormatSeeds` to match
  spec-compliant compact encoding (positive fixint, uint8, int8) instead of
  expecting always-64-bit format.

### Storage / domain P0–P4 product surface

**P0 — first-class handles + bloom rebuild**
- Domain handles (`Bloom`, `PageMan`, `Predict`, `MultiMap`, …) map to real C
  pointers (params / returns / struct fields), not `int64_t`.
- `bloom_clear` resets bits without free/new.

**P1 — range · multi-value · string keys**
- Range buffer grows (TLS 128 → heap up to 65 536); `range_cap`.
- Iterator: `range_rewind` / `range_next` / `range_key` / `range_val`.
- `MultiMap` multi-value ordered map (`multimap_put` / `get_all` / `range`).
- String keys: `bloom_add_str` / `bloom_maybe_str`, `btree_put_str` /
  `get_str` / `range_str`, `str_hash64`.

**P2 — durable sidecars**
- `btree_save` v2: magic `MBT2` + FNV checksum (legacy v1 load still works).
- `pman_write_page` / `pman_read_page` (full 4 KiB bulk).

**P3 — ergonomics**
- `str_slice_ci_index` / `str_slice_ci_starts`, `builder_write_slice`.
- `file_append2` / `file_append3` (writev multi-record flush).
- Domain registry: `domain_reg_put_*` / `get_*` / `del` (int slots for handles).

**P4 — extras**
- `sst_build8` / `sst_build_n` (N≤8 pairs without C arrays).
- Profile JSON schema remains `mako.profile_samples.v1` (stable).

Tests: `TestDomainHandleFieldsAndFns`, `TestDomainStoragePolishP0toP4`.

## 0.1.7 — 2026-07-15

**mako0.1.7** (`CARGO_PKG_VERSION`).

Patch after 0.1.6: binary codecs (CBOR/MessagePack/Avro), list combinators,
GraphQL/protobuf packages, named timezone offsets.

### Avro · GraphQL package · protobuf package · TZ offsets

- Avro binary: long/bool/null/string/array[long] encode·decode (`std/encoding/avro`).
- GraphQL: is_query, operation_name, request_vars, has_field, data2 (`std/graphql`).
- Protobuf package wrappers over wire helpers (`std/encoding/protobuf`).
- Named fixed offsets (`time_offset_named` UTC/EST/PST/JST/…) + `time_format_offset`.
- Tests: `avro_graphql_tz_test`.

### CBOR + MessagePack + list combinators

- MessagePack encode/decode: int/bool/nil/string/`[]int` (binary + hex helpers).
- CBOR encode/decode: int/bool/null/text/array[int] + `cbor_type`.
- List combinators: take/drop/zip/find/count/any/all, map_add/mul, filter_lt/gt,
  fold_add/mul, take_while_lt (int mono-style).
- Packages: `std/encoding/msgpack`, `std/encoding/cbor`; collections wrappers.
- Tests: `cbor_msgpack_test`.

## 0.1.6 — 2026-07-15

**mako0.1.6** (`CARGO_PKG_VERSION`).

Patch after 0.1.5: YAML/TOML encoding packages, plugin product, rich collections,
full time + syscall, unicode/utf8 depth.

### YAML + TOML encoding

- YAML: get string/int/bool, has, keys, list items, pair/merge encode.
- TOML: flat + `[section]` get, int/bool/float, encode pairs/sections.
- Packages: `std/encoding/yaml`, `std/encoding/toml`.
- Tests: `yaml_toml_test`.

### Plugin product · rich collections · full time · full syscall

- **Plugin product:** live dylib load/call (ping/echo/version), host log callback,
  find-by-name, reload, manifest artifact parse, `plugin_info_json`,
  `std/plugin` package; `plugin_product_test` compiles a real plugin with `cc`.
- **Rich collections:** set ops, min-heap, lock-free ring, sum/min/max/concat/
  fill/range/binary_search; expanded `std/collections`.
- **Full time:** UTC calendar (`time_date` / year…weekday), RFC3339 parse/format,
  local format, duration helpers, trunc/add/sub; `std/time` + `time_full_test`.
- **Full syscall:** portable OS surface (pid/uid/host/uname/pipe/dup/read/write/
  access/chmod/symlink/rlimit/…); `std/syscall` + `syscall_full_test`.

### Full unicode + utf8 package

- UTF-8: encode/decode at offset, last-rune, full_rune, rune_start, valid_rune,
  constants (`rune_error` / `rune_self` / `max_rune` / `utf_max`).
- Unicode UCD seed: `unicode_is_*` categories, case (`to_lower`/`to_upper`/
  `to_title`/`simple_fold`), `unicode_is(prop, r)` (same tables as `\p{…}`).
- Packages: `std/unicode`, expanded `std/unicode/utf8`.
- Tests: `unicode_full_test`.

### List[T] + richer collections

- `List[T]` / `List<T>` aliases `[]T` with correct codegen for element types.
- List helpers: new/push/pop/get/len/clear/insert/remove (int + string).
- Stack peek + queue pop; `slices_reverse_strs` / `slices_unique_strs` /
  `strings_index` / `strings_copy`.
- Package: expanded `std/collections`.
- Tests: `collections_list_test`.

### Plugin as rich package

- Host: name/version/kind/path/abi, alive/count/max_slots, last_error,
  close_all, free_string copy-out, 16 slots.
- Package: `std/plugin` (open/call/close + meta + hot-reload wrappers).
- Tests: `plugin_package_test` (+ residual plugin seeds).

## 0.1.5 — 2026-07-15

**mako0.1.5** (`CARGO_PKG_VERSION`).

Patch after 0.1.4: package-per-directory, unbuffered rendezvous channels,
Go-style implicit interfaces, actor int payloads, const-fn depth (match /
while / for / break·continue / strings / string `const fn`), error chain peel,
and `fallthrough`.

### Const fn string params / returns

- `const fn f(s: string) -> string` and mixed int/string params.
- Int-returning const fns may bind string locals (`len_greet`).
- Typecheck validation uses dummy `""` / `0` for params by type.
- Tests: `TestConstFnString` in `const_fn_test`.

### Const string seed

- `const S = "…"` string constants; `+` / `str_concat` at const time.
- `str_len` / `len` and `==` / `!=` / `str_eq` fold to ints.
- Runtime uses of string consts emit `mako_str_from_cstr("…")`.
- Tests: `TestConstString` in `const_fn_test`.

### Const-fn break / continue

- Bare `break` / `continue` fold in const `while` / `for` / C-style `for`.
- C-for `continue` still runs the post clause (Go/C semantics).
- Labeled break/continue not folded in const (error with hint).
- Tests: `TestConstFnBreakContinue` in `const_fn_test`.

### Const-fn for loops

- Const `for i in n` / `for i in range n` (count 0..n-1).
- Const C-style `for init; cond; post` (let/assign init + post).
- Same 100k iteration cap as const while.
- Tests: `TestConstFnFor` in `const_fn_test`.

### Const-fn depth (match · while)

- Const `match` on ints: literals, `a \| b`, `_`, binding patterns.
- Const `while` with `let`/`assign` (capped at 100k iterations).
- Mirrored in typecheck fold and codegen const env.
- Tests: `TestConstFnMatch` · `TestConstFnWhile` in `const_fn_test`.

### Actor int message payload seed

- `receive Inc(delta)` / `receive Set(v: int)` — one int payload per message.
- Packing: high 16 bits tag, low 48 bits signed payload (`actor_pack` /
  `actor_msg_tag` / `actor_msg_payload`).
- Constructors: `Counter_Inc()` → pack(tag, 0); `Accum_Add(10)` → pack(tag, 10).
- Tests: `TestActorIntPayload` · `TestActorPackHelpers` in `actor_test`.

### Implicit interface method sets (Go-like)

- Types that define `on T { fn m… }` or free `fn T_m(self T, …)` implement
  interface `I` when signatures match — no `on T : I` required.
- Vtable / coercion also resolve `Concrete_method` (alongside `I_method` /
  `I_Concrete_method`).
- Test: `iface_implicit_test.mko`.

### Package-per-directory · unbuffered rendezvous channels

- **Package-per-directory:** all non-test `.mko` files in a package dir merge as
  one unit (same `pack` name enforced). Path deps and `pull` qualify after the
  full merge so cross-file calls rewrite correctly.
- **Entry merge:** compile/check/test of `main.mko` / `lib.mko` / `*_test.mko`
  (and dirs with `mako.toml`) pull sibling units; flat demo dumps stay single-file.
- **Unbuffered channels:** `chan_new(0)` / `chan_open[T](0)` true rendezvous —
  send waits until recv takes; `try_send` only succeeds with a waiting receiver.
  `chan_cap` reports `0`. Int / string / pointer channels.
- Tests: `pkg_per_dir_test` · `chan_rendezvous_test` · example `examples/pkg_per_dir`.

### Seeds & syntax (error chain · fallthrough)

- **Richer error chain seed:** `error_unwrap` / `error_root` / `error_as_tag` /
  `error_has_tag` (Go `errors.Is` / unwrap / tag style on wrap chains).
- **`std/errors`:** `unwrap` / `root` / `as_tag` / `has_tag` aliases.
- **`fallthrough`:** Go dual keyword; last statement of a `switch` `case` merges
  the next arm body (`fallthrough_test`).
- **IDENTITY** errors track → 100%; dual-form checklist ~94%.
- Tests: `error_chain_test.mko` · `fallthrough_test.mko`.

## 0.1.4 — 2026-07-15

**mako0.1.4** (`CARGO_PKG_VERSION`).

Patch release after 0.1.3: language zero-copy string regions, storage polish,
observability/debugger seeds, packaging dry-runs, comptime `if` fold, and
product-path seeds (DAP stdio, profile-serve, live plugin reload).

### Product-path seeds (DAP stdio · profile-serve · live plugin reload · soft FB)

- **DAP:** `mako dap --stdio` Content-Length loop; more commands (scopes/variables/step/breakpoints).
- **Profile service:** `mako profile-serve --port N --max-requests K` continuous HTTP seed.
- **Live dylib reload:** `hot_reload_plugin_watch` / `poll` / `call` / `close` / `swaps`.
- **Soft window FB:** `gfx_window_fill` / `set_pixel` / `get_pixel` / `pixels`.
- **CI:** `.github/workflows/product-seeds.yml` packaging + cross-compile dry-run.

### Comptime depth · hot-reload depth · prediction seed

- **const fn:** comparisons (`== < <= > >=`), `&&`/`||`/`!`, statement `if`/`else`,
  and `if`-expressions fold at compile time (`const_fn_test`).
- **Hot reload:** `hot_reload_note_swap` / `swap_count` / `stamp` / `status_json`.
- **Netcode:** `predict_*` client prediction service seed (input + reconcile).

### DAP dispatch · profile HTTP · cross-target dry-run

- **`dap_handle_request` / `dap_request_seq`** — one-shot DAP request dispatch.
- **CLI:** `mako dap --request '…'` (or stdin) prints a seed response.
- **Profile HTTP seed:** `profile_http_route("/debug/pprof/text|json")` ·
  `profile_pprof_http_body` (app owns the TCP listener).
- **Cross-target:** `scripts/cross-target-seed.sh` lists FreeBSD/RISC-V triples;
  `.github/workflows/cross-target-seed.yml` dry-run.

### Residual roadmap seeds (DAP · pprof · packaging · domain · interop)

- **DAP JSON:** `dap_initialize_response` / `dap_stopped_event` / `dap_threads_response` /
  `dap_request_command` (adapter helpers; lldb remains DWARF path).
- **pprof-text:** `profile_samples_pprof_text` · per-sample `tid` ·
  `profile_sample_thread_count`.
- **Packaging:** `packaging/windows/mako.wxs` · `package-msi-seed.sh` ·
  `package-notarize-seed.sh` · `publish-homebrew-tap-seed.sh` ·
  `publish-winget-seed.sh` · `.github/workflows/package-seed.yml`.
- **Domain:** `gfx_poll` / `gfx_backend_name` · `gpu_metal_ok` / `cuda_ok` /
  `vulkan_ok` stubs · `snap_diff` / `snap_apply_delta` · `netcode_*`.
- **Interop / reload:** `plugin_open` / `plugin_call` / `plugin_close` ·
  `ffi_abi_name` · `hot_reload_unwatch` / `hot_reload_watch_count`.
- Tests: `residual_seeds_test.mko` (+ extended domain/profile tests).

### Sampling CPU profiler seed

- `profile_sample_clear` / `once` / `start` / `stop` / `count` / `len`
- `profile_sample_cpu_us` / `profile_sample_wall_ns` / `profile_samples_json`
- Cooperative stack capture always; POSIX `SIGPROF` + `setitimer(ITIMER_PROF)` when available
- Tests: `examples/testing/profile_sample_test.mko`

### Debugger · OTLP · installer · actor/interface seeds

- **Debugger depth:** source-line soft BPs (`debug_line_bp_*`), frame stack
  (`debug_push/pop_frame` / `debug_frames_json`), async parent ids on tasks,
  optional SIGTRAP (`debug_trap_enable`), combined `debug_snapshot_json`.
- **OTLP:** `trace_export_otlp_pb` (minimal protobuf wire) · `otlp_http_export` /
  `otlp_export_traces_json|pb` · `http_request_ct` (Content-Type).
- **Installer:** doctor validates manifest schema/version/prefix; Windows
  `install.ps1` writes `mako.install.v1`; matrix `DOCTOR_STRICT=1` option.
- **Actors:** `Name_spawn_cap(n)` · **Interfaces:** `on Concrete : Iface { … }`
  desugars to `Iface_Concrete_method`.
- Tests: `fn_drop_debug_test`, `observability_depth_test`, `actor_test`,
  `iface_on_iface_test`.

### Storage polish seeds (bloom · range · page manager)

- **Bloom filter:** `bloom_new` / `add` / `maybe` / `len` / `free` — int64 keys,
  fixed bitset, no false negatives.
- **Ordered range scans:** `btree_range` / `sst_range` (inclusive lo..hi) fill a
  TLS buffer; read with `range_len` / `range_key_at` / `range_val_at` (cap 128).
- **Disk page manager:** `pman_open` / `alloc` / `set` / `get` / `sync` / `pages` /
  `reads` / `writes` / `close` — 4 KiB file-backed pages (superblock + user pages).
- Tests: `TestBloomFilter`, `TestBtreeAndSstRange`, `TestDiskPageManager`.

### Core string region ops (no substring alloc)

- Builtins: `str_slice_eq` / `str_slice_ci_eq` / `str_slice_contains` /
  `str_slice_index` / `str_at_eq` / `str_byte_at` — operate on `s[off:off+len]`
  without allocating a substring.
- General-purpose: parsers, CSV/path/config scanners, text search, any hot path
  that would otherwise allocate `s[i:j]` only to compare or search.
- Tests: `examples/testing/str_slice_zc_test.mko`.

### Zero-copy SIP views (hot path)

- `sip_header_view` / `sip_body_view` / `sip_method_view` + `sip_view_len` /
  `offset` / `eq` / `ci_eq` / `contains` / `copy` (TLS last-view; no malloc on view).
- One-shot: `sip_header_eq` / `sip_header_ci_eq` / `sip_header_contains` /
  `sip_method_eq` — no TLS, no alloc.
- First-line contiguous value only (folds still use owned `sip_header_n`).
- Tests: `TestSipZeroCopyViews`, `TestSipZeroCopyHotLoop` (20k compares).

### Adversarial hardening (SIP NAT + SDP + SQL)

- **Preserve `;maddr`** in `via_fix_source` (only strip received/rport) — RFC 3261 §18.2.2.
- **SDP rewrite:** `sdp_replace_connection_addr` upgrades `IP4`↔`IP6` with the new address.
- **SQL arity:** ignore `$`/`?` inside single-quoted string literals.
- Extra adversarial coverage in `sip_test` (maddr+fix_source, v4→v6 rewrite).

### SDP (RFC 4566) proxy surface

- Media-level parse: `sdp_media_formats`, `sdp_media_connection`/`_addr` (inheritance),
  `sdp_media_attr`, `sdp_media_direction` (default sendrecv).
- Session: `sdp_origin_addr`, `sdp_timing`, `sdp_connection_is_ip6`.
- Proxy rewrite: `sdp_replace_connection_addr`, `sdp_replace_media_port`,
  `sdp_set_media_direction`.
- Build: `sdp_build_audio` (IP6), `sdp_build_av`, `sdp_attr_candidate`.
- Tests: `TestSdpProxyRewrite`.

### SIP NAT full support (RFC 3261 §18.2 + RFC 3581)

- **UAC:** `sip_via_value_rport` — bare `;rport` for symmetric response routing.
- **Ingress:** `sip_via_fix_source` / `sip_msg_fix_top_via` — if `rport` present,
  set `received=src` and `rport=src_port`; else if sent-by ≠ source, set `received` only.
- **Response next-hop:** `sip_via_response_host` (maddr > received > sent-by),
  `sip_via_response_port` (rport value > sent-by port > 5060/5061),
  `sip_via_response_addr`, `sip_msg_response_*`.
- Inspect: `sip_via_has_rport` / `sip_via_rport` / `sip_via_received` / `sip_via_maddr` /
  `sip_via_transport`.
- Tests: `TestSipRfc3581ViaRewrite`, `TestSipRfc3261ReceivedOnly`, `TestSipRfc3581UacAndMsg`,
  `TestSipViaMaddrAndDefaultPort`, IPv6 response addr.

### SIP proxy library positioning

- Documented as the **platform built-in SIP library for proxies** (not a demo seed).
- **`std/sip`** expanded: full proxy surface re-exports (`insert_via`, `strip_via`,
  `via_value_nat`, `digest_response_ha1`, framing, auth challenges, …).
- Prefer pack names in apps to avoid shadowing free `sip_*` builtins.

### SIP RFC compliance polish (3261 / 3581)

- **Via:** force `z9hG4bK` magic cookie; uppercase transport; IPv6 `[addr]:port`
  sent-by; `via_host`/`via_port` parse brackets.
- **RFC 3581:** `via_add_received` strips prior `;rport`/`;received` then rewrites
  (no duplicate bare `;rport`); `via_value_nat` orders `;received` then `;rport`.
- **Record-Route:** `<sip:…;transport=…;lr>`; IPv6 host brackets; lowercase transport.
- **Compact:** `Content-Encoding` ↔ `e`.
- Tests: `TestSipRfc3581ViaRewrite`, `TestSipViaIpv6`.

### SQL bind arity · SIP proxy production surface

- **SQL bind arity:** `sql_exec_str4` uses `mako_sql_placeholder_arity` (max `$N` / `?`
  count). Empty `""` is a real bind value — no more stripping trailing empties
  (fixes Postgres “supplies 1 parameters, requires 2”).
- **`sql_query_str2` / `str3` / `str4`:** multi-arg string queries (same arity rules).
- **SIP ownership:** hot paths use non-owned name literals (`MAKO_SIP_LIT`); framing
  without extra header-buffer copies; compact header aliases; stress test.
- **Proxy helpers:** `sip_insert_via` / `sip_strip_via` / `sip_via_value_nat` /
  `sip_via_add_received` / `sip_via_host` / `sip_via_port` / `sip_record_route` /
  `sip_prepend_header`.
- **Digest HA1:** `sip_digest_response_ha1`, `sip_www_authenticate`,
  `sip_proxy_authenticate`.
- **Framing / To-tag:** `sip_first_message_len`, `sip_ensure_to_tag`,
  `sip_reply_with_to_tag`.
- Docs: GameUDP multi-worker pattern; sip_* shadowing note.
- Tests: `sql_str4_empty_bind_test`, `sql_query_str_multi_test`, `sip_test`,
  `sip_digest_ha1_test`.

### Multi-level LSM · page-backed btree

- **LSM levels:** `levels[3]` L1–L3 SSTs; `lsm_compact_down` promotes/merges L1→L2→L3;
  `lsm_sst_levels` / `lsm_level_len(level)`.
- **Page B-tree:** `pbtree_new` / `put` / `get` / `len` / `pages` / `free` — nodes stored
  in `MakoPage` slots (split/grow).
- Tests: `TestLsmMultiLevel`, `TestPageBTree`.

### Storage polish · hot reload seeds

- **LSM compact:** `lsm_compact(l, path)` merges L0 run (+ prior L1 SST) into a new
  sorted SST, truncates the run; `lsm_compactions` / `lsm_flushes` counters.
- **Crash recovery:** `store_recover_wal(s, w)` replays `P,k,v` / `D,k` WAL records.
- **Hot reload:** `file_mtime_ns`, `hot_reload_watch`, `hot_reload_changed` (mtime slots).
- Tests: `domain_tracks_test` (`TestLsmCompact`, `TestStoreRecoverWal`, `TestHotReloadWatch`).

## 0.1.3 — 2026-07-14

**mako0.1.3** (`CARGO_PKG_VERSION`).

Runtime trust, observability, language ergonomics (closures, f-strings),
storage/domain seeds (no SIPREC/WebRTC), packaging polish, and docs.

### Storage product depth

- **`btree_save` / `btree_load`** — persist ordered KV snapshot to disk.
- **SST:** `sst_build4` / `sst_get` / `sst_len` / `sst_free` (sorted run + binary search).
- **Page cache:** `pcache_new` / `pcache_get` / hits·misses (16-slot LRU).
- **MVCC GC:** `mvcc_gc(min_ts)` / `mvcc_live`.
- **SIMD seed:** `simd_dot_i64_4` / `simd_sum_i64_4`.
- Tests: `storage_depth_test`.

### Domain tracks batch (no SIPREC/WebRTC)

- **B-tree** `btree_new` / `put` / `get` / `len` / `free` (fanout 8).
- **LSM** memtable + run WAL: `lsm_new` / `put` / `get` / `flush` / `attach_run`.
- **MVCC** multi-version get by read ts: `mvcc_*`.
- **Rollback ring** for multiplayer: `rollback_push` / `get` / `restore_slot0`.
- **Graphics soft:** `gfx_window_*`, `gfx_shader_compile`, `gfx_asset_size`,
  `audio_mix`, `physics_step_*`.
- **AI depth host:** RoPE helpers, `kv_cache_*`, `gemm2x2`, `f32_to_f16_bits`.
- **Debug frame:** `debug_set_loc` / `debug_file` / `debug_line` / `debug_frame_json`.
- **Packaging notes:** `package-msi-notes.md`, `package-macos-notarize-notes.md`.
- Runtime: `mako_domain.h`. Tests: `domain_tracks_test`.

### P4 storage depth · game snapshot seeds

- **Hash index:** `hindex_new` / `put` / `get` / `del` / `len` / `free`.
- **Transactional store:** `store_*` with begin/commit/rollback + optional WAL.
- **Snapshots:** `snap_encode*` / `snap_predict` / `snap_reconcile`.
- Tests: `store_index_test`.

### P3 packaging · ShareInt capture · debug locals

- Page/WAL storage seeds · ShareInt closure capture · debug locals/BP registry.
- Packaging: deb/rpm scripts, winget seed, Homebrew formula, validate-matrix.
- Docs: STDLIB / BUILTINS domain tables.

### Language · observability · runtime trust (since 0.1.2)

- Capturing closures (`MakoFn` + env) · string/struct/ShareInt captures · kick Send.
- Auto `fn_drop` on scope exit; kick moves capture env.
- f-string format flags (`+` `#` `-` `0`, hex/oct/bin, float e/f/g).
- OTLP/HTTP JSON export · profile snapshot · stack_trace · crash_report · PGO/LTO.
- P1: portable timeouts · crew first_err · detach · actor state.
- First-class fns · field defaults · tuple chans · struct update (earlier unreleased).

## 0.1.2 — 2026-07-14

**mako0.1.2** (`CARGO_PKG_VERSION`).

### Codegen — demand-driven map monomorphs

- **Used-only emission** for map/bag/slice/tuple/chan monomorph helpers.
  Collects `map[K]V` types from the program AST, then emits only those
  `(key, val)` pairs — not the full N² named-key × bag grid.
- Fixes large-pack monomorph blowup (hundreds of MB–GB of unused `MakoMapK_*` /
  `opt_*` / `arr_*` helpers) so large packs stay roughly O(used maps).
- Nested-map value tags (depth-2/3) and `[]T` bag-array deps still resolve
  correctly when those shapes are actually used.

### Language — Option/Result fields in map tuples

- **`map[K](Option[T], U)`** / **`(U, Option[T])`** / **`(Result[T,E], U)`** and
  same-leaf bag pairs; **`Option[chan[T]]`** × scalar; **`(chan[T], Option[int])`**;
  named-struct bag × int.
- Tuple lits materialize bag ctors for mono tags; map set layout-casts
  compatible `MakoTup_*` (e.g. `None` → `opt_int` retagged to map’s bag leaf).
- Type checker propagates expected tuple element types so `None` / `Ok("…")`
  refine under map assignment.
- Tests: `map_tuple_bag_test`.

### Language — nested bag slices as map values

- **`map[K][]Option[Option[T]]`** / **`[]Option[Result[T,E]]`** /
  **`[]Result[Option[T],E]`** / **`[]Result[Result[T,E],E]`** (scalar, struct,
  channel leaves) — tags `arr_opt_opt_*` / `arr_opt_res_*` / `arr_res_opt_*` /
  `arr_res_res_*`.
- **`map[K]Option[[]Option[T]]`** / **`Result[[]Option[T],E]`** /
  **`Option[[]Result[T,E]]`** / **`Result[[]Result[T,E],E]`** — tags
  `opt_arr_opt_*` / `res_arr_opt_*` / `opt_arr_res_*` / `res_arr_res_*`.
- Array-lit tag inference peels nested `Some`/`Ok` for channel and struct
  payloads.
- Tests: `map_nested_bag_slice_test`.

### Language — mixed bag nests as map values

- **`map[K]Option[Result[T,E]]`** / **`Option[Result[chan[T],E]]`** /
  **`Option[Result[Option[T],E]]`** — tags `opt_res_*` / `opt_res_opt_*`.
- **`map[K]Option[Option[Option[T]]]`** (triple Option, incl. channels) —
  `opt_opt_opt_*`.
- **`map[K]Result[Option[Option[T]],E]`** / **`Result[Result[T,E],E]`**
  (incl. channels) — `res_opt_opt_*` / `res_res_*`.
- Bag monomorphs for scalar / chan / named struct leaves; match unbox propagates
  Result Ok metadata (struct names, nested Option chains) from map temps.
- Tests: `map_option_result_nested_test`.

### Language — nested `Option[Option[…]]` map values + struct-chan 3-tuples

- **`map[K]Option[Option[T]]` / `Option[Option[chan[T]]]`** and
  **`map[K]Result[Option[chan[T]],E]`** — tags `opt_opt_*` / `res_opt_*`.
- **Fix:** `peek_expr_c_ty` treats `Some`/`None`/`Ok`/`Err` as bag C types so
  nested Option metadata is not clobbered (bare `Option[Option[int]]` match).
- **Struct-channel 3-tuples** — `map[K](chan[Point], int, int)` (and mid/last).
- Tests: `map_nested_option_chan_test`.

### Language — 3-tuples with channel fields as map values

- **`map[K](chan[T], U, V)`** and channel in the other two slots —
  `(U, chan[T], V)`, `(U, V, chan[T])` over core channel kinds × scalar pairs.
  Unpack `let c, a, b = t` propagates channel metadata.
- Tests: `map_tuple_chan3_test`.

### Language — `[][]chan[T]` and `(chan[T], scalar)` map values

- **`map[K][][]chan[T]`** — nested channel-slice values (`arr_arr_chan_*`).
- **`map[K](chan[T], U)` / `(U, chan[T])` / `(chan, chan)`** — 2-tuples with
  channel handles (int/bool/float/string/struct × scalars). Tuple lits refine
  float/struct channel mono tags from local metadata; unpack propagates
  send/recv kinds.
- Tests: `map_chan_nested_slice_tuple_test`.

### Language — nested channel bags (`[]Option[chan]` / `Option[[]chan]`)

- **`map[K][]Option[chan[T]]` / `map[K][]Result[chan[T],E]`** — bag-element
  slices of channels (`arr_opt_chan_*` / `arr_res_chan_*`).
- **`map[K]Option[[]chan[T]]` / `map[K]Result[[]chan[T],E]`** — optional /
  fallible channel-slice values (`opt_arr_chan_*` / `res_arr_chan_*`).
- Some/Ok array-lit tagging refined for channel payloads.
- Tests: `map_option_chan_nested_test`.

### Language — `Option[chan[T]]` / `map[K]Option[chan]` / `Result[chan]`

- **Channel bags** — `Option[chan[T]]`, `Result[chan[T],E]`, and as map values
  (`map[string]Option[chan[int]]`, `map[int]Result[chan[string],string]`, named
  keys, float/struct channels). Some/Ok store channel handles via `mako_some_ptr`
  / `mako_ok_ptr`; match unboxes with send/recv metadata.
- Tags `opt_chan_*` / `res_chan_*`. Tests: `map_option_chan_test`.

### Language — `map[K][]chan[T]`

- **Slices of channels as map values** — e.g. `map[string][]chan[int]`,
  `map[int][]chan[string]`, `map[string][]chan[Point]`, named keys.
  Tags `arr_chan_*`; also enables standalone `make([]chan[T], n)` / `append`
  / array lits of channel handles. Float/struct channel metadata propagates
  on slice index.
- Tests: `map_slice_chan_test`.

### Language — nested maps depth 3

- **`map[K]map[K2]map[K3]V`** — three-level nested maps (scalar mid/leaf cores;
  named keys allowed on the outer map). Shallow `maps_*` (pointer identity on
  mid maps). Depth 4+ still rejected.
- Tests: `map_depth3_test`.

### Fix — CI: Windows mutex, nested named-key maps, int-lit array types

- **`session_cancel` mutex** — lazy-init instead of `PTHREAD_MUTEX_INITIALIZER`
  so Windows CRITICAL_SECTION shims compile (was failing every Windows test).
- **`parse_map_k_slice_val`** — if `_map_` is the leftmost separator, defer to
  nested-map parse (`map[Point]map[string][]int` no longer misread as slice).
- **Array lits** — untyped int literals inhabit `[]byte` / `[]int64` / `[]int32` /
  `[]int8` when the element type is expected (annotated lets / casts).

### Language — `map[K]chan[T]` channel values

- **Channel pointers as map values** — e.g. `map[string]chan[int]`,
  `map[int]chan[string]`, `map[bool]chan[float]`, `map[string]chan[Point]`,
  named struct/enum keys. Tags `chan_int` / `chan_string` / `chan_float` /
  `chan_bool` / `chan_Struct`; values are channel pointers (missing key → nil).
  Full get/set/`maps_*`/range/comma-ok; float and struct-channel metadata
  propagates on lookup so `.send`/`.recv` still type-correct.
- **Fix:** clear `chan_float` / `chan_ptr_elems` per function so float/struct
  channel metadata does not leak across functions that reuse local names.
- Tests: `map_chan_test`.

### Security — SCRAM proof compare

- **`crypto.scram_verify_proof`** — uses `const_eq` when comparing the recovered
  StoredKey (was language `==`). Docs: STDLIB / SECURITY / BUILTINS / book ch07 /
  `llms-full.txt` aligned to the real `crypto.scram_*` core API (no fictional
  `scram_client_first` / SASL framing helpers).

### Language — map tuples with Struct/Enum + homogeneous 4-tuples

- **`(Struct|Enum, scalar)` / reverse / `(T,T)`** map values; tags use C mono
  names (`MakoEnum_Color`) so they match `Expr::Tuple` emission.
- **Homogeneous 4-tuples** — `map[K](int,int,int,int)` (and string/float/bool);
  no full 4^4 monomorph grid.
- Tests: `map_tuple_struct_test`.

### Language — `map[K]Option[map[…]]` / `map[K]Result[map[…],E]`

- **Bags of maps as map values** — e.g. `map[string]Option[map[string]int]`,
  `map[int]Result[map[string]int,string]`, struct-valued inner maps, named
  outer keys. Tags `opt_map_*` / `res_map_*`; Some/Ok store map pointers;
  match unbox registers map C types. Fixed named-key parse so `opt_map_…`
  is not misread as a nested-map value.
- Tests: `map_option_of_map_test`.

### Language — `map[K](T, U[, V])` tuple values

- **Tuple map values** — monomorphized `MakoMapS_tup_int_int*`, etc. for
  scalar 2- and 3-tuples over int/string/float/bool keys × same bases. Named
  keys supported. Values stored by value; get/set/`maps_*`/comma-ok.
  Unpack: `let t = m[k]; let a, b = t` (`let a, b = m[k]` is comma-ok, not
  tuple unpack — same as Go).
- Tests: `map_tuple_test`.

### Language — `map[K]Option[[]T]` / `map[K]Result[[]T,E]`

- **Bags of slices as map values** — `map[string]Option[[]int]`,
  `map[int]Result[[]string,string]`, named keys/payloads. Tags `opt_arr_*` /
  `res_arr_*`; Some/Ok heap-box slice headers (existing path). Match on `m[k]`
  registers slice kinds. Fixed named-key parse so `opt_arr_int` is not split on
  inner `_arr_`. Zero-cost monomorphs; bag eq is pointer identity for boxed
  slices (same as Option[map]).
- Tests: `map_option_of_slice_test`.

### Language — `map[K][]Option[T]` / `map[K][]Result[T,E]`

- **Bag-element slices as map values** — monomorphized `MakoMapS_arr_opt_int*`,
  etc. Full get/set/`maps_*`/range; match on `m[k][i]`. Zero-cost: reuses
  `MakoArr_opt_*` / `MakoArr_res_*` already used by `[]Option` / bag-map
  `maps_values`. Equality uses `mako_eq_option_int` / `mako_eq_result_int`.
- Tests: `map_option_slice_test`.

### Security — at-rest, limits, cancel, mTLS, SCRAM cbind

- **Encryption at rest** — `seal_at_rest` / `open_at_rest` (AES-128-GCM,
  `nonce||ct||tag`) and `seal_file_at_rest` / `open_file_at_rest`.
- **Configurable limits** — `limits_new(mem, time_ms, max_conns)` with try/release
  mem & conn slots, `limits_check_time`, inspect helpers.
- **Remote session cancellation** — `session_cancel_token` / `session_cancel` /
  `session_cancelled` / `session_cancel_clear` (process-local registry; share
  token over the wire).
- **Node mTLS** — `tls_server_new_mtls(cert, key, client_ca)`,
  `tls_client_new_mtls(ca, client_cert, client_key)`, `tls_unique(conn)`.
- **SCRAM channel binding** — `scram_gs2_header`, `scram_cbind_b64`,
  `scram_client_final_without_proof` (classic `c=biws` + PLUS-style headers).
- Tests: `security_residuals_test`. Docs: SECURITY.md.

### Language — `[]Option[T]` / `[]Result[T,E]`

- **Bag element slices** — `make([]Option[int], 0, n)`, `append`, index get/set,
  range, and annotated literals `[Some(1), None]`. Same for `Result[T,E]` and
  string/float/bool/Struct payloads. Reuses monomorphized `MakoArr_opt_*` /
  `MakoArr_res_*` (also used by `maps_values` on bag maps). Match on `xs[i]`
  registers Some/Ok kinds; append/index-assign push expected types for bare
  `None` / `Err`.
- Tests: `option_result_slice_test`.

### Docs — howto & book collections surface

- **[howto/10-collections.md](docs/howto/10-collections.md)** — full hands-on guide
  (slices, map key/value grid, sets/groups, nested maps, bag values,
  `Option[map]` / `Result[map]`, `[]map`, `maps_*`, test index).
- **Book** — ch03 map grid + nested/bag examples; ch05 Option/Result×maps;
  ch14 cookbook collections recipes; ch15 appendix map kinds table; ch00/ch10
  cross-links. How-to index, ERGONOMICS, GUIDE, LANGUAGE point at the new guide.

### Language — `map[K]Option[T]` / `map[K]Result[T,E]`

- **Bag values on maps** — `map[string]Option[int]`, `map[int]Result[string,string]`,
  `map[Point]Option[int]`, etc. Values are stored by value (`MakoOptionInt` /
  `MakoResultInt` monomorphs `MakoMapS_opt_int*`, `MakoMapI_res_string*`, …).
  Full surface: get/set/`len`/`has`/`delete`, comma-ok, range, `maps_*`.
  Missing key → zero bag (`None` / `Err("")`). Match on `m[k]` registers
  Some/Ok payload kinds for nested arms.
- **Index-assign expected type** — `m[k] = None` / `Some(x)` / `Ok(x)` / `Err(e)`
  push the map value type as `current_expected` so bare `None` is not
  `Option[int]` when the map holds `Option[string]`.
- Payloads: int/string/float/bool/Struct/Enum. Keys: int|string|float|bool|Struct|Enum.
- Tests: `map_option_result_test`.

### Fixes — `Option[map[K]V]` and annotated `None`/`Some`

- **`let o: Option[map[…]] = None`** — annotation is pushed as `current_expected`
  before checking the init, so bare `None` no longer defaults to `Option[int]`.
- **`Some(map)` / `Ok(map)` codegen** — any `MakoMap*` uses `mako_some_ptr` /
  `mako_ok_ptr`. Match unbox tracks concrete map C types (`MakoMapFI*`,
  `MakoMapBI*`, monomorphized maps, …) not only SI/II/SS. Inferred
  `Some(m)` / `Ok(m)` derive kind + C type from the argument.
- Tests: `option_map_test` (float/bool keys, SI/II/SS, Result map).
- **`[]map[K]V` and `map[K][]map[K2]V`** — slices of map pointers (`MakoArr_map_string_int`,
  …) with make/append/index/range; maps whose values are those slices. Deduped
  nested-arr emission. Tests: `slice_map_test`.

### Fixes — struct eq/hash with composite fields

- **`mako_eq_*` / `mako_hash_*` for structs** — fields that are slices
  (`MakoIntArray`, `MakoArr_*`, …) or map/channel pointers no longer use
  `==` or `(int64_t)` casts (invalid C). Eq/hash use buffer identity
  (`.data` + `.len`) or pointer identity. Unblocks real engine packs
  (e.g. a `Table` with `[]int` + `map[int]int`) after `pull`.
- **`Option` / `Result` / enum struct fields** — same helpers no longer
  emit aggregate `==` or int casts. Runtime `mako_eq_option_int` /
  `mako_hash_option_int` / `mako_eq_result_int` / `mako_hash_result_int`
  (and float-result variants) plus `mako_eq_MakoEnum_*` for enum fields.
  Unblocks `lang_residuals_test` (`WrapOpt` with `Option[int]`) and
  `map[WrapOpt]` / `map[WrapRes]` keys.
- Tests: `struct_slice_fields_test`, `lang_residuals_test`.

### Language — pack-qualified types & multi-return of structs

- **Pack-qualified types** — annotations and return types accept `eng.Table`
  (parsed as the import-mangled name `eng__Table`). Same surface as
  `eng.table_new()` calls.
- **Pack-qualified struct lits & patterns** — `eng.Point { x: 1, y: 2 }`,
  positional `eng.Point { 1, 2 }`, and `match p { eng.Point { x, y } => … }`.
- **Pack-qualified enums** — construct/match `eng.Red`, `eng.Green(n)`,
  `eng.Color.Red`, `eng.Color.Green(n)` (pack alias must not be a value binding).
- **Maps of structs** — `map[int]Point` / `map[string]Point` (and pack types
  e.g. `map[int]eng.Table`): get/set, `len`/`has`/`delete`, comma-ok, `range`.
  Codegen monomorphizes like `[]Struct` (`MakoMapI_*` / `MakoMapS_*`).
- **Struct map keys** — `map[Point]int` / `map[Point]string` / `map[Point]float`
  (and pack keys e.g. `map[eng.Table]int`): monomorphized `MakoMapK_T_i|s|f*`,
  field-wise `mako_eq_T` / `mako_hash_T`.
- **`map[Struct]Struct`** — monomorphized `MakoMapK_Key_vVal*` (second pass after
  all `[]T` helpers); pack types work as key and/or value.
- **`map[K]bool` + `[]bool`** — set-style maps (`MakoMapIB*` / `SB*` / `FB*` /
  `MakoMapK_T_b*`) and bool slices (`MakoBoolArray`): make, append, index, slice,
  range, `maps_*`.
- **`map[bool]V`** — bool keys for int/string/float/bool/Struct values
  (`MakoMapBI*` / `BS*` / `BF*` / `BB*` / `MakoMapB_T*`).
- **Enum maps + `[]Enum`** — `map[K]Enum`, `map[Enum]V`, `map[Enum]Enum`,
  `map[Struct]Enum`, `map[Enum]Struct`, and `[]Enum` with make/append/index.
  Enum keys use `mako_hash_MakoEnum_*` / field-wise eq; unit variants fully
  zero payload slots.
- **Nested slices `[][]T`** — monomorphized outer arrays of slice headers
  (`MakoArr_arr_int` / `arr_string` / … / `arr_Struct`): literals, make,
  append, index, range, sub-slice.
- **`map[K][]T`** — maps with slice values (`MakoMapI_arr_int*`, …) for scalar
  keys × int/string/float/bool/byte/Struct/Enum slices; full get/set/`maps_*`.
- **`map[Struct|Enum][]T`** — named keys with slice values (`MakoMapK_Point_arr_int*`,
  …): same surface as scalar-key slice maps (get/set/len/has/delete, comma-ok,
  range, `maps_*`). Values may be `[]int|[]string|[]float|[]bool|[]byte|[]Struct|[]Enum`.
- **Nested maps `map[K]map[K2]V`** — depth-2 only (inner value must not be a map).
  Outer keys: int|string|float|bool|Struct|Enum; inner maps any previously supported
  leaf map. Values are map pointers (missing → nil); `maps_clone` / `maps_equal` are
  shallow (pointer identity). Tests: `map_nested_test`.
- **`map[K][][]T`** — maps with nested-slice values (`MakoMapS_arr_arr_int*`, …)
  for scalar and named keys × `[][]int|[][]string|[][]float|[][]bool|[][]Struct|[][]Enum`.
  Full get/set/range/`maps_*`. Tests: `map_nested_slice_test`.
- **`map[K]map[K2][]T` / `[][]T`** — nested maps whose values are slice maps
  (e.g. `map[string]map[string][]int`, `map[Point]map[string][]int`,
  `map[string]map[int][][]int`). Leaf specs include slice-value monomorphs;
  parse disambiguates `…_map_…_arr_…` from plain slice values.
  Tests: `map_map_slice_test`.
- **`len` on nil SI/II/SS maps** — `mako_map_{si,ii,ss}_len` treat NULL as 0 (matches
  other map kinds and nested-map zero values).
- **`make(chan[T], n)`** — same element set as `chan_open[T](n)`: int family,
  string, float, bool, **named structs** (incl. pack types).
- **`maps_*` overloads** — `maps_keys` / `values` / `clear` / `clone` / `equal` /
  `copy` work for SI/II/SS, **float-value maps**, struct-value maps, and
  **struct-key** maps.
- **`map[int]float` / `map[string]float`** — full get/set/len/has/delete,
  comma-ok, range, `maps_*` (`MakoMapIF*` / `MakoMapSF*`).
- **Float map keys** — `map[float]int`, `map[float]string`, `map[float]float`
  (`MakoMapFI*` / `FS*` / `FF*`). `+0`/`-0` unify; all NaNs share one key.
- **`map[float]Struct`** — monomorphized `MakoMapF_T*` (incl. pack types).
- **Structural struct equality** for `maps_equal` on struct maps (string
  fields compare by content, not pointer identity).
- **`==` / `!=` on structs and enums** — uses generated `mako_eq_Type` /
  `mako_eq_MakoEnum_*` (field-wise; string content; enum tag + payload).
- **Multi-return of structs** — `let a, b = f()` and tuple match no longer
  force non-primitive tuple elements to `int64_t`. Element C types are taken
  from the registered `MakoTup_*` field list, so local structs and pack-
  prefixed structs (`eng__Table`) unpack correctly.
- Tests: `pack_types_test`, `tuple_struct_test`, `map_struct_test`,
  `map_struct_key_test`, `map_float_test` (float values + float keys),
  `chan_make_struct_test`, `struct_eq_test`; lib `examples/pack_types_lib.mko`.
- Docs: LANGUAGE_SPEC, GUIDE §4b/§4c slices+maps, BUILTINS `maps_*` +
  `chan_open`, ERGONOMICS (maps/slices short path), LANGUAGE, STATUS,
  GO_SYNTAX_CHECKLIST, book ch03/ch15, llms.txt / llms-full.txt.

## 0.1.1 — 2026-07-13 (HTTP/2 production + free safety + CI)

Patch release for production edge stability and CI green. `makori version` reports
**mako0.1.1** (`CARGO_PKG_VERSION`).

### Fixes — HTTP/2 frame size (mako-lang.com)

- **TLS HTTP/2 large responses** — `mako_tls_h2_reply_200` / `404` (and client DATA)
  split bodies into ≤16384-byte DATA frames (`SETTINGS_MAX_FRAME_SIZE` default).
  A single ~19 KiB homepage frame caused browsers to report
  `net::ERR_HTTP2_FRAME_SIZE_ERROR` on https://mako-lang.com/.
- **`http2_data_frame` auto-split** — same rule for raw builders and gRPC helpers;
  `END_STREAM` only on the last frame. `http2_response*` shares that path.
- Tests: `TestHttp2DataFrameSplit`, `TestHttp2ResponseLargeBodySplit`.

### Fixes — empty-string free safety

- Empty-string **singleton** must not be raw-`free`d. Broader use of
  `mako_str_free` in HTTP/2, SIP, WS, reflect, slog, net, cache, proxy forward
  headers/body, `maps_clear_si`, and zip close (avoids `free(): invalid pointer`
  / SIGABRT on macOS).
- Keep raw `free(arr.data)` for int/float/byte arrays (not the string singleton).

### Fixes — CI / portability

- **Windows / cross** — `mako_tcp_shutdown` uses Winsock `SD_*`; `mako_log.h`
  uses platform CRITICAL_SECTION shims + lazy mutex init (no raw `pthread.h`).
- **`game_udp_bind`** — bind `0.0.0.0` (IPv4 any); `"*"` dual-stack IPv6 broke
  IPv4-only game UDP tests.
- **Tests** — ignore `SIGPIPE` so proxy races do not abort under TSan.
- **`http_request` type** — register builtin so client API typechecks.
- **`std/fmt`** — lowercase `int` / `bool` / `float` / `hex` / `dec` aliases.

### Ops / docs

- **mako-lang.com edge** — deploy script and docs for edge TLS `:443` → site
  `:8090` (HTTP/1.1 ALPN until multi-stream H2 is solid on the edge).
- README / LANGUAGE_SPEC version lines match **0.1.1**.

## 0.1.0 — 2026-07-13 (intern + chan take + proxy splice)

### Speed / memory

- **HTTP interning** — common header names and Content-Type values are static
  views; `respond_json` uses interned `application/json; charset=utf-8` (no malloc
  for the type string). Request fill still zero-copy views into `conn.raw`.
- **`chan_str_send_take` / `chan_str_try_send_take`** — move ownership of a string
  into a `chan[string]` without cloning; default `ch.send(s)` still clones (safe).
  Try-send always consumes the temporary (frees on full/closed).
- **Proxy `tcp_fd_copy`** — Linux splice uses 256 KiB chunks + `F_SETPIPE_SZ`;
  Apple/FreeBSD sendfile for regular file→socket before userspace pump (macOS
  declares `sendfile` when `_POSIX_C_SOURCE` would hide it).
- **`http_parse` free safety** — replace raw `free` of default empty fields with
  `mako_str_free` so the empty-string singleton is not freed.
- Tests: `map_take_http_test.mko`, `chan_string_test.mko`, `proxy_edge_test.mko`

## 0.1.0 — 2026-07-13 (map take + HTTP zero-copy)

### Speed / memory

- **`map_si_set_take` / `map_ss_set_take`** — move string keys (and ss values) into
  maps without cloning; default `m[k]=v` still clones (safe).
- **map_ss rehash** — moves owned keys/vals (no clone/free thrash).
- **HTTP zero-copy** — method/path/body/Host/UA/Content-Type are views into the
  connection `raw[]` buffer after a single request copy; header locate via
  `find_header_view` (no intermediate header buffer).
- Tests: `examples/testing/map_take_http_test.mko`

## 0.1.0 — 2026-07-13 (speed audit: release hot path)

### Performance

- **Release bounds default fixed** — `makori build --release` no longer forces
  `MAKO_BOUNDS_ALWAYS` (was silently taxing every index). Opt in with
  `--bounds always` or `[profile.release] bounds_checks = "on"`.
- **Empty string singleton** — `""` / zero-len clone avoids `malloc`; `mako_str_free`
  skips the singleton (safe for map key/value free).
- **Map load ~75%** — fewer rehashes; `MAKO_LIKELY` on map set/get and slice append.
- Bench gate still **PASS** (≤2× baseline on fib/slice/map microbenchmarks).

## 0.1.0 — 2026-07-13 (UUID/ULID + speed/safety)

### UUID / ULID (POD Copy IDs — no GC on the value)

- **v4 / v5 / v7** — `uuid_v4`, `uuid_v5(ns, name)` (SHA-1), `uuid_v7` (unix-ms ordered)
- **Namespaces** — `uuid_ns_dns` / `url` / `oid` / `x500`
- **Format/parse** — string, upper, URN, braces, 32-hex, raw `uuid_bytes` / `uuid_from_bytes` (hard-fail length)
- **Inspect** — `uuid_version`, `uuid_variant`, `uuid_cmp`, `uuid_check`
- **ULID** — `ulid_new` / `ulid_string` / `ulid_parse` / `ulid_timestamp_ms` (same 16-byte POD)
- **Copy + Send** — `Uuid` is Copy (NLL re-read, crew kick heap-boxed pack)
- Pack: `std/uuid` · tests: `examples/testing/uuid_test.mko` (9 tests)
- **Speed gate** — `./scripts/bench-gate.sh` PASS (fib/slice/map ≤2× baseline threshold)

## 0.1.0 — 2026-07-13 (language residuals wave 41)

### Ok(Some) · exotic `?` · race stack · tracing GC · UCD/PCRE depth

- **Non-generic Result[Option[T]]** — param/annotated-let nest metadata; `Ok(Some(v))` codegen
- **Exotic `?`** — Option? in Result[T,string] → Err("None"); Result? in Option → None on Err
- **Race model** — Send/Sync helpers; per-kick capture stack (join pops); field/index writes checked
- **Tracing GC** — `gc_root` / `gc_unroot` / `gc_link` / `gc_mark` / `gc_root_count`; mark-from-roots collect
- **PCRE/UCD** — `\P{…}`, `\X`, `\h`/`\H`, `\R`, `\N`; Alnum/Word/Space/… properties
- **Test harness** — `load_test_package` + test codegen honor nearest `mako.toml` (`gc = true`)
- Tests: `lang_residuals_test.mko`, `examples/testing/gc_app/gc_trace_test.mko`

## 0.1.0 — 2026-07-13 (language residuals wave 40)

### Race / Send / NLL / patterns / stability / GC / reflect / JPEG / Unicode

- **Deep Send** — `kick` accepts Option/Result/tuple of sendables, deep-POD structs,
  and enums with sendable fields; Option/Result heap-boxed across spawn
- **Static race seed** — mutate mut Option/Result/tuple captures before `join` → hard error
- **NLL** — richer const-bool folds (`true == true`); multi-label break tests
- **Patterns** — nested variant patterns (typecheck); struct field patterns `Point { x, y }`
- **API stability** — `#[stable]`, `#[deprecated("msg")]` (call sites hard-error)
- **Optional GC** — `gc_alloc` / `gc_collect` / `gc_live` with `[package] gc = true`
  (forbidden when `systems = true`)
- **Reflect** — Option/Result/array/map fields in `reflect_value_of`
- **JPEG baseline Huffman** — `jpeg_encode_gray_baseline` / `jpeg_is_baseline_huff`
- **Unicode** — `\p{Lu}` / `\p{Ll}` / `\p{Lo}` / `\p{ASCII}` / `\p{Any}` / `\p{Assigned}`
- Tests: `lang_residuals_test.mko`, `nll_multi_label_test.mko`, `api_stable_test.mko`,
  bad: `deprecated_call`, `race_mut_after_kick`

## 0.1.0 — 2026-07-13 (hex / decimal / bases)

### Numeric format & parse (all common bases)

- **Format** — `format_int_dec` / `hex` / `hex_upper` / `hex_prefix` / `hex_pad`,
  `format_int_bin` / `oct` / `format_int_base(n, 2..36)` / `format_pad`
- **Parse** — `parse_int_hex` / `bin` / `oct` / `base` / `auto` (`0x` `0b` `0o`)
- **Sprintf int** — `fmt_sprintf_d("%#08x", n)`, `fmt_sprintf_dd("%d %b", a, b)`
- Packs: `std/strconv`, `std/fmt` · tests in `fmt_print_test.mko`

## 0.1.0 — 2026-07-13 (fmt / print packages)

### Go-style `fmt` and `print`

- **Sprintf** — `fmt_sprintf`…`4`, verbs `%s %v %d %q %x %X %%`, plus
  `fmt_sprintf_d` / `fmt_sprintf_f`
- **Sprint / Sprintln** — space-join; trailing newline variants
- **Print / Println / Printf** — stdout (print without forced newline)
- **Eprint / Eprintln / Eprintf** — stderr
- **Errorf** — format error strings
- Packs: `std/fmt`, `std/print` · tests: `fmt_print_test.mko` · demo: `fmt_demo.mko`

## 0.1.0 — 2026-07-13 (Go-style templates)

### Template language (`text/template` / `html/template`)

- **Engine** — `tmpl_new` / `tmpl_data_*` / `tmpl_execute` / `tmpl_html_execute`
- **Actions** — `{{.key}}`, `{{if}}/{{else}}/{{end}}`, `{{range}}`, `{{with}}`,
  `{{define}}` / `{{template}}`, comments, `len`/`upper`/`lower`/`html`/`printf`
- **HTML mode** — auto-escapes interpolations (`tmpl_html` / `tmpl_html_execute`)
- Packs: `std/text/template`, `std/html/template`
- Tests: `examples/testing/template_test.mko` · demo: `examples/template_demo.mko`
- Legacy `template_execute` / `html_template_*` still work

## 0.1.0 — 2026-07-13 (Email / SMTP package)

### Code email from Makori

- **Message builder** — `mail_msg_*`: From/To/Cc/Bcc, subject, text+HTML
  multipart/alternative, attachments (base64), custom headers, Date/Message-ID
- **SMTP session** — `smtp_new` → connect → EHLO → STARTTLS → AUTH PLAIN →
  MAIL/RCPT/DATA (dot-stuffing) → QUIT; `smtp_last_reply` / `last_code`
- **One-shot** — `smtp_send_msg(host, port, user, pass, msg, use_tls)`
- **Mock SMTP** — `smtp_mock_start` / `serve_once` / `last_message` for e2e
  programming without an external MTA
- Packs: `std/net/mail`, `std/net/smtp` · demos `mail_program.mko`, `send_mail.mko`
- Tests: `examples/testing/mail_smtp_test.mko` (includes full send e2e)

## 0.1.0 — 2026-07-13 (MHA + quant GGUF + BPE)

### Deeper local AI

- **`gpu_mha_f32`** — multi-head attention over `[seq, H·D]` Q/K/V
- **GGUF quant** — `model_load_gguf` dequantizes **Q4_0** and **Q8_0** → f32
- **BPE** — `tok_load_bpe` / `tok_load_merges` / `tok_encode_bpe`
- Tests: `ai_depth_test.mko` (MHA, quant fixture, BPE)

## 0.1.0 — 2026-07-13 (GGUF + transformer kernels + tokenizer)

### Local AI depth for real models

- **GGUF** — `model_load_gguf` loads F32/F16 tensors (quantized types skipped)
- **Transformer kernels** — `gpu_gelu_f32`, `gpu_silu_f32`, `gpu_layernorm_f32`,
  `gpu_transpose_f32`, `gpu_attention_f32` (scaled dot-product, 1 head)
- **Tokenizer seed** — `tok_new` / `tok_load_json` / `tok_load_lines` /
  longest-match `tok_encode` / `tok_decode`
- Still not a full LLaMA runtime — compose layers + load weights in Makori
- Tests: `examples/testing/ai_depth_test.mko` · fixtures `tiny.gguf`,
  `tiny_vocab.json`

## 0.1.0 — 2026-07-13 (local models: existing weights + your own)

### Work with existing models *or* program your own

| Path | Surface |
|------|---------|
| Hosted APIs | `llm_*` (unchanged) |
| **Local weights** | `model_*` + `gpu_*` |

- **`model_new` / `model_set_f32` / tensor introspect** — named f32 tensors on a device
- **`model_load_safetensors`** — Hugging Face safetensors (F32 + F16→f32)
- **`model_save` / `model_load`** — native `.makomodel` for models you author
- **`model_linear_f32`** — dense + bias; `hf=1` for PyTorch `[out, in]` weights
- Compose real nets in Makori (MLP demo); not a full transformer/GGUF runtime yet
- Tests: `model_weights_test.mko` · fixture `tiny_linear.safetensors` ·
  `examples/model_mlp.mko`

## 0.1.0 — 2026-07-13 (GPU AI building blocks)

### GPU seed oriented for AI (not graphics)

North star: **compose inference/training ops in Makori** on multi-vendor GPUs.

- **OpenCL** — NVIDIA / AMD / Intel ICDs + macOS Apple GPU; **host** fallback
- **AI kernels (f32, row-major)** — `gpu_matmul_f32`, `gpu_relu_f32`,
  `gpu_bias_add_f32`, `gpu_saxpy_f32`, `gpu_softmax_rows_f32`, `gpu_sum_f32`
  plus elementwise add/mul/scale/fill
- Dense sketch: `matmul → bias_add → relu` (covered in tests)
- Not a full ML framework (no autograd, no model formats) — primitives only
- Tests: `examples/testing/gpu_seed_test.mko`

## 0.1.0 — 2026-07-13 (GPU OpenCL multi-vendor)

### GPU / accelerator seed (OpenCL + host)

Portable compute for **NVIDIA, AMD, Intel** (OpenCL ICDs) and **macOS** (Apple
OpenCL → GPU), with **host** CPU fallback when no driver:

- **Auto-link** — `-DMAKO_HAS_OPENCL` + `-framework OpenCL` (macOS) or
  `-lOpenCL` (Linux/Windows when headers/ICD found); opt out `MAKO_NO_OPENCL=1`
- **Device** — `gpu_device_open` prefers GPU; `gpu_device_name` / `vendor` /
  `is_gpu` / `backend`; `gpu_opencl_ok`; `gpu_set_prefer_host` for CI
- **Buffers + f32 kernels** — same API on OpenCL or host (`add`/`mul`/`scale`/`fill`)
- Not graphics / user shaders / Metal-native yet (OpenCL covers macOS GPUs today)
- Tests: `examples/testing/gpu_seed_test.mko`

## 0.1.0 — 2026-07-13 (GPU compute seed)

### GPU / accelerator seed (host path)

Initial host-only seed (superseded by OpenCL multi-vendor above).

## 0.1.0 — 2026-07-13 (WebSocket RFC 6455 complete)

### WebSocket production surface

- **Frames** — text/binary/ping/pong/close; 7/16/64-bit lengths (cap 16 MiB);
  FIN + continuation reassembly; RSV rejected
- **Masking** — client→server always masked; server→client unmasked; auto-pong
  uses the correct mask direction
- **Close** — status code + reason; `ws_last_close_code` after close frame
- **Client** — `ws_client_connect` (Happy Eyeballs TCP + upgrade),
  `ws_client_recv`, `ws_client_send_{text,binary,ping,close}`
- **Server** — `ws_accept` / `ws_recv` / `ws_send_*` / `ws_echo` / `ws_echo_once`
- **Status** — `ws_last_opcode`, `ws_last_fin`, `ws_last_status` (0/-1/-2/-3/-4)
- Tests: `examples/testing/ws_api_test.mko` (handshake helpers + loopback e2e)

## 0.1.0 — 2026-07-13 (IPv6 + Happy Eyeballs)

### Networking dual-stack

- **`tcp_listen` / `tcp_listen_addr`** — IPv4, IPv6, dual-stack (`*`/`""` → `::` +
  `IPV6_V6ONLY=0` when supported; fallback IPv4)
- **`tcp_connect` / `tcp_connect_timeout`** — `getaddrinfo(AF_UNSPEC)`, AAAA/A
  interleave, **Happy Eyeballs** racing (default 250ms stagger via
  `tcp_set_he_delay_ms`)
- **Accept / peer / local** — `sockaddr_storage`; IPv6 shown as `[addr]:port`
- **UDP** — IPv6 bind/send/recv for explicit v6 hosts; `udp_bind("*")` remains
  IPv4 for compatibility
- **`tcp_connect_nb`** — first resolved v4/v6 address (nonblocking)
- Tests: `examples/testing/net_ipv6_he_test.mko`

## 0.1.0 — 2026-07-13 (LLM stream / embeddings / retry)

### LLM programming depth

- **`llm_chat_stream`** — true HTTPS SSE read loop; accumulates deltas; returns
  synthetic chat JSON for `llm_content`
- **`llm_chat_retry`** — exponential backoff on 429 / 5xx / connect / rate_limit
- **`llm_is_error` / `llm_error_message` / `llm_should_retry` / `llm_last_status`**
- **Embeddings** — `llm_embed_body`, `llm_embeddings`, `llm_embed`,
  `llm_embedding_dim`, `llm_embedding_json` (OpenAI-compatible `/embeddings`)
- **`llm_body_force_stream`** — ensure `"stream":true` on bodies
- Tests: `examples/testing/llm_test.mko` (12 cases, offline)

## 0.1.0 — 2026-07-13 (strong logging)

### Structured logging (`runtime/mako_log.h`)

Production logging surface:

- **Formats** — logfmt (`ts=… level=… msg=… k=v`) or **JSON lines** (`slog_set_json(1)`)
- **Levels** — default **info**; `slog_set_level` / `slog_get_level` (debug→error)
- **Context** — `slog_set_service`, active `trace=` when set
- **Fields** — `slog_with` / `with2` / `with3` / `with_int`; JSON string escape
- **Output** — `slog_set_output(path)` append file or `""` for stderr; `slog_flush`
- **Redaction** — `slog_redact` / `slog_with_redacted`
- **`log_*` aliases** route through the same backend (filter + format)
- Tests: `examples/testing/strong_log_test.mko` · pack: `std/log/slog`

## 0.1.0 — 2026-07-13 (security / crypto / TLS client)

### Cryptography & TLS

Platform surface so you **build** secure systems in Makori (not a soft PKI product):

- **TLS client (socket-style)** — `tls_client_new` / `tls_client_new_insecure`,
  `tls_connect` / `tls_connect_start` (SNI + VERIFY_PEER), same `TlsConn` I/O as
  server; `tls_conn_version`, `tls_peer_cn`
- **Secrets** — `secret_len`, `secret_eq_str` (constant-time)
- **HKDF-SHA256** — `hkdf_sha256(ikm, salt, info, out_len)` RFC 5869 extract+expand
- Docs: [SECURITY.md](docs/SECURITY.md) capability map; BUILTINS TLS client section
- Tests: `examples/testing/security_crypto_test.mko` (HKDF A.1 vector, secrets, client surface)

## 0.1.0 — 2026-07-13 (SIP platform: build stacks in Makori)

### Position

Mako ships **primitives** so you can implement transaction engines, dialogs,
SIPS, SRTP, proxies, and UAs **in Makori** — not a prebuilt softswitch/WebRTC stack.

### SIP / SDP / RTP (`runtime/mako_sip.h`, `std/sip`)

- SIP parse/build, headers, framing, IDs, URI, Digest, SDP, RTP pack/parse
- Transport wrappers; retransmits/timers = your `crew` + `mono_ns` code
- Tests: `examples/testing/sip_test.mko` · demo: `examples/sip_ua.mko`

### Crypto building blocks for SRTP-in-Mako

- **`aes_ctr(key, iv, data)`** — AES-128/256-CTR (classic SRTP AES-CM keystream)
- **`hmac_sha1` / `hmac_sha1_raw`** — SRTP auth tag source (truncate in Makori)
- Tests: fixed AES-CTR ciphertext vector (OpenSSL-matched) + Digest response hex
  (`10bc49bc…`) + HMAC-SHA1 RFC 2202

## 0.1.0 — 2026-07-13 (database multi-row)

### Multi-row result sets (`sql_query_rows*`)

- **`sql_query_rows(db, sql, []int)`** / **`sql_query_rows_str(db, sql, p1)`** —
  open a result handle (SQLite streams; Postgres materializes).
- **Cursor:** `sql_rows_next` (1/0/-1), `sql_rows_int` / `sql_rows_str` (col),
  `sql_rows_cols`, `sql_rows_ok`, `sql_rows_close`.
- **Bulk first column:** `sql_query_col_int` / `sql_query_col_str` (capped, max 10000).
- Max **32** concurrent result sets per process.
- Tests: `examples/testing/sql_rows_test.mko`

## 0.1.0 — 2026-07-13 (database programming)

### Unified SQL (`sql_*`)

- **`sql_exec_str4` / `sql_query_str` work on SQLite** (were Postgres-only; docs
  claimed both). Placeholders `?` or `$1..$4`; trailing `""` = unused slots.
- **`sql_last_insert_id(db)`** — SQLite `last_insert_rowid`; Postgres `lastval`.
- **`sql_rows_affected(db)`** — rows changed by last mutating statement.
- **Postgres `sql_query_int`** returns the first-column integer (not just 0/-1).
- Parameterized-only for untrusted input — see [docs/SECURITY.md](docs/SECURITY.md).
- Tests: `examples/testing/sql_programming_test.mko`

## 0.1.0 — 2026-07-13 (LLM programming)

### LLM runtime (`runtime/mako_llm.h`, `std/llm`)

First-class **OpenAI-compatible** LLM client focused on market gaps:

- **Messages / bodies** — `llm_message`, `llm_messages_append`, `llm_chat_body`,
  `llm_system_user`, `llm_body_with_tools`
- **Response parse** — `llm_content`, finish reason, usage tokens, tool call
  name/args/count
- **Streaming** — `llm_sse_data`, `llm_sse_delta`, `llm_stream_append`
- **Structured output** — `llm_json_extract` (markdown fences + balanced JSON)
- **Transport** — `llm_https_post` / `llm_chat` / `llm_ask` (HTTPS + Bearer;
  default **xAI** `api.x.ai`, env `XAI_API_KEY`)
- **Ops** — token estimate, retry backoff, key redaction, mono-timeout friendly
- No async coloring; pair with `crew`/`fan` for parallel tool execution
- Tests: `examples/testing/llm_test.mko` · demo: `examples/llm_chat.mko`

## 0.1.0 — 2026-07-13 (low-latency time)

### Clocks

- **`mono_ns` / `mono_us` / `mono_ms`** — monotonic (`CLOCK_MONOTONIC_RAW` when available)
- **`wall_ns` / `wall_us` / `wall_ms`** — wall/REALTIME (logs, calendar)
- **`now_ns`** = mono ns; **`now_ms`** = wall ms (documented domains)
- **`elapsed_ns` / `elapsed_us` / `elapsed_mono_ms`** — mono elapsed (no NTP jump)
- **`deadline_ns` / `deadline_ms` / `deadline_remaining_ns` / `deadline_expired`**
- **`sleep_ns` / `sleep_us`**, **`sleep_until_ns`** (hybrid), **`spin_until_ns`** (busy-wait)
- **`mono_res_ns` / `mono_overhead_ns`** — resolution and sample overhead
- Tests: `examples/testing/time_latency_test.mko`

## 0.1.0 — 2026-07-13 (low-level networking)

### TCP / UDP sockets

- **CLOEXEC** on listen/connect/udp socket create (+ accept)
- **`tcp_peer_addr` / `tcp_local_addr`** — `"ip:port"` via getpeername/getsockname
- **`tcp_write_all` / `tcp_read_n`** — full write and exact-length read
- **`tcp_shutdown` / `tcp_linger` / `sock_error`** — half-close, SO_LINGER, SO_ERROR
- **`udp_bind_addr`** — bind to a specific host
- **`udp_recv` records sender** — `udp_last_sender_host` / `_port` / `_sender`
- **`udp_recv_from`** alias for explicit API
- Tests: `examples/testing/net_lowlevel_test.mko`

## 0.1.0 — 2026-07-13 (filesystem / storage production)

### Filesystem & storage

- **`atomic_write_file`** — temp + fsync + rename (crash-safe config/log updates)
- **`mkdir_all` / `rmdir` / `remove_all`** — parents, empty dir, recursive tree delete
- **`rename` / `copy_file`** — same-FS move and byte copy
- **`is_file` / `path_size` / `file_mtime` / `chmod`** — path metadata
- **`temp_dir` / `temp_file`** — system temp path helpers
- **`symlink` / `readlink` / `realpath`** — links and absolute resolve
- Paths reject **embedded NUL**; recursive remove refuses `/` `.` `..`
- **Direct I/O**: `file_open` always `O_CLOEXEC`; flag bit `32` = exclusive create
- Tests: `examples/testing/fs_storage_test.mko`

## 0.1.0 — 2026-07-13 (HTTP/2 + HTTP/3 hardened path)

### HTTP/2 hardened path (`http2_conn_*`)

- **Dual flow control** — separate send vs recv windows; inbound DATA consumes recv;
  peer `WINDOW_UPDATE` raises send; auto WU restores recv only
- **64 stream slots**, **64 KiB** body buffer, **16 KiB** header assembly
- **PADDED** / **PRIORITY** stripped on HEADERS/DATA; CONTINUATION is pure HPACK
- Body overflow is a **hard error** (no silent truncate); `http2_stream_body_overflow`
- **SETTINGS applied**: max frame size used by `http2_response*`; header table size
  sets HPACK dyn byte budget; initial window delta on open send windows
- **`http2_conn_pump`** auto SETTINGS ACK, PING ACK, WINDOW_UPDATE at 16 KiB
- **`http2_response_ct`**, **`http2_conn_goaway`**, SETTINGS accessors
- `tls_serve_h2_routes` remains a **demo/smoke** helper; production servers use
  `tls_server_new` + `http2_conn_*` (`examples/h2_dynamic_server.mko`)
- Tests: `examples/testing/http2_prod_test.mko`

### HTTP/3 hardened path (quiche)

- **64 KiB** body buffer; overflow drops the request (no silent truncate)
- **32** concurrent QUIC conns, **64** ready requests
- Accessors + **`h3_response`**; POST/PUT/PATCH wait for FIN
- Example: `examples/h3_server.mko` · smoke: `./scripts/h3-server-smoke.sh`

## 0.1.0 — 2026-07-13 (out-of-box one-shot install)

- Full one-shot: **cargo-built binary** + runtime + std — no Rust/cargo on user machine
- Auto-install **clang** on Linux when missing; `env.sh` + shell RC hooks
- `package-release.sh` ships the full `target/release/mako` binary in the tarball
- Release workflow publishes Linux/macOS/Windows binaries on tag **and** workflow_dispatch
- README: prebuilt binary install is the default path

## 0.1.0 — 2026-07-13 (wave 39 queue)

- `?` unwrap for **[]int / []string / []float** and **map** payloads
- Result and Option carriers; Err/None early-return preserved
- Bad: `try_slice_in_void`; TSan wave38
- Tests: `examples/testing/wave39_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 38 queue)

- `?` unwrap for **struct**, nested **Option**, nested **Result** payloads
- Chained `?`, bool Result `?`; let-binding kind propagation after `?`
- Bad: `try_struct_use_after_err` (Result `?` outside Result fn)
- TSan wave37
- Tests: `examples/testing/wave38_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 37 queue)

- Fix `?` codegen: Option early-return None; string/float Ok/Some unwrap
- Typecheck: Option `?` only in Option-returning fns; Result `?` only in Result
- Bads: `option_try_in_result`, `result_try_in_option`
- TSan wave36
- Tests: `examples/testing/wave37_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 36 queue)

- Bool `Result[Result[bool]]` + string `Option[Option[string]]` nests
- `jpeg_app7_length`; `jpeg_has_soi`; **`jpeg_app7_len_matches_payload`**
- while+match+for NLL; share while+for live; Sm/Sk/Pc property seeds
- TSan wave35
- Tests: `examples/testing/wave36_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 35 queue)

- Float nests: `Result[Result[float]]`, `Option[Option[float]]` Ok/None/Err
- **`jpeg_roundtrip_ok`**; `jpeg_app8_length` / `jpeg_app9_length`
- if+for+match NLL; share match+for live; Common/Mn/Mc property seeds
- TSan wave34
- Tests: `examples/testing/wave35_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 34 queue)

- `Result[Result[string]]` Ok/inner Err/outer Err edges
- `jpeg_has_app8`/`app9`; **`jpeg_is_mako_dct`** / **`jpeg_is_mako_huff`**
- match+if+for NLL; nested Result reflect reject; Mongolian/Tai_Viet/Inherited
- TSan wave33
- Tests: `examples/testing/wave34_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 33 queue)

- Bool deep `Result[Option[Result[Option[bool]]]]` Ok/None/Err edges
- **`jpeg_is_mako_raw`**; `jpeg_jfif_app0_length`; `jpeg_app7_payload_len`
- labeled for continue NLL; nested Option reflect reject; Hanunoo/Tagbanwa/Bamum
- TSan wave32
- Tests: `examples/testing/wave33_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 32 queue)

- String nest `Option[Result[Option[string]]]` Ok/None/Err edges
- `jpeg_has_eoi`; `jpeg_sof0_matches_app7`; **`jpeg_is_mako_complete`**
- labeled for break NLL; nested map reflect reject; Meetei/Phags_Pa/Buhid
- TSan wave31
- Tests: `examples/testing/wave32_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 31 queue)

- Option-start 5-layer `Option[Result[Option[Result[Option[T]]]]]` Ok/None/Err
- `jpeg_sof0_quant_table`; JFIF thumb W/H; `jpeg_is_mako_jfif` (gray+APP7)
- for+while NLL bad; nested slice reflect reject; Vai/Yi/Glagolitic scripts
- TSan wave30
- Tests: `examples/testing/wave31_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 30 queue)

- 5-layer `Result[Option[Result[Option[Result[T]]]]]` Ok/Err/None edges
- JFIF density units/X/Y; `jpeg_sof0_component_id`; `jpeg_has_app7` (MAKOJPG)
- while+for NLL bad; reflect chan field reject; Batak/Tai_Tham/Syloti_Nagri
- TSan wave29
- Tests: `examples/testing/wave30_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 29 queue)

- 4-layer `Option[Result[Option[Result[T]]]]` Ok/None/Err edges
- `jpeg_jfif_major` / `jpeg_jfif_minor`; `jpeg_sof0_sampling` (Hi/Vi)
- match+for NLL bad; reflect map field reject; Ol_Chiki/Limbu/Lepcha scripts
- TSan wave28
- Tests: `examples/testing/wave29_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 28 queue)

- Deep mixed None/Err (`Ok(Some(Ok(None)))`, mid Err); `Option[[]int]` None
- `jpeg_is_baseline_gray` (JFIF+SOF0 grayscale shell probe)
- for+match NLL bad case; Tai_Le/Kayah_Li/New_Tai_Lue scripts
- TSan wave27 + `select_nll_test`
- Tests: `examples/testing/wave28_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 27 queue)

- Nested None edges (`Ok(None)`, `Ok(Some(None))`, map Option None)
- `Option[Result]` Some(Err); `jpeg_sof0_components`
- if+match NLL bad case; reflect Result field reject
- Samaritan/Mandaic/Saurashtra scripts; TSan wave26 + crew_drain
- Tests: `examples/testing/wave27_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 26 queue)

- Result/Option None+Err edges; triple-Result deep Err
- `jpeg_sof0_precision`; match-continue outer NLL; reflect []int field reject
- Lisu/Nko/Tifinagh scripts; TSan wave25 + `job_join_typed_test`
- Tests: `examples/testing/wave26_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 25 queue)

- Bare `None` takes Option[T] from function return / expected type
- Nested outer/inner Err paths; mono `either` Ok/Err string+float
- `jpeg_sof0_width` / `jpeg_sof0_height` from SOF0 marker
- Match-break NLL bad case; reflect Option field reject; Buginese/Cham/Rejang seeds
- TSan CI: wave24, `crew_fan_test`
- Tests: `examples/testing/wave25_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 24 queue)

- General deep nest chains for alternating Result/Option layers
- 5-layer `Result[Option[Result[Option[Result[T]]]]]` string/int match
- Bad: `kick_option_non_send`; Balinese/Javanese/Sundanese scripts
- TSan CI: wave23, `kick_share_test`
- Tests: `examples/testing/wave24_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 23 queue)

- Deeper mixed nests: `Option[Result[Option[T]]]`, `Result[Option[Result[Option[T]]]]`
- Leaf-kind tracking for Option→Result→Option unbox chains (string payloads)
- Bad: `kick_result_non_send`; Telugu/Oriya/Lao scripts; TSan wave22 + kick_sync
- Tests: `examples/testing/wave23_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 22 queue)

- Nested Ok/Some/None expected-type context (`Ok(Some(Ok(x)))`)
- `Option[Result[T]]` and `Result[Option[Result[T]]]` codegen + match
- Mid-label break NLL bad case; Gujarati/Kannada/Malayalam scripts
- TSan CI: `wave21_queue_test`
- Tests: `examples/testing/wave22_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 21 queue)

- Nested `Ok(Ok(x))` typechecks against inner Result expected type
- `Result[Result[T, E], E2]` Ok box/unbox + match; `wrap_ok(Ok(...))` mono
- Regex `\p{Canadian}` / Deseret / Phoenician seeds
- TSan CI: `wave20_queue_test`, `chan_float_test`
- Tests: `examples/testing/wave21_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 20 queue)

- Multi-layer Option nest chains (triple+ string/int; `Result[Option³[T]]`)
- Stable `Type::mono_tag` for Option/Result; `Some(...)` mono tag alignment
- Mid-label continue NLL bad case; Braille/Ogham/Gothic script seeds
- TSan CI: `wave19_queue_test`, `chan_struct_test`
- Tests: `examples/testing/wave20_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 19 queue)

- `Option` containers (`[]int`, maps) and `Option[Option[T]]` nesting
- Nested `Result[Option[Option[T]], E]` Ok + match unbox chain
- `jpeg_has_sof0` marker scan for JFIF/SOF0 shell
- Regex `\p{Thaana}` / `\p{Tagalog}` / `\p{Bopomofo}` seeds
- TSan CI: `wave18_queue_test`, `chan_string_test`
- Tests: `examples/testing/wave19_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 18 queue)

- Generic `Option[T]` Some: string/float/ptr payloads (not only int)
- Nested `Result[Option[T], E]` Ok (boxed option + match unbox)
- Regex `\p{Syriac}` / `\p{Coptic}` / `\p{Runic}` seeds
- TSan CI: `wave17_queue_test`
- Tests: `examples/testing/wave18_queue_test.mko`

## 0.1.0 — 2026-07-13 (wave 17 queue)

- Generic `Result[T]` mono tags aligned for arrays/maps (`arr_*` / `map_*`)
- Peek C types for array/map/struct lits so match Ok unboxes correctly
- Multi-label NLL bad case: continue+break outer field product
- Regex `\p{Myanmar}` / `\p{Khmer}` / `\p{Tibetan}` seeds
- TSan CI: `wave16_queue_test`, `share_atomic_test`
- Tests: `examples/testing/wave17_queue_test.mko`

## 0.1.0 — 2026-07-12 (wave 16 queue)

- Break-path NLL: move+break poisons post-loop (partial if + labeled outer)
- Generic `Result[T, E]` Ok: match/let resolve monomorphized ok kind
- Regex `\p{Bengali}` / `\p{Sinhala}` seeds
- TSan CI: `wave15_queue_test`
- Tests: `examples/testing/wave16_queue_test.mko`

## 0.1.0 — 2026-07-12 (wave 15 queue)

- `Result[[]Struct, E]` Ok (boxed `MakoArr_*`)
- Labeled `continue outer` records NLL moves on the outer loop frame
- Regex `\p{Georgian}` / `\p{Cherokee}` seeds
- TSan CI: `wave14_queue_test`
- Tests: `examples/testing/wave15_queue_test.mko`

## 0.1.0 — 2026-07-12 (wave 14 queue)

- `Result[[]string, E]` and `Result[[]float, E]` Ok (boxed arrays)
- NLL loop × match partial products (`hold_loop_match_partial`, `_product_exit`)
- Regex `\p{Tamil}` / `\p{Armenian}` / `\p{Ethiopic}` seeds
- TSan CI: `fan_string_test`, `kick_string_test`
- Tests: `examples/testing/wave14_queue_test.mko`

## 0.1.0 — 2026-07-12 (wave 13 queue)

- `Result[map[int]int, E]` and `Result[map[string]string, E]` Ok
- `reflect_value_of` flattens nested POD structs
- NLL match / nested-path partial products (bad examples)
- Regex `\p{Thai}` / `\p{Devanagari}` seeds
- TSan CI: `kick_sync_test`, `wave11_queue_test`
- Tests: `examples/testing/wave13_queue_test.mko`

## 0.1.0 — 2026-07-12 (wave 12 queue)

- `Result[map[string]int, E]` Ok via `mako_ok_ptr` (map pointer)
- Bad: non-POD kick (`kick_non_pod`), nested reflect (`reflect_non_pod`)
- NLL if/else partial-field product (`hold_if_else_partial_product`)
- Regex `\p{Hiragana}` / `\p{Katakana}` / `\p{Hangul}` seeds
- JPEG JFIF docs: external header + APP7 Mako payload
- Tests: `examples/testing/wave12_queue_test.mko`

## 0.1.0 — 2026-07-12 (wave 11 queue)

- Flatten `join_timeout` for `Job[Result[T, string]]` (no nested Result)
- Hardened timeout tests (longer sleep / shorter deadline)
- POD kick allows string fields (cloned into heap box)
- `reflect_value_of` snapshots all POD fields (not only two ints)
- `Result[[]int, E]` Ok via heap-boxed array
- Tests: `examples/testing/wave11_queue_test.mko`

## 0.1.0 — 2026-07-12 (wave 10 queue)

- `job.join_timeout(ms)` always returns `Result[R, string]` (`Err("timeout")`)
- Kick allows **POD structs** (int/float/bool fields), heap-boxed
- `reflect_value_of(struct)` for POD 2-field snapshots
- C-style `for` NLL loop-carried fixpoint
- SMTP TLS: `MAKO_SMTP_TLS_VERIFY=1` enables peer cert check
- TSan CI includes `proxy_edge_test`
- Tests: `examples/testing/wave10_queue_test.mko`

## 0.1.0 — 2026-07-12 (wave 9 queue)

- Struct channel **select** (`mako_chan_ptr_selectn`); arm must not `recv` again
- `Result[Struct, E]` Ok via heap `mako_ok_ptr`
- `join_timeout` for Result → `Err("timeout")`; string → empty
- SMTP STARTTLS path runs **SSL_connect** when OpenSSL is linked
- `reflect_value_from_2_int`; regex Mark/Nl/No seeds
- Docs: kick Send rules in SECURITY; STATUS/ROADMAP wave 9
- Tests: `examples/testing/wave9_queue_test.mko`

## 0.1.0 — 2026-07-12 (wave 8 queue)

- Real `join_timeout` (poll task done; return 0 if still running)
- String channel select (`chan_str_select2`, `chan_select_value_str`)
- `Result[float, E]` Ok; enum Err packs i0–i2 and s0–s1
- Crew NLL keep outer hold moves; kick float bitcast
- `reflect_value_from_2`; regex `\p{Z}` / `\p{Sc}` / scripts
- SMTP AUTH continues after STARTTLS when OpenSSL linked
- CI: expanded TSan suite; informational bench-gate 1.5×
- Tests: `examples/testing/wave8_queue_test.mko`

## 0.1.0 — 2026-07-12 (concurrency / result / CI)

- `job.join` for string and `Result` returns (heap-box across kick)
- `Result[string, E]` Ok via `ok_s` / `mako_ok_str`
- `chan_open[float]`, `fan` on `[]Struct`, TCP pool mutex
- select arm NLL join; recovery multi-error hints
- `log_*` / slog emit active `trace=` id
- CI: `bench-gate` and TSan concurrency smoke jobs
- Docs: BUILTINS §§23–24/71–75, GUIDE crew/channels, STDLIB sync, SPEED,
  ROADMAP, DEBUG TSan, PERFORMANCE bench-gate CI note

## 0.1.0 — 2026-07-12 (wiring audit)

- **`would_overflow_sub`** — fully wired (types + codegen + docs + tests); was runtime-only.
- **Parser recovery** — `recover_to_next_decl` no longer consumes the next item's start
  keyword; unit test proves following good `fn`s stay in the AST.
- **`BuildOpts`** — test path fills `overflow` / `bounds_always` (cargo test compiles).
- Removed unused `fold_const_c` wrapper (fold path is `fold_const_c_env` only).

## 0.1.0 — 2026-07-12 (module layout)

### Compiler modules (implementation order)

1. `src/overflow.rs` + `runtime/mako_overflow.h` + codegen trap path
2. `src/recovery.rs` + multi-error emit via `diag`
3. `src/shutdown.rs` + `runtime/mako_shutdown.h`
4. `runtime/mako_rt.h` — `MAKO_BOUNDS_CHECK` / `MAKO_BOUNDS_ALWAYS`
5. `src/errors.rs` — `Result[T, Enum]` helpers for codegen
6. `src/leak.rs` + `runtime/mako_leak.h`

## 0.1.0 — 2026-07-12 (complete: Result enum, const fn, crew drain)

### Language / runtime (completion pass)

- **`Result[int, Enum]`** — `Err(MyError::…)` packs enum tag/payload; `match Err(e)`
  reconstructs the enum for nested match.
- **`const fn`** — parse + fold at typecheck/codegen; `const X = f(…)` works.
- **`crew.drain(ms)`** / `crew_drain` — cancel+join with timeout budget.
- **`evloop_shutdown`** — free event loop.
- **NLL** — fold more integer comparisons for dead-edge pruning.
- Tests: `result_enum_test.mko`, `const_fn_test.mko`, `crew_drain_test.mko`.

## 0.1.0 — 2026-07-12 (overflow, shutdown, recovery, leak, trace)

### Compiler / runtime safety

- **Checked arithmetic** — `runtime/mako_overflow.h`; `checked_add` / `checked_sub` /
  `checked_mul`, `would_overflow_*`. CLI `--overflow trap|wrap|ignore` (build/run).
  Trap mode emits `mako_add_i64` etc. for `+ - *` on ints.
- **Parser multi-error recovery** — `parse_with_errors` + `recover_to_next_decl`;
  `makori check` reports all top-level parse errors (`examples/bad/multi_error.mko`).
- **Graceful shutdown** — `signal_on_term`, `register_listener` / `close_listeners`,
  `server_shutdown_begin`, `server_drain`, `shutdown_requested`,
  `install_graceful_shutdown` (`runtime/mako_shutdown.h`).
- **Leak scopes** — `leak_scope_enter` / `leak_scope_exit` / `leak_check` on top of
  alloc tracking (`runtime/mako_leak.h`).
- **Tracing seed** — `trace_id` / `trace_set` / `trace_begin` / `trace_end` /
  `trace_log` (`runtime/mako_trace.h`).
- **`makori dev`** — watch source mtime and rebuild+rerun (hot-reload seed).
- **`--bounds always`** on build/run keeps bounds checks under release.

Tests: `examples/testing/overflow_shutdown_test.mko`.

## 0.1.0 — 2026-07-12 (proxy hot path)

### Networking / reverse-proxy runtime

- **TCP connection pool** — `tcp_pool_open` / `acquire` / `release` / `close`
  keeps backend fds per host:port, validates before reuse, closes on error.
- **`http_forward_full`** — returns `HttpForwardResult` with status, body,
  body length, and total bytes; supports Content-Length, chunked, and close.
- **`http_proxy_raw`** — raw request → backend → raw response → client pump.
- **`http_parse`** — C hot-path request parser (`HttpParsed`: method/path/host/
  headers/body/chunked) without Mako `str_split` allocations.
- **Chunked decode** — `http_decode_chunked` + integrated in forward/proxy.
- **Nonblocking connect** — `tcp_connect_nb` / `connect_check` / `connect_wait`.
- **fd-to-fd copy** — `tcp_fd_copy` / `tcp_splice` (Linux `splice`) / `tcp_proxy_pump`.
- **Socket tuning** — `tcp_listen_reuseport`, `tcp_set_recv_buf`/`send_buf`,
  `tcp_accept4` (`NONBLOCK|CLOEXEC`).
- **Async TLS accept** — `tls_accept_start` / `tls_handshake_step` /
  `tls_want_read`/`write` / `tls_read_nb`/`write_nb` for worker-friendly handshakes.
- **HTTP/2 multiplexing** — 32 stream slots, ready queue
  (`http2_next_ready_stream` / `stream_take` / `stream_body`), concurrent bodies.
- **HTTP/3 surface** — `h3_server_new` / `bind` / `poll` / `accept_stream` /
  `stream_read`/`write` (UDP event integration; crypto depth via quiche).
- Tests: `examples/testing/proxy_pool_test.mko`.
- **Edge cases** — request builder normalizes caller headers (trailing CRLF),
  skips duplicate Host/Content-Length; chunked supports extensions/trailers/
  bare LF/incomplete→empty; parse truncates to Content-Length, LF-only headers,
  case-insensitive lookup; no-body statuses (1xx/204/304); pool/connect/proxy
  bad-arg guards; nonblocking reusable peek. Tests:
  `examples/testing/proxy_edge_test.mko`. Docs: BUILTINS *Reverse-proxy notes*,
  STDLIB pool section, book ch08 reverse proxy / mux / async TLS / H3.

## 0.1.0 — 2026-07-12 (networking & auth)

### Networking

- **Reverse proxy** — `http_forward(host, port, method, path, body)` forwards a
  request to an upstream HTTP/1.1 backend and returns the response body. With
  the HTTP/2 server this is a complete reverse proxy
  (`examples/h2_reverse_proxy.mko`), verified `curl --http2` → proxy → backend.
- **Bind-address control** — `tcp_listen_addr(host, port)` binds a specific
  address (loopback-only, a chosen NIC, or `"*"` for all). Verified on Linux.
- **Session controls** — `tcp_set_timeout(fd, ms)` (recv/send timeouts),
  `tcp_keepalive(fd, idle, interval, count)` (dead-peer detection),
  `tcp_listen_backlog(host, port, backlog)` (bound the accept queue).
- **Socket-style TLS server** — `tls_server_new` / `tls_accept` / `tls_read` /
  `tls_write` / `tls_conn_alpn` (ALPN `h2`), plus `tls_server_new_tls13` to
  require TLS 1.3. Verified on Linux: a 1.2 client is rejected with a
  protocol_version alert, a 1.3 client negotiates `TLS_AES_256_GCM_SHA384`.

### Security / auth

- **bcrypt** — `crypto.bcrypt(password, cost)` / `bcrypt_check` / `bcrypt_ok`
  (`$2b$` via libxcrypt on Linux; Argon2id remains the recommendation for new
  systems). Verified on Linux against a round-trip with distinct salts.
- **SCRAM-SHA-256** — `crypto.scram_*` toolkit (salted password, client/server
  keys, stored key, signatures, client proof, server-side proof verification)
  plus raw primitives `sha256_raw`, `hmac_sha256_raw`, `xor_bytes`. Verified
  byte-for-byte against the RFC 7677 test vector.

### Fixes

- Runtime header include order (`mako_net.h` before `mako_http.h`) so
  `mako_bind_ipv4_addr` is declared before use.
- `game_udp_bind` now calls the address helper with a wildcard host.

## 0.1.0 — 2026-07-12 (expressions & assignment)

### Language

- **`if` as an expression** — `let x = if c { a } else { b }`; each branch yields
  its trailing expression, `else` required, both branches must agree on type
- **Parallel binding & assignment** — `var a, b = 1, 2` and `a, b = b, a`
  (swap/rotate); the right-hand side is evaluated before any target is written

### Security / stdlib

- **Password hashing** — `crypto.password_hash` / `password_verify` (Argon2id,
  OWASP parameters, PHC string format) backed by OpenSSL's trusted implementation

### Concurrency

- **Sendable synchronization handles** — `CMap`, `Mutex`, `RWMutex`, and
  `AtomicInt` may now be passed into a kicked task; the same object is shared
  (matching the documented CMap behaviour). Structs / arrays / arenas stay
  non-sendable. The `kick` error hint now lists them.

### Security / KDF

- **PBKDF2-HMAC-SHA256** — `crypto.pbkdf2` / `pbkdf2_sha256(password, salt,
  iterations, dklen)`, verified against published test vectors. Completes the
  SCRAM-SHA-256 primitive set (with `hmac_sha256`, `sha256`, `random_bytes`,
  `const_eq`).

### HTTP/2

- **Per-connection state handles** — `http2_conn_new` / `http2_conn_use` /
  `http2_conn_free`. A server or proxy can juggle several HTTP/2 connections on
  one thread; each keeps independent stream/settings/flow-control state. Leaving
  the handles unused keeps the original single-connection behaviour.
- **fix: server can read client requests** — `http2_conn_recv` rejected the
  client's odd-numbered streams in server mode (inverted stream-id parity), so no
  request ever assembled. A received HEADERS now correctly opens a client
  (odd-id) stream, so `header_block` + HPACK decode recover `:method` / `:path` —
  the basis for an H2 accept loop / reverse proxy.
- **`http2_response(stream, status, body)`** — builds a full response (HEADERS
  with `:status` + `content-length`, then DATA with END_STREAM) in one call,
  completing the read-request → write-response cycle for an H2 server.
- **HPACK decode handles real clients** — the decoder now does Huffman-encoded
  strings, indexed names, incremental indexing, never-indexed literals, varint
  lengths, and the full 61-entry static table (previously a partial table with
  wrong indices and no Huffman). A complete H2-over-TLS server built from these
  primitives is verified end-to-end against `curl --http2`, routing by `:path`.
  Example: `examples/h2_dynamic_server.mko`.
- **HTTP/2 reverse proxy** — `http_forward(host, port, method, path, body)`
  forwards a request to an upstream HTTP backend and returns its response body.
  Composed with the H2 server, `examples/h2_reverse_proxy.mko` is a complete
  reverse proxy verified end-to-end: `curl --http2` → Mako proxy → backend →
  relayed response.

### TLS

- **Socket-style TLS server API** — `tls_server_new(cert, key)`, `tls_accept(fd)`,
  `tls_read` / `tls_write`, `tls_conn_alpn`, `tls_conn_close`. Own the accept
  loop and upgrade an accepted TCP fd to TLS — including STARTTLS-style upgrades
  on the same socket (verified against Postgres-style `SSLRequest` negotiation).
  ALPN negotiates `h2` / `http/1.1` for proxy use.

### OS

- **Signal hooks by name** — `signal_watch("HUP")`, `signal_fired("HUP")`,
  `signal_ignore("PIPE")` for HUP/TERM/INT/USR1/USR2/QUIT/PIPE/CHLD. Distinct
  per-signal flags (reload vs shutdown), and handlers interrupt blocking calls so
  an accept loop can react.
- **File-system watch** — `watch_new` / `watch_add(path)` / `watch_poll(timeout)`
  / `watch_close` over kqueue (macOS/BSD) and inotify (Linux). `watch_poll`
  returns the path that changed. Pairs with SIGHUP for config reloads.

### Networking

- **UDP request/response routing** — `game_udp_sender_addr` (the `host:port` of
  the last sender) and `game_udp_send_to` (send to an arbitrary address). Enables
  forwarding traffic upstream and routing replies back to the original sender.
- multiple UDP frontends by wrapping a `GameUDP` handle in a struct (struct
  arrays hold handles); array literals accept a trailing comma.

### Examples

- **non-blocking multi-client server** — `examples/nb_echo_server.mko`, a complete
  one-thread reactor over `evloop_*` + `nb_*` (accept many clients, service the
  ready ones). Verified with concurrent clients — the template for a protocol
  server such as pgwire.

### Tooling

- **test failures explain themselves** — when a test process crashes it now
  reports the terminating signal (e.g. "killed by signal 11 (SIGSEGV)") and says
  it is a runtime fault rather than a failed assertion, instead of a bare `FAIL`
  with no detail. Assertion failures already print their own message.

### Fixes

- **build cache** — object cache keys now include a fingerprint of the bundled
  runtime headers, so updating the compiler (or editing a `runtime/*.h`)
  invalidates stale `.o` objects even when the generated C is byte-identical.
  Previously a runtime change could be masked by a cached object until the cache
  was cleared by hand.
- array of positional struct literals `[P{1}, P{2}]` now compiles as a struct array
- inline tuple literals emit their typedef when first seen in a function body
- identifiers that shadow C/POSIX library names (`read`, `write`, `time`, …) now
  emit valid, linkable C

- Tests: `if_expr_test`, `parallel_assign_test`, `password_hash_test`

---

## 0.1.0 — 2026-07-12 (control-flow surface)

### Control flow & statements

- **`if init; cond { … }`** — init clause scoped to the if/else
- **`switch` / `case` / `default`** — value, expression-less, and init forms;
  arbitrary case expressions, single tag evaluation, optional default
- **`for` (four forms)** — three-clause `for i := 0; i < n; i++`, condition-only
  `for cond {}`, infinite `for {}`, plus range `for i, v in range xs`
- **Compound assignment & inc/dec** — `+= -= *= /= %=` and `++` / `--` on
  identifiers, struct fields, and index targets
- **Positional struct literals** — `Point{1, 2}` and zero-value `Point{}`;
  composite-literal-in-condition ambiguity resolved
- **`go f()`** — schedules a call onto the innermost `crew` (errors outside one)
- A function body that provably returns on every path is accepted with no
  trailing `return`

### Fixes

- Identifiers colliding with C keywords (`let switch = 1`, params named `int`, …)
  now emit valid C — codegen mangles reserved words consistently
- `pack` / `pull` / `switch` / `go` are contextual keywords — usable as names
- Labeled `break` / `continue` only bind a label on the same source line
- `makori fmt` no longer doubles `export` on structs

- Tests: `if_init_test`, `switch_test`, `for_forms_test`, `compound_assign_test`,
  `struct_positional_test`, `go_stmt_test`, `parallel_assign_test`

---

## 0.1.0 — 2026-07-11 (gap close wave 6)

### Struct channels · tagged errors

- **`chan_open[Point]`** — `MakoChanPtr` heap-box send / unbox recv
- **`error_tag("NotFound", "user")`** — enum-like string error tags
- Tests: `chan_struct_test`, `error_tag_test`

### Waves 1–5

- Send-like kick · ShareInt/string pack · atomic share · fan int/float/string ·
  visibility · error_context/join · bench-gate · lint --identity

---

## 0.1.0 — 2026-07-11 (path-style import blocks)

### Imports — service-scale groups

- Nested std: `"encoding/json"`, `"net/http"`, `"path/filepath"`, …
- Module paths: `module = "izi-iva"` → `"izi-iva/pkg/acd"`; `vendor/<path>/`; `[dependencies]` keyed by import path
- Alias form: `redisv9 "github.com/…"` (and `"path" as name`)
- Blank lines inside `import (` / `pull (` groups
- Fix: prefix rewrite no longer rewrites params/locals that share fn names (`body`, `path`, …)
- Fix: `encoding/json`, `errors`, `net/http` importable; seed packs for `crypto/tls`, `os/signal`, `syscall`, `net`
- Example: `examples/import_paths/` · test: `import_paths_test.mko`

---

## 0.1.0 — 2026-07-11 (low ceremony + pain map + flair)

### Product — real work, less typing

- New [docs/ERGONOMICS.md](docs/ERGONOMICS.md): happy path stays short (infer locals, one `print`, string `==`, `match` routes, opt-in power)
- Tests: `examples/testing/ergonomics_test.mko`
- Canonical sample updated: `examples/mako_style.mko`
- Pillar wired into VISION / IDENTITY / AGENTS / README

### Product — Go/Rust pain → Mako answers

- [docs/PAIN_POINTS.md](docs/PAIN_POINTS.md): honest map of Go/Rust pain vs Mako tools
- Residuals queued (races, richer errors, NLL, visibility, identity lint)
- Identity rule unchanged: unique language, unique syntax — not a clone

### Units — Done

- **Preferred flair:** `pack name` · `pull "path"` · `pull "path" as name` · `pull ( … )`
- Dual: `package` / `import` (all previous forms still parse)
- Always pack-qualify normal pulls: `pkg.fn(...)` (internal `pkg__fn`)
- Default name from `pack` clause (≠ `main`), else path basename
- `makori fmt` emits `pack` / `pull` / `"path" as name`
- Prefix rewrite splits value vs type names (`fmt.int` safe)
- Identity: `docs/IDENTITY.md` flair table · **~90%**

---

## 0.1.0 — 2026-07-11 (docs + syntax identity)

### Makori-owned syntax (Done)

- **Preferred** forms are Mako-native: `fn`, `let`, `struct`, `on Type`, `hold`/`share`/`arena`, `crew`/`kick`, `export`, `match`
- Dual Go-like spellings (`func`, `:=`, `var`, bare `a int`, receivers) remain **compat sugar only**
- Identity doc + checklist: `docs/IDENTITY.md` (**~86%** identity strength)
- Dual-form inventory: `docs/GO_SYNTAX_CHECKLIST.md` (optional; not preferred)
- Canonical sample: `examples/mako_style.mko` · `makori fmt` emits Mako-native spellings
- Docs re-centered: GUIDE, LANGUAGE, COMPAT, STATUS, book, README, llms.txt

### Language wave 10 (Done)

- User generics monomorphization, `on Type` methods, tuples, typed `chan_open[T]`
- Compat policy: `docs/COMPAT.md`

---

## 0.1.0 — 2026-07-10

STATUS north-star / MVP: **100%** (homebrew-core publish remains an external blocker).

### The Makori Book + docs accuracy pass (Done)

- New guided book under `docs/book/` (15 chapters + `SUMMARY.md` + optional mdBook `book.toml`)
- Checkable samples: `docs/book/examples/book_{hello,ops,errors,imports}.mko`
- Cross-links from README, GUIDE, LANGUAGE, KEYWORDS, STDLIB, STATUS, ROADMAP, VISION, howto/
- GUIDE “Target” section corrected (CFG NLL / H2 / WASI preview1 already Done)
- Suite: **130 passed**, 0 failed · stdlib ~**98%** major areas

### Stdlib Wave 9 regexp increment (Done)

- Regexp `\p{...}` now decodes UTF-8 and recognizes common categories/scripts (`L`, `N`, `Nd`, Latin, Greek, Cyrillic, and several major letter/digit ranges).
- Added simple zero-width lookahead support: `(?=...)` and `(?!...)`.
- Tests: `goext_wave9_test.mko`
- Suite: **130 passed**, 0 failed
- Honest stdlib coverage: **~98%** of major standard library *areas*

### General-purpose package offline/private registry increment (Done)

- `makori pkg install`, `lock`, and `update` now support `--offline`.
- Offline package resolution uses local path deps, cached git deps in `.mako/deps`, and `.mako/registry` / `$MAKO_REGISTRY`, then fails fast instead of fetching.
- Tests: `offline_git_requires_cached_dep`
- Product intention: Toolchain/IDE track **100%**.

### Stdlib Wave 8 + CLI polish (Done)

- RE2 backrefs `\1`–`\9` · `\p{L}`/`\p{N}` (ASCII) · `[:lower:]`/`[:upper:]`/`[:punct:]`
- JFIF grayscale encode/detect; codegen reflect type schema registry
- SMTP STARTTLS soft path; `str_cut` / `str_count`
- CLI: richer `build`/`run`/`check`/`test` help; `version` listed before `lsp`; after_help
- Tests: `goext_wave8_test.mko`
- Suite: **129 passed**, 0 failed
- Honest stdlib coverage: **~97%** of major standard library *areas*

### General-purpose Toolchain/IDE debug increment (Done)

- VS Code now contributes `mako-native` launch configs and a
  `Mako: Debug Active File` command.
- Debug launch builds the active `.mko` file first, then delegates the native
  binary to CodeLLDB (`lldb`) or Microsoft C/C++ (`cppdbg`).
- Extension settings now include `mako.debug.adapter`; packaged editor scaffold
  includes the matching build task and docs.
- Product intention advanced through the VS Code native debug milestone.

### General-purpose Toolchain/IDE dependency audit increment (Done)

- `makori pkg audit` now reads `mako.lock` and checks local `mako-cve.toml`
  advisory ranges plus `mako-license.toml` allow/deny license policy.
- Audits are fully offline and fit private registry / vendored policy workflows.
- The package-manager example now includes clean advisory and license policy
  files as a reproducible audit demo.
- Product intention advanced through the offline dependency audit milestone.

### General-purpose Toolchain/IDE documentation generator increment (Done)

- `mako doc` now writes API markdown plus `examples.md` runnable commands and a
  `search-index.json` symbol index.
- Generated docs include `makori check`, `makori run`, and `makori test` commands for
  files that contain runnable mains or test functions.
- Tests: `doc_generates_runnable_examples_and_search_index`
- Product intention advanced through the documentation generator milestone.

### General-purpose Toolchain/IDE testing-tools increment (Done)

- `makori test --coverage` now prints package source/test file coverage and
  category counts.
- Test discovery now includes `Fuzz*`, `Property*`, `Snapshot*`, `Mock*`, and
  `Fixture*` zero-arg functions alongside `Test*` / `test_*`.
- Tests: `tooling_quality_test.mko`
- Product intention: Toolchain/IDE track **97%**, overall **~78%** after correcting the weighted roadmap table against the updated backend/game vision.

### General-purpose Observability profile increment (Done)

- Added `mako profile [path] [-p NAME] [--release] [--json] -- [args...]`.
- Reports frontend, backend, build, run, total wall time, and exit status; JSON
  output uses the stable `mako.profile.v1` schema.
- Product intention: Observability/debugging track **48%**, overall remains
  **~78%** until full CPU/memory/allocation/scheduler/lock profiling lands.

### General-purpose Release packaging docs increment (Done)

- Release archives now copy the complete `docs/` tree, including the book,
  howtos, performance notes, roadmap, status, and internal planning docs, plus
  top-level README and changelog.
- Product intention: Installer/distribution track **77%**, overall remains
  **~78%**.

### General-purpose Data/SQL compile-time serialization increment (Done)

- `#[derive(json)]` now generates compile-time serializers for arbitrary
  supported scalar field counts instead of falling back to placeholder JSON
  after the first narrow shapes.
- Generated `*_to_json` and `*_<field>_from_json` helpers use direct JSON
  builtins and do not require runtime reflection lookup for marshaling.
- Tests: `derive_json_codegen_test.mko`
- Product intention advanced through the compile-time serialization milestone.

### General-purpose Data/SQL multi-store compatibility increment (Done)

- Added dependency-free compatibility helpers for MongoDB, Cassandra,
  ClickHouse, and Elasticsearch URL/request construction.
- New builtins: `mongo_connect_url`, `mongo_find_one_request`,
  `cassandra_connect_url`, `cassandra_select`, `clickhouse_connect_url`,
  `clickhouse_select`, `elastic_connect_url`, `elastic_search_request`.
- Tests: `multistore_compat_test.mko`
- Product intention advanced through the multi-store compatibility milestone.

### General-purpose Data/SQL MySQL/Redis polish increment (Done)

- Redis now has URL parsing, reusable connection handles, connection status,
  close, and `redis_conn_*` command helpers.
- MySQL/MariaDB now has DSN validation, driver detection, parsed connection
  metadata, and status/close helpers.
- Tests: `mysql_redis_polish_test.mko`
- Product intention advanced through the MySQL/Redis polish milestone.

### General-purpose Data/SQL typed-checker increment (Done)

- Unified SQL now has `sql_check_typed(schema, sql, params, result)` for
  static table, column, placeholder, nullability, and result-shape checks.
- The checker supports simple SELECT and INSERT shapes without opening a
  database connection.
- Tests: `sql_typed_check_test.mko`
- Product intention advanced through the typed SQL checker milestone.

### General-purpose Data/SQL migration increment (Done)

- Unified SQL now has numeric-version migrations:
  `sql_migration_applied` / `sql_migrate`.
- Migrations use `mako_schema_migrations`, transaction boundaries, and
  parameterized version tracking through the existing unified SQL facade.
- Tests: `sql_migration_test.mko`
- Product intention advanced through the Data/SQL migration milestone.

### General-purpose Data/SQL transaction increment (Done)

- Unified SQL now has transaction helpers:
  `sql_begin` / `sql_commit` / `sql_rollback`.
- Unified prepared statements now work across existing drivers:
  `sql_prepare` / `sql_stmt_query_int` / `sql_stmt_exec` / `sql_stmt_close`.
- SQLite uses real `sqlite3_stmt` handles when linked; Postgres uses named
  libpq prepared statements when connected.
- Tests: `sql_tx_stmt_test.mko`
- Product intention advanced through the Data/SQL transaction/prepared-statement milestone.

### General-purpose Data/SQL increment (Done)

- Unified SQL now has bounded lazy connection pools:
  `sql_pool_open_sqlite` / `sql_pool_open_postgres` / `sql_pool_query_int` /
  `sql_pool_exec` / `sql_pool_close` plus pool status/metric helpers.
- SQLite `SqlDB` handles now keep a reusable connection when libsqlite is linked,
  so pool slots are real backend handles instead of DSN-only facades.
- Tests: `sql_pool_test.mko`
- Product intention advanced through the Data/SQL pooling milestone.

### Stdlib Wave 7 (Done)

- RE2 `\xHH` / `\n` / `(?:…)`; GIF LZW dictionary decode; JPEG Huffman-block APP9
- html/template nested; gob `[]string`; smtp AUTH PLAIN + STARTTLS probe
- reflect clone/equal
- Tests: `goext_wave7_test.mko`
- Suite: **90 passed**, 0 failed
- Honest stdlib coverage: **~95%** of major standard library *areas* (not full symbol parity)

### `makori version` — Done

- `makori version` → `makori version mako0.1.0 darwin/arm64` (Cargo.toml + os/arch)
- `mako --version` / `-V` aligned; `makori version -v` optional commit (`MAKO_GIT_HASH` / git)
- Docs: README · GUIDE · howto/01

### Grouped imports — Done

- `import ( "a" \n "b" )` · brace `import { "a"; "b" }` · `alias "path"` · `"path" as x`
- `makori fmt` emits `import ( … )` for 2+ imports
- Tests: `import_group_test.mko` · `import_brace_test.mko`

### Stdlib Wave 6 (Done)

- binary BE; html/template `range`/`with`; gob struct bag; GIF LZW decode
- smtp dialog soft; reflect field_at/schema; regexp `\Q`/`\G`
- Tests: `goext_wave6_test.mko`
- Suite: **89 passed**, 0 failed
- Honest stdlib coverage: **~93%** of major standard library *areas* (not full symbol parity)

### Stdlib Wave 5 (Done)

- Multi-file zip writer/list; RE2-ish `{n,m}` `\b` `\A` `\z`; html/template `if`/multi-key
- gob `map[string]string`; encoding/binary LE; net/smtp format + soft dial
- reflect value bag; JPEG DCT DC marker path; GIF LZW encode
- Tests: `goext_wave5_test.mko`
- Suite: **86 passed**, 0 failed
- Honest stdlib coverage: **~91%** of major standard library *areas* (not full symbol parity)

### Operators (Done)

- Comparison: `==` `!=` `<` `>` `<=` `>=` (`=` remains assignment only)
- Logical: `&&` `||` `!` (+ `and`/`or`/`not`); **short-circuit** codegen for `&&`/`||`
- Bitwise: `&` `|` `^` `&^` `<<` `>>`; unary `^` (complement); `!!x` = two `!`
- Docs: KEYWORDS / GUIDE §2c / LANGUAGE · Tests: `operators_go_test.mko`
- Suite: **85 passed**, 0 failed

### Stdlib Wave 4 (Done)

- zip **deflate** (zlib raw) · GIF/JPEG roundtrip seeds · reflect struct schema
- html/template (auto-escape) · encoding/gob · net/mail · log/slog
- regexp: `[:digit:]`/escapes in classes · `regex_valid` / `regex_quote_meta`
- Tests: `goext_wave4_test.mko`
- Honest stdlib coverage: **~86%** of major standard library *areas* (not full symbol parity)

### Stdlib Wave 3 (Done — raised area coverage)

- `runtime/mako_goext.h`: archive/zip (store), image/png, maps helpers, reflect (minimal),
  testing/httptest, AES-GCM + ChaCha20-Poly1305 (OpenSSL), mime/multipart, recursive
  `filepath_walk` / `filepath_walk_n`, regexp `find_all` / `replace` / `replace_all`
- `runtime/mako_rt.h`: RE2-ish `\d` `\D` `\w` `\W` `\s` `\S` escapes
- `std/`: archive/zip, image/png, maps, reflect, testing/httptest, mime/multipart + crypto/regexp updates
- Tests: `examples/testing/goext_wave3_test.mko`
- Suite: **83 passed**, 0 failed
- Honest stdlib coverage: **~72%** of major standard library *areas* for backends (not full symbol parity)
- Remaining gaps: full RE2, zip deflate, JPEG/GIF, deep reflect, gob/mail/slog, …

### Stdlib Waves 1–2 (Done — Partials noted)

- `runtime/mako_goext.h`: flag, exec, url, csv/xml, gzip (+ zlib auto-link), tar, mime,
  context deadlines, bytes.Buffer, rand, template, html, base32, sha1/sha512, DNS/IP,
  signal, atomic, utf8, filepath_walk, slices, embed_file
- `std/` wrappers for new packages; zlib via `find_zlib` / `-DMAKO_HAS_ZLIB`
- Tests: `examples/testing/goext_wave_test.mko`
- Suite: **82 passed**, 0 failed
- Honest stdlib coverage: **~55%** of target standard library areas for backends (not full parity)
- Partials (closed in Wave 3): zip, image, reflect, httptest, maps helpers, AEAD ciphers

### Stdlib polish (Done)

- **RWMutex:** `rwmutex_new` / `rlock` / `runlock` / `lock` / `unlock`
  (`runtime/mako_stdlib.h`) · `examples/testing/rwmutex_test.mko`
- **`import "strings"`** (and `path`, `fmt`, `sync`, `bufio`, `math`, `os`,
  `time`, `crypto`, `log`, `strconv`, `collections`, `errors`, `regexp`,
  `encoding/{json,hex,base64}`, `database/sql`, `net/http`): resolve under
  `std/`, auto-alias to package basename; `MAKO_STD` override
  (`src/tooling.rs`) · `examples/testing/std_import_test.mko`
- Suite: **81 passed**, 0 failed

### Stdlib Partials closed (Done)

- **bufio:** `buf_reader_new` / `from_string` / `read_line` / `read` / `buf_writer_*`
  (`runtime/mako_stdlib.h`) · `examples/testing/bufio_test.mko`
- **Typed `HttpRequest`:** `http_request_parse` / `from_conn` / accessors
  (`runtime/mako_http.h`) · `http_request_type_test.mko` · `examples/http_lib/request_type.mko`
- **Unified `database/sql`:** `sql_open_sqlite` / `sql_open_postgres` / `sql_query_int` /
  `sql_exec` / `sql_ok` / `sql_close` (`runtime/mako_db.h`) · `sql_unify_test.mko`
- **SQL transactions/statements:** `sql_begin` / `commit` / `rollback` /
  `sql_prepare` / `sql_stmt_*` (`runtime/mako_db.h`) · `sql_tx_stmt_test.mko`
- **SQL migrations:** `sql_migration_applied` / `sql_migrate`
  (`runtime/mako_db.h`) · `sql_migration_test.mko`
- **Typed SQL checker:** `sql_check_typed` for table/column/param/nullability/
  result shape (`runtime/mako_db.h`) · `sql_typed_check_test.mko`
- **MySQL/MariaDB + Redis polish:** MySQL/MariaDB DSN validation + Redis URL
  parsing/reusable connection helpers (`runtime/mako_db.h`) ·
  `mysql_redis_polish_test.mko`
- **Multi-store compatibility:** MongoDB, Cassandra, ClickHouse, and
  Elasticsearch URL/request helpers (`runtime/mako_db.h`) ·
  `multistore_compat_test.mko`
- **Compile-time JSON derive:** generated scalar field serializers/extractors
  without runtime reflection lookup (`src/desugar.rs`) ·
  `derive_json_codegen_test.mko`
- **SQL pools:** `sql_pool_open_*` / `query_int` / `exec` / metrics / close
  (`runtime/mako_db.h`) · `sql_pool_test.mko`
- Docs: STDLIB / ROADMAP / STATUS / howto HTTP synced
- WaitGroup: `wait_group_new` / `add` / `done` / `wait`
- Suite: **79 passed**, 0 failed

### Standard library expansion (Done)

- New `runtime/mako_stdlib.h`: strings (split/join/trim/replace/…), strconv/fmt,
  path/fs/os (`path_clean`, `getcwd`, `read_dir`, …), math, collections, time
  RFC3339, hex_encode, random_bytes, mutex, log_debug/log_kv
- Builtins wired in `src/types/mod.rs` + `src/codegen/mod.rs`; `-lm` on Unix
- Tests: `examples/testing/stdlib_strings_test.mko`, `stdlib_path_math_test.mko`
- Demo: `examples/stdlib/demo.mko`
- `makori test --race` / `--sanitize` plumbed through `cmd_test` → clang

### Security / safety language (Done)

- Move checker: clearer use-after-move diagnostics (CFG NLL)
- `secret_from_str` / `secret_drop` + `mako_secure_zero` (zero-on-drop)
- `unsafe { }` + `unsafe_index` — explicit rare bounds opt-out
- HTTP header validation (`http_header_ok`, reply Content-Type)
- Parameterized SQLite/Postgres (`sqlite_query_*_params`, `pg_exec_params`)
- `const_eq` / `crypto_eq` constant-time compare
- Crew exit `cancel_join` — tasks cannot outlive cancel policy
- `[package] systems = true` — GC never weakens ownership
- Tests: `security_test`, `cancel_policy_test`, `db_params_test`
- Docs: [SECURITY.md](docs/SECURITY.md)

### HTTP library + how-tos (Done)

- Client: `http_get` / `http_post` / `http_request` / timeouts / `http_last_status` / `http_last_header`
- Server reason phrases; STDLIB HTTP section; `examples/http_lib/` + `scripts/http-lib-smoke.sh`
- `docs/howto/` (getting started, HTTP, errors, packages, concurrency, memory, WASI, testing, release)
- Syntax docs sync: KEYWORDS 38, labeled break in GUIDE, LANGUAGE release `-O3`

### Memory & CPU efficiency (Done)

- `now_ns` / `black_box`; three-way ns benches (`scripts/bench-vs-go-rust.sh`)
- Map pre-size + move rehash; slice make zeros only `len`; fast-path append
- HTTP `arena_cstr` / `arena_text_n` (no malloc→arena double copy)
- Release `-DNDEBUG` elides bounds checks (debug still aborts) — [PERFORMANCE.md](docs/PERFORMANCE.md)
- Measured: fast on fib/map benchmarks; optimized map operations; see PERFORMANCE.md table

### Incremental builds + native objects (Done)

- `.mako/cache/` keyed by source hash + compiler version + flags; per-unit `.o` + link
- Parallel `-j` / `MAKO_JOBS`; `--no-incremental` escape
- Incremental typecheck with full-program fingerprint (NLL never skipped on stale)
- Memory-safe cache I/O — [BUILD.md](docs/BUILD.md) · [SECURITY.md](docs/SECURITY.md)

### Performance (Done)

- Release: clang `-O3 -flto -DNDEBUG`; optional `MAKO_STRIP`
- Map rehash moves keys; benches `examples/bench/` + `scripts/bench-vs-go.sh`
- [PERFORMANCE.md](docs/PERFORMANCE.md)

### Backend / systems / API / DB engines (Done)

- `http_respond_json`, `append_file`
- `examples/api_backend/`, `systems_log/`, `db_engine/` + tests
- `makori init --backend`; GUIDE: Building APIs / Systems / DB engines

### Package manager (Done)

- `makori pkg install` / `update` / `lock` / `publish` — SemVer resolve, `mako.lock`, local registry
- Module `src/pkg.rs`; example `examples/pkg_manager/`

### Errors & debugging (Done)

- `errorf` / `error_is` / `error_string` + existing `error` / `wrap_err` / `?`
- `dbg` / `dbg_str`; abort hints → `docs/DEBUG.md`; assert_eq got/want wording
- Default builds already use clang `-g`

### Labeled loops (Done)

- `label: while` / `label: for` + `break label` / `continue label`

### CFG NLL (Done)

- `src/types/nll.rs`: const-bool edge prune, diverge helpers, loop re-entry detection
- Loop fixpoint only when body can reach header again (fixes always-`break` false positives)
- Nested always-break / `if false` / `while false` examples; `hold_const_true_after` bad case
- GUIDE + LANGUAGE updated — residuals: no labeled break/continue; share ≠ full RC

### Packaging

- SemVer (`^` / `~` / exact) for path deps; local registry `.mako/registry/<name>/<ver>/`
- `makori pkg list` resolves registry-only deps; example `examples/pkg_registry/`

### Servers (beachhead Done)

- H2 multi-accept `tls_serve_h2_routes`; gRPC unary+stream live smoke script
- HTTP/HTTPS/H2/gRPC/H3-client seeds as documented in STATUS

### Product / packaging (earlier)


- `mako --version` from Cargo.toml; polished `--help`
- `makori init [path] [--name]` → `mako.toml` + `main.mko`
- `makori pkg list` — path + git deps; git shows `[fetched]` / `MISSING — run pkg fetch`
- `makori pkg fetch` — clone git deps into `.mako/deps/` (needs git + network; not default CI)
- Build/check merge fetched git trees like path deps; clear MISSING if not fetched
- `makori init [path] --workspace` → root `[workspace] members` + `lib/` + `app/` (path dep); default init unchanged
- Local workspace sketch: check/build/test/run/fmt/lint/bench + `-p`
- Example: `examples/pkg_path_dep/`
- Help honesty: `doc` / `deploy docker` described as stubs
- GUIDE + STDLIB: package / workspace / git-fetch workflow
- Homebrew formula sketch `Formula/mako.rb`
- Release checklist `docs/RELEASE.md`
- CI: cargo build + `makori test examples/testing` (no live network deps)

### Language / runtime (already in tree)

- Compiler pipeline `.mko` → C → native; `crew` / actors / arenas / Result
- `makori test`; tooling: fmt / lint / bench / doc / lsp / pkg
- OpenSSL / nghttp2 / quiche client seeds (opt-in)
- **WASI preview1:** `makori build --target wasm32-wasi` uses wasi-sdk clang
  (`wasm32-wasip1`), `-DMAKO_WASI` minimal runtime; `examples/wasi_hello.mko`,
  `wasi_args_env.mko`, `wasi_fs.mko`; `scripts/wasi-verify.sh`
- **HTTP/1.1 / HTTPS / H2 servers** + smokes (skip without OpenSSL)

### External blocker

- Not published to **homebrew-core** (needs maintainer tap/org + PR) — see STATUS

### Out of STATUS 100% bar (VISION Later)

- SIMD / GPU / optional GC / full LSP / production gRPC framework / in-process H3 server
- WASI sockets / preview2 / browser DOM
### Application C source linking (0.4.18)

`makori build`, `makori run`, and `makori test` accept repeatable
`--native-source <FILE>` arguments for explicitly compiling and linking
regular `.c` files. Paths are validated, passed without a shell, included in
incremental and direct native link paths, and rejected for WebAssembly.
## 0.6.24 - 2026-09-02 (safe crew channel packing)

- `crew.kick` retains reference-counted channel handles without deep-cloning
  unrelated payloads. Added C and native regression coverage.
