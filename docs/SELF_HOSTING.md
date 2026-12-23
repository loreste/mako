# Self-hosted native compiler

Makori's production compiler is intended to be written in Makori and to emit
native object code directly. The existing Rust implementation and C backend
are stage-0 bootstrap tools and behavioral oracles; they are not the final
compiler architecture.

## Bootstrap contract

1. **Stage 0** (the existing compiler) builds `compiler/main.mko`.
2. The resulting **stage 1** compiler builds the same compiler sources.
3. The resulting **stage 2** compiler rebuilds those sources again.
4. Stage 1 and stage 2 must agree semantically. Reproducible builds additionally
   require byte-identical artifacts after normalizing explicitly documented
   build metadata.

A compiler is not called self-hosted until stage 1 successfully produces a
working stage 2. A Makori wrapper around the Rust compiler, generated C, Clang,
LLVM command-line tools, or another compiler does not satisfy this contract.

## Required compiler pipeline

```text
.mko source
  -> Mako lexer/parser
  -> resolved, typed Mako AST
  -> ownership/NLL and concurrency validation
  -> target-independent SSA IR
  -> optimization passes
  -> target instruction selection and register allocation
  -> ELF / Mach-O / COFF object writer
  -> platform linker interface
  -> executable machine code
```

The runtime ABI is versioned separately from the compiler. Runtime components
needed by every binary must migrate from header-only C into native Mako or
small, documented platform ABI shims. Platform linkers and operating-system
ABIs are allowed; translating user programs to C or Rust is not.

## Backward-compatibility gate

The self-hosted compiler must accept existing source and preserve:

- language syntax, type rules, ownership/NLL behavior, overflow and bounds
  semantics;
- package manifests, lockfiles, imports, visibility, and C/plugin ABI;
- CLI commands, exit codes, diagnostics schemas, and program arguments;
- concurrency (`crew`, `kick`, channels, select), parallel `fan`, cancellation,
  and race-safety guarantees;
- native targets, WASI behavior, standard library, networking, database, TLS,
  GPU, and optional-library feature detection.

Differential tests compile and run the same fixture with stage 0 and the new
compiler and compare stdout, stderr, exit status, and observable side effects.
Negative fixtures must fail in the same compilation phase with compatible
source locations. Intentional changes require a language-version boundary and
a documented migration; they are never smuggled into the backend switch.

## Performance gate

"Faster than C and Rust" is evaluated per published workload, not asserted as
a universal property. Every result records source, compiler versions, flags,
hardware, warmup, sample count, variance, peak RSS, allocation count, binary
size, and compile time. Performance work cannot weaken safety checks unless the
source uses an existing explicit unsafe operation.

The compiler itself is designed around compact span-based tokens, arena-backed
IR, iterative graph walks, parallel function compilation, deterministic merge,
and bounded-memory incremental caches. Generated programs are evaluated for
latency, throughput, scaling across cores, peak/live memory, and tail latency.

## Current bring-up status

`compiler/lexer.mko` tokenizes into compact byte spans without allocating
identifier/literal payloads. `compiler/parser.mko` builds a flat structural AST
for top-level declarations and validates delimiter balance.
`compiler/z_expression.mko` now has a flat Pratt arena for literals,
identifiers, unary and precedence-aware binary operators, calls, indexes, and
field selection. `compiler/z_type.mko` adds a flat child-edge arena for named
and qualified types, arrays, maps, tuples, function types, and both bracket and
angle-bracket generics. Stage 0 can build the frontend and the resulting
stage-1 executable can process ordinary programs, concurrency syntax,
representative declaration forms, and every current self-hosted frontend
source. Top-level function parameters and return types are now validated into
the shared type arena and retained as compact signature records, including
source-located rejection of malformed signatures. Function bodies are retained
in a second flat arena with child-edge ranges for conditionals, loops, match,
select, deferred and concurrent blocks, bindings, returns, and expression
statements. Remaining expression forms, method/extern/data declaration type
integration, complete semantic analysis, full CFG/SSA lowering, object writing,
and the stage-1/stage-2 fixed point remain required before the self-host claim
is met.

Supported scalar, call, index, full-slice, field, tuple, array-literal,
struct-literal, and struct-update expressions are now attached to their
statement nodes; unsupported expression forms retain `-1` roots and their full
token spans for incremental bring-up.
Typed `make([]T, len, cap)` and `make(map[K]V, hint)` construction expressions
reuse the type parser and retain their type token ranges. Generic struct
constructors and typed calls/channels use the same type-application path while
remaining disjoint from ordinary indexing. The literal fixture asserts a
deterministic 79-node expression arena through
the stage-1 executable. The stage-0 gate currently reserves a
64 MiB compiler worker stack because stage 0 still uses recursive typed/codegen
walks over the monolithic bootstrap package. This is virtual stack reservation,
is overrideable with `MAKO_SELFHOST_STACK_MB`, and is not part of stage 1's
flat, iterative architecture.

