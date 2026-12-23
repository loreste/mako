# Makori

Makori is a compiled language for backend and systems work. You write `.mko`
files; Makori turns them into standalone native binaries — no garbage collector,
no VM, nothing extra to install next to them at runtime.

> **Renamed from Mako.** The original name conflicted with
> [Python's Mako templating engine](https://www.makotemplates.org/), which has
> been around since 2006. To avoid confusion between the two projects, the
> language is now called **Makori**. The `mako` command still works as a
> backward-compatible alias, and the `.mko` file extension is unchanged —
> existing code requires zero modifications.

**Status: alpha (v0.8.0).** It works, it compiles real programs, people have
built things with it. It is not stable. APIs will change, features are missing,
and there are bugs. If that's fine with you, read on.

[mako-lang.com](https://mako-lang.com) · [Changelog](CHANGELOG.md) · [Roadmap](docs/ROADMAP.md) · [Status](docs/STATUS.md)

---

## Install

**Linux**

```bash
curl -fsSL https://github.com/loreste/mako/releases/latest/download/install-linux.sh | bash
source "$HOME/.local/share/mako/env.sh"
makori version
```

**macOS**

```bash
curl -fsSL https://github.com/loreste/mako/releases/latest/download/install-release.sh | bash
source "$HOME/.local/share/mako/env.sh"
```

**Windows** (PowerShell)

```powershell
irm https://github.com/loreste/mako/releases/latest/download/install-windows.ps1 | iex
```

**From source** (needs Rust):

```bash
make install
makori version
```

You do not need Rust on the machine that runs Makori. The installer downloads a
prebuilt binary bundle.

**macOS** release binaries ship with a bundled linker (LLD) — no Xcode, clang,
or any external C toolchain is required. Install and build native binaries
out of the box. **Linux** currently requires `gcc` or `clang` for linking.

---

## What it looks like

```mko
fn main() {
    let ch = make(chan[string], 4)
    crew t {
        let p = t.kick(produce(ch))
        for msg in range ch {
            print(msg)
        }
        let _ = p.join()
    }
}

fn produce(ch: chan[string]) -> int {
    let _ = ch.send("hello")
    let _ = ch.send("world")
    ch.close()
    return 0
}
```

```bash
makori init hello && cd hello
makori run main.mko
makori build --release main.mko -o hello
```

## What actually works

**Language.** Static types with local inference. `Result[T, E]` and `Option[T]`
with `?` propagation. Pattern matching with exhaustive checking and match guards.
Concise `if let` single-arm matching (`if let Some(v) = opt { ... } else { ... }`).
Enums with payloads. Generics (monomorphized). Interfaces (structural, like Go).
Closures with mutable captures. Tuples and multi-return. Integer literals in
decimal, hex (`0xFF`), binary (`0b1010`), and octal (`0o77`) with `_` separators.
`defer`. Labeled loops. F-strings with stack builders. Struct update syntax.
Iterator combinators (`xs.map(fn)`, `xs.filter(fn)`, `xs.reduce(init, fn)` on slices)
with zero-allocation inline loop codegen. Variadic parameters (`fn f(args: ...T)`).
Compile-time file embedding (`embed("file.txt")` and `embed_bytes("file.bin")`).
Conditional compilation (`#[cfg(os = "...")]` / `#[cfg(arch = "...")]`).
Pipe operator (`|>`). `prove` contracts. `live fn` hot-reload foundation.
Contextual `raw` keyword and `raw []T` non-COW arrays for zero-atomic-overhead
hot paths (while allowing `raw` as an ordinary struct field or variable name).

**Memory.** Ownership tracking with compile-time move checks and position-aware
last-use move optimization. Multi-mention statement move safety: multiple accesses
in a single statement borrow or clone cleanly without premature zeroing.
Unconditional zero-initialization of struct and tuple stack temporaries, preventing
uninitialized padding bytes from leaking. Arenas for bulk allocation (`arena`
freed on scope exit). Bounds checks in debug and release. Escape analysis.
Deterministic cleanup with copy-on-write slices — no GC. The C backend shares
owned heap backing through atomic reference counts and detaches before
mutation; borrowed views and pool-backed buffers never enter that release
path. The native backend tracks owned and borrowed values explicitly across
calls and returns. **Raw arrays** (`raw []T`) opt out of COW entirely — plain
`malloc` backing, no refcount header, no atomic ops, single-owner move
semantics with unconditional `free` at scope exit. The ownership and runtime
safety model was introduced in 0.2.4 and continues to be hardened through
adversarial tests, sanitizers, leak checks, and regression gates. It is not
formally proven complete. `unsafe` and FFI are outside the model.

**Concurrency & Parallelism.** Structured concurrency with `crew` / `kick` / `join`
where ordinary crew jobs cannot outlive their scope (no orphan tasks).
Structured nursery cancellation policies: `crew:all` (wait all), `crew:race` / `crew:any`
(first to finish cancels remaining siblings), `crew:fail_fast` (child error cancels
siblings immediately), and `crew(fail_fast=true)`. Zero-allocation small channels
via inline 4-slot ring buffers (`inline_buf[4]`) in `MakoChan`. Guaranteed blocking
client sockets on accept (`tcp_accept`, `tcp_accept_nb`, and `unix_accept` clear
inherited nonblocking flags from nonblocking listeners so worker threads do not
spin or hang on `EAGAIN`/`EWOULDBLOCK`). Typed channels (`chan[int]`, `chan[string]`,
`chan[T]`), `select` with timeouts and defaults, `fan` for parallel map.
Actors with mailboxes. No free `go` keyword — every spawned task has an owner.

**Stdlib.** HTTP/1.1 and HTTP/2 servers and clients with ALPN and chunked streaming.
TLS (OpenSSL) with multi-certificate SNI. WebSocket. JSON encoding and decoding
with streaming builders. SQLite and Postgres connection pools with transactions.
SIP parsing and building. HEP (Homer) ingest. UDP/TCP/Unix domain sockets.
Direct I/O (`mako_dio`) and memory-mapped files (`MMap`). File I/O. Regex (with RE2
backrefs and Unicode `\p{L/N}`). UUID and ULID. Base64. Binary buffers (`Buf`).
Prometheus metrics. Crypto (SHA-256, HMAC, PBKDF2, AEAD, DTLS 1.2 / SRTP, P-256).
Protobuf wire codec. gRPC unary frames and service registry. Application packs have
Go-equivalent surfaces (`strings`, `bytes`, `io`, `os/env`, `net/netip`, `math/bits`,
`hash/crc32`, `crypto/rand`, `image`, … — Makori names, not a syntax clone).
Coverage is detailed in [STDLIB.md](docs/STDLIB.md).

**Backends.** Native object code default (Cranelift). C backend
remains available via explicit `--backend c` as the oracle for sanitizers,
cross-compilation, and emit-c; unsupported native/LLVM modes hard-error instead
of silently falling back. Both backends produce standalone binaries. LLVM
release builds available with `--backend llvm --release`.
On macOS, the native backend ships with a bundled linker (LLD) — no clang or
Xcode required. On Linux, `gcc` or `clang` is needed for linking.

**Packages.** `makori pkg` manages dependencies with a lockfile, SHA-256 content
hashes, and SemVer resolution. Supports path deps, git deps, local registry,
and remote HTTPS registry. The default public registry is
`https://loreste.github.io/mako-packages` — `makori pkg get <name>` fetches
from it automatically. Packages can be signed with ed25519 and verified
on fetch.

**Tooling & Observability.** `makori fmt`, `makori lint` (including `--identity`),
`makori test` (with JSON reports and `--coverage`), `makori check` (with `--json=v1`
for IDE diagnostics), `makori doc` (API docs and search index), `makori profile`.
Deep developer tracing: hierarchical call trees (`MAKO_TRACE=tree`), Chrome Trace /
Perfetto timeline export (`MAKO_TRACE_JSON=<path>`), and channel operation telemetry
(`MAKO_TRACE_CHAN=1`), strictly zero-cost under release `-DNDEBUG`.
Interactive debugger integration with `makori debug` (LLDB with custom Mako formatters)
and `makori dap` (VS Code DAP protocol adapter). LSP server with completions,
go-to-def, references, rename, diagnostics, and inlay hints. VS Code extension.

## Built with Makori

**Zaman** — live SIP/HEP operations with capture health, active-call state,
message inspection, site history, reports, alerts, and traffic metrics.

![Zaman SIP and HEP operations overview](docs/images/zaman-overview.png)

![Zaman live traffic and call activity](docs/images/zaman-traffic.png)

## What does not work yet

- Linux native backend requires `gcc` or `clang` for linking (installer handles this)
- WASM: WASI Preview 1 only — no sockets, no TLS, no Preview 2/WIT/DOM
- Sanitizers, cross-compilation, and emit-c require explicit `--backend c`
- Full IDE visual breakpoint debugging is still maturing (`makori debug` and `makori dap` provide command-line and DAP foundations)
- Stdlib coverage is uneven — some APIs are shape-only
- No stable ABI promise
- Package registry is public but has few packages; signing lacks key rotation and revocation
- Windows: 17 fixtures fail in strict quarantine + 3 known-flaky fixtures (filesystem semantics, signals, crypto paths); HTTP engine incomplete
- Package security model is not independently audited

[STATUS.md](docs/STATUS.md) has the full honest list.

## New in 0.8.0

**Self-hosting — full 3-stage native bootstrap across macOS, Linux, and Windows (`makoc`) + contracts (`mako prove`):**

- **Mako compiles Mako (3-stage byte-identical fixed point across all 3 OSes):** `makoc` compiles all 326 functions and 51 structs of `compiler/` directly to native object code with zero Rust/C/Clang/LLVM codegen on the Stage 1+ path. Verified `stage2 == stage3` byte-for-byte identical in GitHub Actions CI across **macOS ARM64 Mach-O** (1,563,392 bytes, ~0.40 s self-compile), **Linux x86_64 ELF64** (2,717,960 bytes, ~0.65 s self-compile), and **Windows x86_64 PE/COFF** (2,594,218 bytes, ~0.81 s self-compile).
- **IR optimizer, CFG heap drops, and register-backed codegen:** struct SROA, closure capture SROA + direct inlining, general CFG-aware escape-safe heap drop insertion (verified 0 leaks under `leaks --atExit` and clean under ASan), ARM64 `x19..x26` callee-saved register allocation + peepholes (`examples/bench/micro.mko` vs `rustc -O3 -flto`: `closure_env_create` 0.51×, `struct1m` 0.97×), and Win64 4 KB stack-guard probing.
- **Full CLI & language/stdlib parity:** `makoc build`/`run`/`check`/`test`/`lint --identity`/`fmt --check`/`doc`/`pkg`/`prove`/`version`, `pull` module resolution, `extern "C"` FFI, `#[derive(json)]`, multi-arg actors, `crew`/channels/`select`/`fan`, path-sensitive NLL `hold` checks, bump-slab `arena`, refcounted `share_int`, portable POSIX + `#ifdef _WIN32` runtime shim, 55 differential Stage 0 vs Stage 3 fixtures, and 8 live test suites in `scripts/selfhost-gate.sh`.
- **Contracts & SMT verification (`requires`, `ensures`, `invariant`, `mako prove`):** function preconditions/postconditions and loop invariants enforced across all backends, plus `mako prove` with `z3` counterexample reporting.
- **Closure allocation fast path:** stack-allocates environments for non-escaping POD capturing closures.

## New in 0.7.6

**Self-hosting — native machine-code emission (critical proof + cross-platform):**

- **Stage-1 compiler emits native code** (`compiler/zzzzzz_codegen.mko`): the self-hosted compiler (written in Mako, built by stage-0) now emits a platform-native object byte-for-byte in Mako for the straight-line integer subset — a single `fn main()` with int literals, `+`, `-`, `*`, `/`, unary negation, `let` bindings and one or more `print_int` calls — linked via the system linker and running through the raw syscall interface (`write`/`exit`), no C runtime.
- **macOS ARM64** (Mach-O, `cc` link): registers as x3..x7, x11, x15; ARM64 instruction encodings verified against clang disassembly.
- **Linux ARM64** (ELF64): `_start` entry, `.text` at offset 64, null/`_main`/`_start` symbols; `write`/`exit` via `x8 = 64`/`x8 = 93` + `svc #0`.
- **Linux x86_64** (ELF64, machine type `62`): `mov`/`imul`/`div` via `movabs` for values > 2^31, `neg`, `jns`/`jne`, registers `rbx`/`r10`–`r15`, register-indexed buffer store.
- **Cross-platform test hook**: `MAKO_HOST_OVERRIDE_OS=linux` / `MAKO_HOST_OVERRIDE_ARCH=arm64` (or `x86_64`) forces the detected platform for local emission verification without a Linux host; unsupported platforms (Windows COFF) are rejected honestly.
- **`host_os()` / `host_arch()` builtins**: the compiler knows its host OS and architecture on both the C and native backends.
- **`scripts/selfhost-gate.sh`** gains a straight-line emission gate: the emitted executable must run with exit 0 and print `9\n-95\n-99999`.
- **`scripts/selfhost-gate.sh` runs on the macOS CI gate** and locally on Linux hosts; the straight-line fixture prints `9\n-95\n-99999` through the raw syscall path with no C dependency.

## New in 0.7.3

**Memory safety — nested and struct-payload slices (C + native backends):**

- **Nested `[][]T` appends:** built-in nested slice kinds (`[][]int` / `[][]string` / `[][]float` / `[][]bool` / `[][]byte`) now share one `MAKO_NESTED_ARRAY` macro with RC-tracked outer buffers end-to-end (COW appends retain inner elements on detach). `let grown = append(xs, [v])` no longer double-frees or reads a superseded buffer.
- **`[]Option[T]` / `[]Result[…]` let-bind appends (native backend):** struct-element pointer-slices now deep-clone through typed paths and drop through typed element drops — same contract as `[]struct`.
- **`maps_values` (C + native):** slice elements are cloned into the returned slab instead of shared, so the returned `[][]T` is owned — no double-free when it and the map exit together.
- All changes shipped with regression fixtures and full-suite coverage on both backends.

## New in 0.7.0

**Generics parity** — Mako's generics now match Rust's core feature set:

- **Multi-bound generics:** `fn f[T: Reader + Closer](x: T)`
- **Bounded generic structs/enums:** `struct Repo[T: Storable] { ... }`
- **Interface inheritance:** `interface Printable: Describable { ... }`
- **Default method bodies:** `fn describe(self) -> string { return "unknown" }`
- **Methods on generic structs:** `on Pair[T] { fn first(self) -> T { ... } }`
- **Where clauses:** `fn f[T](x: T) where T: A + B { ... }`
- **Associated types:** `interface Iterator { type Item; fn next(self) -> Option[Item] }`
- **Enum methods:** `on Direction { fn name(self) -> string { ... } }`
- **Fixed-size arrays:** `let buf: [int; 8192]` — const generic array types
- **Dynamic dispatch foundation:** vtables, fat pointers, and heterogeneous interface arrays

**Systems programming:**

- **Thread-local storage:** `thread_local let conn_id: int = 0`
- **Packed structs:** `#[packed] struct PageHeader { ... }` — exact byte layout
- **Process control:** `process_fork`, `process_exec`, `process_wait`, `process_pipe`, `process_dup2`, `process_setsid`
- **Hypervisor primitives:** `ioctl`, `mmap_anon`, `munmap`, `mprotect`, `mem_read/write_i64/i32/byte`
- **Scatter-gather I/O:** `writev`, `sendmsg`, `sendfile` — zero-copy block transfers
- **SIMD + bit ops:** `simd_f32x4_dot`, `simd_fma`, `clz`, `ctz`, `popcount`, `bswap64`, `rotl64`
- **Real-time safety:** `#[no_alloc]` — compiler rejects heap allocation in annotated functions

**Memory safety:**

- **COW refcount leak:** struct field replacement with same-pointer COW clones now releases the extra reference (3 codegen sites fixed)
- **View-to-owned tracking:** slice views promoted to owned via append are now freed at scope exit
- **JSON derive leak fix:** `json_merge`, `json_b`, `json_object_str` now free intermediate temporaries
- **DCE enum retention:** unit enum variants used as values no longer stripped
- **DCE method retention:** methods on reachable types are BFS-walked so transitive deps survive
- **GCC 14+ compat:** const-cast all `_of` array helper call sites

## New in 0.6.38

- **Refcounted strings:** `mako_str_clone` is O(1) — atomic refcount bump instead of `malloc + memcpy`. FayDB-class workloads see major read throughput improvements.
- **Memory safety fixes:** DCE preserves struct types referenced only via field types; `__mako_sp_*` element pointers properly scoped in while loops; struct array literals with variable elements use move-or-clone to prevent double-free and leaks.
- **Worker pool stack size:** Pool threads now use the same 8 MB stack as direct-spawned tasks, fixing stack overflow on recursive SQL evaluation (UNION queries).
- **Windows first-class:** One-liner PowerShell installer; SQL/crypto/network tests skip gracefully when platform libraries are unavailable; quarantine reduced from 18 to 14 tests.
- **Native bridge RC handling:** Borrowed strings set `_rc=0`; taken strings copy RC data into plain buffers for native ownership.

## New in 0.6.35

- **Actor early return in receive arms:** `return` inside a `receive` arm now skips to the next message instead of exiting the actor loop, enabling guard-style short-circuit logic.
- **Actor constructor parameters:** Actors accept constructor params at spawn time — `actor Engine(path: string) { ... }` / `Engine_spawn("/tmp/data.wal")`.
- **Self aliasing workaround:** When multiple `self.field` reads appear in the same call, bind to locals first to avoid aliasing issues in generated C code.

## New in 0.6.34

- **Actor typed payloads:** `receive` arms now accept `string`, multi-param, and struct payloads (not just `int`). Single `int` keeps zero-allocation packing; multi-param/non-int generates envelope structs. Closes #60.
- **Iterator invalidation prevention:** Compile-time error when mutating, reassigning, or appending to a slice while iterating over it in a `for` loop body, eliminating use-after-free and reallocation crashes.
- **Channel trylock fast path & race elimination:** Switched channel spinlocks to platform-native mutex trylocks (`pthread_mutex_trylock` / SRWLock), fully eliminating TSan races while keeping 1.21x vs Rust uncontended channel throughput.
- **Stack size safety & configurability:** Restored 8MB default thread stack to prevent stack overflows on deeply nested calls (e.g. FayDB SQL engine); added `sched_set_stack_size()` API for custom workloads.
- **Single-owner raw array use-after-move tracking:** Static compile-time tracking rejects accessing `raw []T` bindings after transfer into function calls.
- **Dead code elimination & struct retention:** Multi-package builds now accurately retain struct definitions referenced through function return types across package boundaries (issue #59).
- **Nonblocking socket accept race fix:** Linux listener cleanly blocks on client accept, preventing race conditions under high concurrency (issue #58).

## New in 0.6.33

- **`if let`:** Concise single-arm pattern matching — `if let Some(v) = expr { ... } else { ... }`. Works with Option and Result.
- **Iterator combinators:** `xs.map(fn)`, `xs.filter(fn)`, `xs.reduce(init, fn)` as methods on `[]T`. Inline loop codegen.
- **Variadic functions:** `fn log(msgs: ...string)` — `...T` in parameter position desugars to `[]T`.
- **Compile-time embed:** `embed("file.txt")` reads a file as a string literal at compile time. `embed_bytes("file.bin")` for `[]byte`.
- **Conditional compilation:** `#[cfg(os = "darwin")]` / `#[cfg(arch = "aarch64")]` on functions.
- **Contextual `raw` keyword & raw arrays (`raw []T`):** Non-COW single-owner arrays with plain `malloc` backing (zero atomic overhead). `raw` is parsed contextually for types; struct fields and variables may freely use `raw` without collisions.
- **C backend struct move safety & padding:** Fixes premature move zeroing on multi-mention statements and ensures unconditional `memset` of stack struct/tuple padding bytes.
- **Nonblocking socket accept fix:** Explicitly clears `O_NONBLOCK` on accepted client fds across all platforms so worker threads do not hit `EAGAIN` / `EWOULDBLOCK`.

## New in 0.6.32

- **Structured crew cancellation policies:** `crew:all`, `crew:race`, `crew:any`, `crew:fail_fast`, and `crew(fail_fast=true)`. Eliminates orphan tasks by construction.
- **Deep developer tracing:** `MAKO_TRACE=tree` (call tree), `MAKO_TRACE_JSON=<path>` (Chrome/Perfetto), `MAKO_TRACE_CHAN=1` (concurrency events).
- **Zero-allocation small channels:** Inline 4-slot ring buffer eliminates heap allocations for unbuffered and small channels.
- **Struct literal `memset` elision:** Skips redundant zeroing when all struct fields are provided.

See [CHANGELOG.md](CHANGELOG.md) for earlier releases.

## Concurrency

Makori has no free `go`. Every task belongs to a `crew`:

```mko
crew t {
    let a = t.kick(work(1))
    let b = t.kick(work(2))
    print(a.join())
    print(b.join())
}
// both tasks joined here, guaranteed
```

Channels are typed and work across kicked tasks:

```mko
let ch = make(chan[string], 8)
// send from one task, range-recv in another
for msg in range ch {
    print(msg)
}
```

## WebAssembly

Makori compiles to WASM via the C backend and zig (or wasi-sdk):

```bash
makori build main.mko --target wasm32-wasip1 -o main.wasm
wasmtime main.wasm
```

WASI Preview 1 is supported — args, env, filesystem (via preopens), stdout.
Networking, TLS, and stdlib areas that depend on POSIX sockets or OpenSSL are
not available in WASM. The output is a standalone `.wasm` module runnable by
wasmtime, wasmer, or any WASI-compatible runtime. Concurrency primitives
(`crew`/`kick`) run sequentially under WASM — correct behavior, single-threaded.

```bash
# With filesystem access
wasmtime --dir=./data::. main.wasm

# With env vars and args
wasmtime --env KEY=value main.wasm arg1 arg2

# Browser/edge scaffold
makori deploy wasm dist --entry main.mko --wasm app.wasm --port 8080
```

**Limitations:** WASI Preview 1 only. No Preview 2 component model, no WIT,
no browser DOM bindings, no WASM sockets. Cross-compilation requires zig on
PATH or `WASI_SDK_PATH` set.

## Errors

If a function returns `Result`, you have to handle it:

```mko
fn load(path: string) -> Result[string, string] {
    let data = read_file(path)?
    Ok(data)
}
```

## Testing

```bash
makori test examples/testing               # run all tests
makori test -r TestAdd -v                   # filter + verbose
makori test --sanitize address examples/testing  # under ASan
```

452 `*_test.mko` files under `examples/testing` (inventory 2026-09-11).
The suite is exercised under ASan and UBSan in CI.
A focused concurrency subset is exercised under TSan.

## Docs

| | |
|---|---|
| [The Makori Book](docs/book/) | Start here |
| [Language Guide](docs/GUIDE.md) | Syntax reference |
| [Standard Library](docs/STDLIB.md) | What's included |
| [CLI Reference](docs/CLI.md) | Commands and flags |
| [Examples](docs/EXAMPLES.md) | Runnable programs |
| [Performance](docs/PERFORMANCE.md) | Benchmarks (including where Makori is slower) |
| [Soundness](docs/SOUNDNESS.md) | Memory safety program |
| [Security](docs/SECURITY.md) | Safety model |
| [Status](docs/STATUS.md) | What works, what doesn't |

## Editor support

VS Code extension with syntax highlighting, LSP, format-on-save, and a dark
theme. The language server (`makori lsp`) speaks stdio JSON-RPC.
See [editors/vscode/](editors/vscode/).

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

MIT