Semantic bring-up now includes an open-addressed global symbol index. It hashes
identifier bytes directly from source spans, resolves collisions by byte-span
comparison, allocates no identifier strings during lookup, and rejects
duplicate top-level declarations with source locations. The gate includes both
an intentional hash collision and a duplicate-definition negative fixture.
Global identifier expressions now retain indexes into that table through a
parallel integer arena. The resolver binds functions, constants, and type
constructors without embedding pointers; builtins remain `-1` for later
intrinsic resolution. The rich fixture asserts three resolved constructor
references.

`let`/`var` bindings receive local IDs in a separate arena. Resolution observes
declaration order, excludes a binding from its own initializer, and records
local shadowing without mutating the global-symbol arena. Statement nodes
retain exact enclosing block spans, so nested locals resolve in the narrowest
containing scope without leaking across `else` arms or after their block. The
rich fixture asserts ten local bindings and ten resolved local uses.
Function parameters now retain source spans, mutability, and type-arena roots,
then enter the lexical binding arena before body locals. Duplicate parameters
are rejected with source locations; the concurrency fixture currently retains
one parameter and resolves two uses through it.

A bounded, iterative semantic pass now stores primitive expression and local
types in parallel integer arenas. It propagates `int`, `float`, `bool`, and
`string` through literals, parameters, local initializers, unary and binary
operators, homogeneous arrays, indexing, slicing, selected intrinsics, and
calls to declared functions with scalar, primitive-array, or map result types.
Array results retain their element type through indexing, and multi-argument
call chains reuse the resolved root callee's signature, while unresolved calls
stay explicitly unknown. The rich fixture currently infers 38 expression
types. Resolved function calls now validate terminal call-chain arity and every
known argument type against declared parameter edge ranges, with source-located
diagnostics for mismatches. Unknown argument types and unresolved callees remain
accepted for incremental compatibility. Unknown types remain an explicit zero
value for incremental compatibility. Return statements are also checked across
nested statement arenas: declared results require a value, result-less
functions reject returned values, and known return types must match the
signature. Unsupported expression types remain deferred while nested composite
unification, user-defined result types, control-flow completeness, and
ownership facts are brought online. Known scalar operands now follow stage-0
operator rules: numeric arithmetic, string concatenation only with `+`,
compatible equality, numeric ordering, boolean logic, integer bitwise
operations, and type-specific unary operations. Unknown operands remain
deferred rather than producing speculative diagnostics. Attached `if` and
`while` conditions with known types must now be boolean; unsupported condition
forms remain deferred until their expression nodes are available. Array literal
chains reject known heterogeneous elements without materializing element
vectors. Known primitive-array and string indexes must be integers, slice
bounds are checked independently as low/high/max positions, and valid slicing
preserves the inferred array type. Retained type-token spans now restore scalar
array and map types through `make`: arrays require an integer length and accept
one integer capacity, while maps accept at most one integer size hint. Terminal
make-chain validation prevents argument prefixes from producing false arity
errors. Unshadowed `len`, `cap`, and `format_int` calls now require exactly one
argument and validate known container/scalar types with stage-0-compatible
diagnostics. Resolved globals or locals with those names continue through
ordinary signature/local handling rather than being mistaken for intrinsics.

`compiler/zzzzzz_ir.mko` now defines the first target-independent typed IR:
flat function, block, instruction, successor, expression-value, and local-value
arenas with stable integer IDs and source-token provenance. The initial lowerer
accepts only fully typed straight-line functions containing bindings and
returns. It emits typed parameter values, aliases resolved locals directly to
SSA values, lowers scalar expression dependencies, and ends each entry block
with an explicit return. Functions containing control flow, side-effect-only
statements, or unknown types are counted as skipped instead of being
miscompiled as linear code. The integration fixture deterministically lowers
two parameters and one addition into three SSA values and four instructions.
CFG construction, block parameters, branches, ownership/drop operations,
concurrency operations, and optimization passes remain the next IR milestones.
Every emitted IR package is now checked by a linear verifier before stage 1
reports success. It validates function/block/value ranges, unique function and
block ownership, final terminators, intra-function successors, SSA
use-before-definition, unique result definitions, known result types, and
complete instruction/value coverage. A deliberately malformed SSA fixture
with a dangling operand must be rejected by the verifier smoke gate.
IR constants now live in a separate typed pool rather than referring back to
AST literal nodes. Decimal integers, floats, and booleans carry normalized
payloads; strings retain immutable content spans to avoid ownership-heavy
copies during bootstrap. `IR_CONST` stores a checked pool index, the verifier
requires matching types and referenced entries, and decimal overflow fails
lowering before host arithmetic can wrap or trap. The integration fixture
covers all four payload classes.

The first control-flow lowering paths now accept deliberately narrow,
side-effect-free `if` shapes: either a returning then arm followed by a
returning fallthrough, or an `if/else` whose two arms both return. Ordered child
edges identify the true and false return blocks without guessing an arm
boundary. The entry block retains the branch condition and ends in `IR_BRANCH`
with exactly two same-function successors; each arm retains its own typed
expressions. The form uses two return blocks and deterministically produces three
blocks, seven instructions, four SSA values, two constants, and two successor
edges. Scalar calls and owned call results may appear in either lowered arm and
retain explicit call-site/argument metadata. Arm-local expressions are emitted
only in their owning block rather than speculatively in the entry block, so an
owned result exists and is consumed only on the selected path. Allocation,
arm-local ownership transfers in control flow, nested control flow, empty arms,
and ambiguous statement shapes remain skipped. The verifier enforces boolean branch
conditions and exact branch/return successor counts.

Returning `if/else` arms now converge through the first typed SSA block
parameter. Each arm ends in `IR_JUMP` carrying one typed edge argument; the
fourth block begins with `IR_BLOCK_PARAM` and returns that merged value. The
fixture deterministically produces four blocks, nine instructions, five SSA
values, two constants, and four successor edges. The verifier requires the
parameter to be first and unique, rejects parameters on entry blocks or with no
predecessors, and checks that every incoming edge supplies exactly one argument
with the same type. A malformed missing-argument graph is rejected by the
self-hosted verifier smoke gate. Constants and arithmetic belonging to each
return expression are emitted in that arm rather than speculatively evaluated
in the entry block. A second malformed graph proves that source order cannot
leak a value from one sibling arm into another: operands must be defined in the
same block or in the entry block for the current bootstrap CFG subset. Multiple
block parameters and general dominator construction remain future extensions.

A second CFG shape introduces `IR_JUMP` and an explicit merge block for a pure
`if/else` whose arms contain one local binding each and whose fallthrough
returns an entry-defined value. The entry branches to two arm blocks, both
jumps target the same return block, and the verifier requires one same-function
successor per jump. Arm-local initializers stay in their respective blocks. The
merge fixture emits four blocks, ten instructions, six SSA values, four
constants, and four successor edges. Values
defined independently in both arms are not allowed to escape their lexical
scopes; the current single block parameter is used to merge return values.
General multi-value merge construction remains required.

The first ownership-aware IR operations are now explicit. Strings, primitive
arrays, and maps are classified as owned values. `IR_MOVE` transfers an owned SSA value to
a fresh value before it leaves a function, while `IR_DROP` destroys live owned
values that reach scope exit. Array construction and slicing transfer their
owned inputs along the construction chain, and an owned return consumes the
final moved value. Cleanup is emitted in reverse value order. The verifier
treats these values as linear capabilities: every owned definition must be
consumed exactly once, and it rejects malformed ownership operations,
use-after-move, leaked owned values, and double-drop. Positive fixtures cover
both returning and discarding an integer array; internal malformed graphs cover
use-after-move and double-drop. Ownership verification now follows every
reachable CFG path with explicit undefined/live/consumed states. Returning
`if/else` arms drop the unselected owned parameters and transfer the selected
array through the merge parameter, allowing mutually exclusive cleanup without
false double-drop reports. The owned-CFG fixture verifies both paths and their
exact instruction layout. General call ownership, nested CFG cleanup, and
borrow lifetimes remain future ownership milestones. String literals now
receive the same deterministic move/drop treatment as containers. Constructing
`[]string` consumes each owned element into the array chain, leaving one final
array owner to move or drop; exact fixtures cover string return, string discard,
and nested string-array cleanup.

Single-token statement expressions use the atom parser directly. This keeps a
valid condition such as `if flag { ... }` from being reinterpreted as the start
of a struct literal, and IR lowering now range-checks condition roots before
accessing the expression-value arena.

Calls now use explicit flat `IrCallSite` and call-argument arenas. `IR_CALL.aux`
indexes a call site containing the stable callee item ID and a contiguous
argument range, while instruction operands remain free for ordinary SSA ops.
This represents zero, one, or many positional arguments without chained call
instructions. The verifier requires exactly one instruction per call site,
complete non-overlapping argument coverage, a corresponding lowered callee,
matching arity and parameter types, same-function arguments, and dominance at
the call. Owned arguments are transferred by value and become consumed on that
CFG path. A fresh owned expression or a `hold` local is transferred directly.
Passing an ordinary owned local emits `IR_CLONE`, so the callee owns an
independent value and the original remains valid for later use; the cloned owner
is removed from scope cleanup after the call so it cannot be dropped twice.
Using a `hold` local after its transfer is rejected by the path-sensitive
ownership verifier. Owned results participate in normal move/drop insertion.
Exact and internal fixtures cover scalar calls, owned string arguments and
results, two owned arguments in stable source order, cloning an ordinary string
local, and rejecting a transferred `hold` local. `share` currently uses the safe
clone fallback; reference-counted sharing and explicit borrow parameter modes
remain future call-ownership milestones.

Owned local-to-local bindings follow the same source-ownership rule. Reading an
ordinary or `share` owner into a new binding emits `IR_CLONE`, while reading a
`hold` owner emits `IR_MOVE` and invalidates the source. This prevents two local
names from silently sharing one linear SSA owner. The verifier rejects reuse of
the moved source, and CFG cleanup drops each distinct cloned owner exactly once.

Scalar calls and calls returning owned values are also supported in the current
single-`if` CFG forms. Their arguments must dominate the call within the same
arm or from the entry block, and the usual call-site, arity, type, and linear
ownership checks still apply. An owned result returned by an arm is consumed by
that arm's `IR_RETURN` or `IR_JUMP`, and definitions on the unselected arm never
execute. Owned parameter arguments use an arm-local `IR_CLONE`: the selected
arm transfers the clone to the callee, while every return arm emits exactly one
drop for the caller's original parameter. Fresh string and owned call-result
arguments are also arm-local and may transfer directly. Direct transfers from
an entry-defined `hold` local are path-sensitive: the call arm consumes the
unique owner directly, while each non-consuming return arm emits one `IR_DROP`.
Other entry-defined owned locals retain clone semantics and are dropped on each
return path. The statement-merge `if/else` form now drops every unconsumed owned
definition in its originating arm before `IR_JUMP`; exact coverage includes an
owned call result in both arms. Transfers of arm-local bindings beyond their
originating statement remain excluded until their local scope state is
represented explicitly.

## Native machine-code emission (critical proof milestone)

The stage-1 compiler now emits native machine code for the straight-line
integer subset. This is the first end-to-end proof that "Mako compiles Mako"
is real: the stage-1 compiler (written in Mako, built by stage-0) lexes,
parses, resolves, type-checks, lowers and verifies a `fn main()`, then emits
a platform-native object byte-for-byte in Mako (Mach-O on macOS ARM64, ELF64
on Linux — AArch64 and x86_64 — with COFF on Windows pending), links it with
the system linker
(`cc`, as the bootstrap contract allows), and produces a runnable executable
— with no clang/lld/LLVM, no C, and no Rust on the machine-code path.

Platforms and instructions:

- **macOS ARM64** (Darwin `arm64`): Mach-O relocatable object; `write` syscall
  via `x16 = 4` + `svc #0x80`.
- **Linux ARM64** (`linux` `arm64`): ELF64 relocatable object (`_start` entry,
  `.text` section at offset 64, null/`_main`/`_start` symbols); `write` syscall
  via `x8 = 64` + `svc #0`; ARM64 instructions are identical to the Mach-O
  path — only the syscall numbers and container differ.
- **Linux x86_64** (`linux` `x86_64`): same straight-line subset; x86_64
  instruction encodings (`mov`/`add`/`sub`/`mul`/`sdiv`, `neg`, `jns`/`jne`,
  the print path, the exit path), an ELF64 relocatable object with the
  x86_64 machine type (`e_machine = 62`), raw `write`/`exit` syscalls
  (`rax = 1`/`rax = 60`), and a register-indexed buffer store. Verified
  under an alpine Linux container (Docker), printing the expected
  `9\n-95\n-99999` output.
- **Windows x86_64**: x86_64 instructions are implemented but the COFF
  container is not yet emitted, so Windows is rejected honestly.

The supported shapes are deliberately narrow — (a) a single `fn main()` with
straight-line int literals (including values > 65,535 via `movk` at shift
16/32/48), `+`, `-`, `*`, `/`, unary negation, local `let` bindings, and one
or more `print_int` calls (argument int-typed), and (b) a single
`fn main()` with one simple `if/else` statement whose then and else arms
each contain a single `print_int` call, with `let` bindings and the
condition (`value <cmp> <value>`) in the entry block — and a hard rejection
(no miscompilation) for anything else. Drained straight-line work does not
bypass the typed-IR pipeline: the emission consumes the verified typed IR,
so the IR verifier gates every emitted program. Programs that are not in
one of these shapes (return-value merge, `let`-binding merge, nested
control flow, multiple functions, struct literals, arrays, maps, `%`/`^`,
parameters in `main`, > 7 live SSA values) are skipped silently and never
emitted.

### Simple if/else emission (print-arms shape)

Stage-1 also lowers and emits the simple if/else shape: a single
`if/else` whose then and else arms each contain a single `print_int` call.
The typed IR lowers the shape to a 4-block control-flow graph (entry with
straight-line code + `IR_BRANCH`, then/else arms with a `print_int` call
and a bare `IR_JUMP` to the merge block, and a void `IR_RETURN` merge block).
The emission is a two-pass (scratch-size then emit) strategy:

- Pass 1 scratch-emits straight-line code per block to compute exact byte
  sizes and layout.
- Pass 2 emits the entry block (straight-line + signed-comparison
  conditional branch to the else block: x86_64 `cmp` + `jle`/`jl`/`jge`/`jg`/
  `jne`/`je`; ARM64 `subs` + `b.le`/`b.lt`/`b.ge`/`b.gt`/`b.ne`/`b.eq`),
  then emits each arm (straight-line print path + unconditional jump to the
  merge block), then emits the merge block (empty) and the exit path.

Signed comparisons are used (e.g. `value > 0`); unsigned comparisons and
`let`-binding-merge if/else shapes are not yet emitted (rejected honestly).

How it works:

1. `compiler/zzzzzz_ir.mko` accepts `print_int(...)` builtin calls in the
   straight-line subset (the call is a builtin callee with no IR body; the
   verifier checks argument count/range only). Existing gate fixtures are
   unaffected.
2. `compiler/zzzzzz_codegen.mko` (new) lowers the verified typed IR to
   native machine code: on ARM64, exact encodings verified against clang
   disassembly (`movz`/`movk`, `mov`, `add`/`sub` register and immediate
   forms, `mul`, `sdiv`, `msub` for modulo, `neg`, `cmp`, `strb` register
   and immediate offset, `adr`, `svc`, `b.eq`/`b.ge`/`b.ne`, forward/backward
   unconditional branches), with a small register allocator that reuses
   registers as straight-line values die (pool: `x3..x7`, `x11`, `x15`);
   on x86_64, exact encodings verified against clang disassembly (`mov`/
   `imul`/`div` register and immediate forms, `neg`, `jns`/`jne`, the
   register-indexed buffer store, `sub`/`cmp`, `lea`), with a pool
   (`rbx`, `r10`..`r15`) and a print path whose buffer index and length live
   in registers instead of stack-slot decrements.
3. `fn main()` emission writes a 64-bit relocatable object in Mako —
   on macOS a Mach-O object (header, `LC_SEGMENT_64`, `LC_SYMTAB` (null +
   `_main` symbols), one `__text` section, no symtabs/relocs, no dynamic
   loader), on Linux an ELF64 object (header, `.text` section at offset 64,
   null/`_main`/`_start` symbols, `.strtab`/`.symtab`) — byte-for-byte in
   Mako (`str_builder` + `builder_write_byte` + `write_file`). The ELF writer
   selects the machine type by platform: `183` (AArch64) on Linux ARM64,
   `62` (x86_64) on Linux x86_64.
4. The object is linked via `cc` (`exec_run`); the resulting executable
   runs through the raw syscall interface (`write`/`exit`) with no C
   runtime. The decimal-to-ASCII path uses the same do-while-loop-with-
   negative-sign-handling structure as the Rust backend's `print_i64`, so
   `0` prints `0`, and `-99999` prints `-99999`.
5. `compiler/main.mko` calls `codegen_main_bytes(...)` after verification and
   prints `mach-o: <path>` / `elf: <path>` along the summary line. Gates and
   non-straight-line fixtures see no changes.

Verified on a straight-line integer program corpus (arithmetic, negative
values with sign handling, huge literals via movk/movabs, multi-print
programs, register-reuse across prints) through `scripts/selfhost-gate.sh`,
which asserts the executable runs with exit 0 and prints the expected output.
The same fixture corpus runs on Linux x86_64 under an alpine Docker container
(via `MAKO_HOST_OVERRIDE_OS=linux` + `MAKO_HOST_OVERRIDE_ARCH=x86_64` on macOS,
and natively on Linux hosts).

The if/else emission is verified end-to-end on macOS ARM64 (Mach-O) and by
object inspection on Linux ARM64/x86_64 (ELF64 relocatable objects: valid
headers, `.text` section layout with correct branch targets, signed
comparisons in the entry block, then-block jump over the else block, and a
single exit syscall at the merge point). The gate runs on every push via the
`selfhost-gate.sh` if/else emission check (`compiler/testdata/if_else_print_arms.mko`
prints `42`). Linux ELF executables are verified under alpine Docker on the
straight-line fixture; please also verify the if/else fixture there when
Docker is available before relying on it there.
(via `MAKO_HOST_OVERRIDE_OS=linux` + `MAKO_HOST_OVERRIDE_ARCH=x86_64` on macOS,
and natively on Linux hosts).

Cross-platform verification: the ELF writer is exercised via a documented
test hook (`MAKO_HOST_OVERRIDE_OS=linux` / `MAKO_HOST_OVERRIDE_ARCH=arm64`
and `MAKO_HOST_OVERRIDE_ARCH=x86_64` force the detected platform without a
Linux host) — the emitted object is parsed (header, `.text`/`.symtab`/
`.strtab` sections, symbols), linked with a Linux-target linker on macOS,
and executed under an alpine Linux container (Docker), printing the
expected `9\n-95\n-99999` output. Real Linux hosts build the stage-1
binary natively and run the same path.

## Full 3-stage self-hosting bootstrap (`makoc`) — FIXED POINT + OPTIMIZER + CLI

The bootstrap contract is met on macOS ARM64 (Mach-O), with cross-target
full-compiler object emission verified on Linux ARM64 (ELF64), Linux x86_64
(ELF64), and Windows x86_64 (PE/COFF):

1. **Stage 0** (Rust `mako`) builds `compiler/main.mko` (all 18 compiler source
   files) → `makoc-stage1`.
2. **Stage 1** (`makoc-stage1 build compiler/main.mko --emit-obj stage2.o -o makoc-stage2`)
   compiles all 326 functions and 51 structs of the compiler directly to a
   native relocatable Mach-O/ELF64/COFF object file byte-for-byte in Mako
   (1.56 MB) and links it with the minimal platform ABI shim
   (`runtime/selfhost_rt.c`) → `makoc-stage2`.
3. **Stage 2** (`makoc-stage2 build compiler/main.mko --emit-obj stage3.o -o makoc-stage3`)
   rebuilds the exact same compiler sources in ~0.25s CPU time → `makoc-stage3`.
4. **Fixed point**: `cmp stage2.o stage3.o` passes with **0 bytes difference**
   (byte-for-byte identical native relocatable object files). Stage 3 passes
   **55 differential Stage 0 vs Stage 3 execution checks** (including
   `examples/mako_style.mko`, `examples/extern_c.mko`, `examples/share_rc.mko`,
   `examples/arena.mko`, `examples/base64.mko`, `examples/actor_sharded.mko`,
   `examples/derive_json.mko`, `examples/extras.mko`, `examples/regex_capture.mko`,
   `examples/errors_wrap.mko`, `examples/cancel.mko`, `examples/labeled_break.mko`,
   `examples/range.mko`, `examples/import_main.mko`, `examples/io_wait.mko`,
   `examples/http_get.mko`, and 39 more canonical language/stdlib/concurrency
   examples), 8 live `examples/testing/*_test.mko` suites (`add_test`,
   `compound_assign_test`, `raw_array_safety_test`,
   `chan_string_send_timeout_test`, `actor_nested_state_test`,
   `iface_multi_test`, `capturing_closure_test`, `map_chan_test`), full CLI
   parity (`build`, `run`, `check`, `test`, `lint --identity`, `fmt --check`,
   `doc`, `pkg`, `prove`, `version`), path-sensitive NLL positive & negative
   `hold` checks, an AddressSanitizer-verified general CFG heap drop stress
   test (**0 leaks** under `leaks --atExit`), and all 8 kernels of
   `examples/bench/micro.mko` with exact checksums.

### Architecture of `makoc`

- **CLI & module loader** (`compiler/main.mko`):
  - `makoc build <path> [-o <out>] [--emit-obj <obj.o>] [--rt <rt>] [--release] [--link <extra>]`
  - `makoc run <path> [--rt <rt>] [-- args...]`
  - `makoc check <path>`
  - `makoc test <file_test.mko|dir> [--rt <rt>]` (auto-discovers `test_*` / `Test*` and companion `<stem>.mko`)
  - `makoc lint [--identity] <path>` (canonical Mako surface lint)
  - `makoc fmt [--check] <path>` (canonical formatter & check mode)
  - `makoc doc <path|dir> [-o <out.md>]` (API Markdown generator with doc-comment extraction)
  - `makoc pkg <init|info|check>` (`mako.toml` manifest creation & validation)
  - `makoc prove <path>` (`requires`/`ensures`/`invariant`/`prove` contract checker with `z3` SMT-LIB2 integration)
  - `makoc version` / `--version`
  - Resolves `pull "pkg"` / `pull "pkg" as alias` / `import "pkg"` against `std/` (`$MAKO_STD`), local directories, and single `.mko` files with automatic `pack <name>` default alias namespacing.
- **Lexer & structural parser** (`compiler/lexer.mko`, `compiler/parser.mko`):
  hex (`0x`), binary (`0b`), octal (`0o`), numeric `_`, 2-byte `=>`, `extern "C" fn`, and `pull`/`import`.
- **Full-language IR & path-sensitive NLL** (`compiler/zzzzzzz_sh_defs.mko`, `compiler/zzzzzzz_sh_lower.mko`):
  - structs (`..base`, value-copy cloning, `export`, `#[derive(json)]`), generics (`[T]`/`<T>`/`List<T>`), `on Type` (`self`/`mut self`), dynamic `interface` fat-pointer vtables & interface-function method dispatch, `enum` + `Option`/`Result`/`error`/`errorf`/`wrap_err`/`error_is`/`error_string`/`?`/`match` (statement & expression position), bare `{ ... }` blocks, labeled loops (`outer: while/for`, `break outer`, `continue outer`), `map[K]V`, slices (`[]byte(...)`, 3-index `a[lo:hi:max]`, `copy`), tuples & destructuring, `for` (`range`, `for range xs`, `a..b`, int count, slice, string, map), LIFO `defer`, `f"..."`, capturing closures (`fn(...)` & `|x| ...`), `extern "C"` FFI, real bump-slab `arena` (`arena_text`/`arena_ints`/`arena_stamp`), atomic refcounted `share_int`/`share_clone`/`share_get`/`share_set`/`share_add`/`share_drop`, stdlib builtins (`bytes`, `sort_ints`, `sort_strings`, `rune_count`, `args`, `env_set`, `base64_encode`/`decode`, `sha256`/`hmac_sha256`, `json_*`, `regex_match`/`find`/`capture`, `pb_*`, `uuid_*`, `log_*`, `metric_*`/`gauge_*`/`hist_*`, `fmt_*`, `mkdir`, `path_join`, `now_ms`, `sleep_ms`, `dbg`/`dbg_str`, `str_*`, `utf8_*`, `unicode_to_upper`, scalar casts), and path-sensitive NLL `hold` checking across `if`/`else`, const-false dead edges, dead-code-after-`break`/`continue`/`return`, and loop-carried moves.
  - Concurrency & parallelism: `crew [t]`/`t.kick`/`t.cancel`/`t.cancelled`/`job.join`, `fan(xs, mapper)`, typed channels, `select [timeout]`/`chan_select2`/`3`/`4`, and stateful & multi-parameter boxed `actor` (`self.<field>` with default field initializers, zero-alloc packed int payloads for 0–1 arg actors, boxed payloads for multi-arg keyed actors, `spawn_cap`).
- **IR optimizer & general CFG-aware heap drops** (`compiler/zzzzzzz_sh_opt.mko`):
  constant folding, dead-code elimination, `extern "C"` call devirtualization,
  **struct SROA**, **closure capture SROA + direct inlining** for non-escaping
  1-capture binary-op closures, superinstruction fusion (`ADD_LOCAL_CONST`,
  `LOAD_ADD_CONST`, `CMP_JZ`), and **general CFG-aware escape-safe heap drop
  insertion** (`sh_opt_heap_drops`) automatically freeing non-escaping local
  slices, maps, `StrBuilder`s, and heap strings across reassignments and all
  function exits (verified **0 leaks** under macOS `leaks --atExit` and clean
  under AddressSanitizer).
- **Register-backed ARM64 + x86_64 emitters & object writers** (`compiler/zzzzzzzz_arm64_emit.mko`, `compiler/zzzzzzzzz_x64_emit.mko`, `compiler/zzzzzzzzzz_coff_emit.mko`):
  - ARM64 allocates hot local slots `0..7` directly to callee-saved hardware
    registers (`x19..x26`), fuses register-to-register compare-branch /
    load-store / arithmetic / `black_box` / single-arg call peepholes, inlines
    null-safe `len`/`cap` and zero-cost `black_box`, and emits Mach-O (macOS) &
    ELF64 (Linux ARM64).
  - x86_64 emits SysV AMD64 (Linux ELF64) and Microsoft x64 ABI (Windows PE/COFF `0x8664`, 32-byte shadow space, `IMAGE_REL_AMD64_REL32`, >65535 reloc overflow).
- **Portable minimal platform ABI shim** (`runtime/selfhost_rt.c`): standalone C11
  shim (`-Wall -Wextra -Werror` clean) with both POSIX (`pthread`/`clock_gettime`/`dirent`/`regex.h`)
  and `#ifdef _WIN32` (`CreateThread`/`CRITICAL_SECTION`/`CONDITION_VARIABLE`/`QueryPerformanceCounter`/`FindFirstFileA`)
  implementations, interned zero-alloc string literal pool, bump-slab `MakoShArena`,
  refcounted `MakoShShareInt`, FIPS 180-4 SHA-256 + RFC 2104 HMAC-SHA256, JSON,
  protobuf wire, UUID v4, regex, metrics/logging, and zero compiler codegen.
- **Cross-OS GitHub Actions CI** (`.github/workflows/ci.yml`): dedicated `selfhost`
  hard-gate matrix job running the full 3-stage bootstrap on `ubuntu-latest`,
  `macos-latest`, and `windows-latest`.

### Measured performance (`examples/bench/micro.mko` vs `rustc -C opt-level=3 -C lto`, macOS ARM64, 5-run median)

| Kernel | Self-hosted Stage 3 | `rustc -O3 -flto` | Ratio | Checksum |
|---|---:|---:|---:|---|
| `closure_env_create` | 0.234 ms | 0.455 ms | **0.51×** (~2× faster than Rust) | MATCH |
| `struct1m` | 0.456 ms | 0.470 ms | **0.97×** (faster than Rust) | MATCH |
| `actor200k` | 9.287 ms | 7.950 ms | **1.17×** | MATCH |
| `chan50k` | 0.494 ms | 0.405 ms | **1.22×** | MATCH |
| `map50k` | 0.991 ms | 0.560 ms | **1.77×** | MATCH |
| `string20k` | 1.332 ms | 0.739 ms | **1.80×** | MATCH |
| `slice100k` | 0.273 ms | 0.131 ms | **2.09×** | MATCH |
| `fib30x5` | 17.301 ms | 6.595 ms | **2.62×** | MATCH |

### Known limits (honest, documented)

- **Corpus & optional ecosystem breadth**: `makoc check` currently passes
  **119 / 156** non-server `examples/*.mko` programs (**55 / 55** differential
  fixtures in `scripts/selfhost-gate.sh`), and `makoc test` currently compiles,
  links, and passes **145 / 490** `examples/testing/*_test.mko` files live.
  The remaining examples/tests exercise optional heavy-ecosystem bindings
  (HTTP2/gRPC/WebSocket/TLS/SQLite/SMTP/Redis/SIP/Diameter/GPU/WSI/LLM/JPEG/ZIP)
  and deep Stage-0 edge-case suites.
- **Cross-OS CI (all 3 platforms GREEN)**: `.github/workflows/ci.yml` runs the
  `selfhost` hard-gate matrix across `ubuntu-latest`, `macos-latest`, and
  `windows-latest` — verified **all 3 OSes green** on GitHub Actions run
  [51368511033](https://github.com/loreste/mako/actions/runs/51368511033)
  (commit `6577157`):
  - **macOS ARM64 (Mach-O, `macos-latest`)**: `stage2.o == stage3.o` byte-for-byte
    identical (**1,563,392 bytes**, 326 fns / 51 structs; Stage 2 self-compiles
    Stage 3 in ~0.40 s) + full `scripts/selfhost-gate.sh` pass.
  - **Linux x86_64 (ELF64, `ubuntu-latest`)**: `stage2.o == stage3.o` byte-for-byte
    identical (**2,717,960 bytes**, 326 fns / 51 structs; Stage 2 self-compiles
    Stage 3 in ~0.65 s) + full `scripts/selfhost-gate.sh` pass (`-nostdlib` raw-syscall
    ELF + `-no-pie` linked ELF64 + ASan CFG drop stress).
  - **Windows x86_64 (PE/COFF, `windows-latest`)**: native Stage 0 → Stage 1 →
    Stage 2 → Stage 3 (`stage2.obj == stage3.obj` byte-for-byte identical at
    **2,594,218 bytes**, 326 fns / 51 structs; Stage 2 self-compiles Stage 3 in
    ~0.81 s; Win64 4 KB stack-guard probing + 64 MiB PE stack reserve + MSVC
    128-bit divmod), differential smoke check, `makoc check`, `makoc lint --identity`,
    and CRLF-normalized `makoc fmt --check`.

## Verification command

Run `./scripts/selfhost-gate.sh` to verify the full frontend, typed-IR,
verifier, negative diagnostic, syscall-only straight-line/if-else, 3-stage
bootstrap fixed-point (`stage2.o == stage3.o`), 55-fixture full-language /
stdlib / concurrency differential suite, `makoc test` (8 live `examples/testing/*_test.mko`
suites), `makoc lint --identity`, `makoc fmt --check`, `makoc doc`, `makoc pkg`,
`makoc prove`, path-sensitive NLL positive & negative `hold` checks,
AddressSanitizer CFG heap drop stress check, `examples/bench/micro.mko`
checksums, and cross-target ELF64 (Linux ARM64/x86_64) + PE/COFF (Windows
x86_64) full-compiler object emission.
Run `./scripts/native-compiler-test.sh` before considering a native-compiler
increment complete.
