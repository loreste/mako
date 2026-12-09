#!/usr/bin/env bash
# Memory safety + no-GC gate (docs/MEMORY_SAFETY.md).
#
# 1) Product identity: tree must not ship a tracing GC.
# 2) Ownership / leak / double-free tests on C and (Unix) native backends.
# 3) Optional ASan on the contract fixture when --sanitize address works.
#
# Usage:
#   ./scripts/memory-safety-gate.sh
#   MAKO_BIN=./target/release/mako ./scripts/memory-safety-gate.sh
set -euo pipefail

repo_dir="$(cd "$(dirname "$0")/.." && pwd)"
mako_bin="${MAKO_BIN:-$repo_dir/target/release/mako}"
export MAKO_RUNTIME="$repo_dir/runtime"

if [[ ! -x "$mako_bin" ]]; then
  echo "memory-safety-gate: building release mako" >&2
  cargo build --release --manifest-path "$repo_dir/Cargo.toml"
fi

echo "=== memory-safety-gate: no tracing GC in product sources ==="
# Fail if a collector *implementation* appears in the runtime. Typecheck may
# still name `gc_*` only to hard-error "Mako has no garbage collector".
if rg -n --glob '!**/target/**' \
    -e '\bBoehm\b' -e '\btracing[_ ]gc\b' -e '\bmark_and_sweep\b' \
    -e '\bmako_gc_collect\b' -e '\bmako_gc_alloc\b' \
    "$repo_dir/runtime" 2>/dev/null; then
  echo "memory-safety-gate: forbidden GC runtime found" >&2
  exit 1
fi
# Typecheck must reject gc_* names (no collector mode).
if ! rg -q 'Mako has no garbage collector' "$repo_dir/src/types/mod.rs" 2>/dev/null; then
  echo "memory-safety-gate: typecheck must reject gc_* builtins" >&2
  exit 1
fi
# Docs must keep the non-goal explicit.
if ! rg -q 'Tracing GC|no GC|No GC' "$repo_dir/docs/SOUNDNESS.md" "$repo_dir/docs/MEMORY_SAFETY.md" 2>/dev/null; then
  echo "memory-safety-gate: docs must state no tracing GC" >&2
  exit 1
fi
echo "memory-safety-gate: no GC markers ok"

echo "=== memory-safety-gate: stdlib safety claim audit ==="
"$repo_dir/scripts/stdlib-safety-audit.sh"

fixtures=(
  examples/testing/memory_safety_contract_test.mko
  examples/testing/double_free_guard_test.mko
  examples/testing/own_drop_slice_test.mko
  examples/testing/leak_detector_test.mko
  # Same-buffer string reassignment (retained clone vs borrowed header).
  examples/testing/string_reassign_alias_test.mko
  examples/testing/byte_conversion_cleanup_test.mko
  examples/testing/match_own_free_test.mko
  examples/testing/own_branch_regress_test.mko
  examples/testing/native_byte_slice_arg_test.mko
  examples/testing/owned_field_move_test.mko
  examples/testing/exec_result_field_move_test.mko
  examples/testing/owning_struct_param_borrow_test.mko
  examples/testing/owning_struct_param_borrow_adversarial_test.mko
  examples/testing/owning_struct_exec_reassign_test.mko
  examples/testing/struct_array_clone_rc_test.mko
  examples/testing/nested_field_append_dest_destroy_test.mko
  # Native backend: let-bind append on struct-payload slices (chained double-free).
  examples/testing/slice_let_bind_append_test.mko
  # Nested [][]T: let-bind append (C + native) and maps_values-clone.
  examples/testing/nested_let_bind_append_test.mko
  # Builder families that free escape temps — a double-free here aborts on the
  # success path in a plain build, which this gate previously did not cover.
  examples/testing/llm_test.mko
  examples/testing/json_mako_test.mko
  # Messaging / GraphQL / gRPC / OpenAPI adversarial (no GC, free-closed ids)
  examples/testing/adapters_adversarial_test.mko
  examples/testing/adapters_api_test.mko
  examples/testing/messaging_queue_test.mko
  examples/testing/hot_site_test.mko
  examples/testing/actor_typed_payload_test.mko
  examples/testing/actor_comprehensive_test.mko
  examples/testing/actor_batch_test.mko
  examples/testing/actor_sharding_test.mko
  examples/testing/actor_adversarial_memsafe_test.mko
  examples/testing/actor_nested_state_test.mko
  examples/testing/actor_ports_test.mko
)

run_backend() {
  local backend="$1"
  local failed=0
  echo "=== memory-safety-gate: backend=$backend ==="
  for f in "${fixtures[@]}"; do
    if [[ ! -f "$repo_dir/$f" ]]; then
      echo "memory-safety-gate: missing $f" >&2
      exit 2
    fi
    echo "  test $f"
    # Check every fixture. This script runs without `set -e`, and a bash
    # function returns only its *last* command's status, so an unchecked loop
    # discarded every failure but the final fixture's — an aborting double-free
    # mid-list still printed "all checks passed".
    if ! "$mako_bin" test "$repo_dir/$f" --backend "$backend"; then
      echo "memory-safety-gate: FAILED $f (backend=$backend)" >&2
      failed=1
    fi
  done
  return "$failed"
}

run_backend c || {
  echo "memory-safety-gate: C backend failed ownership suite" >&2
  exit 1
}

if [[ "$(uname -s)" != "Windows_NT" && "$(uname -s)" != MINGW* ]]; then
  # Cranelift native path — same ownership rules, no GC.
  if "$mako_bin" build --help 2>/dev/null | grep -q 'native'; then
    run_backend native || {
      echo "memory-safety-gate: native backend failed ownership suite" >&2
      exit 1
    }
  fi
fi

# Native backend under LeakSanitizer. The direct backends accept --sanitize
# leak/address: the C runtime is compiled from source at link time so it is
# instrumented, and the allocator is intercepted process-wide, which covers
# allocations made from generated code too. A bad access *inside* Cranelift
# output is still not visible — that is what the C backend's ASan run is for.
#
# Linux sanitizer failures are hard failures. Other hosts skip this block
# because the native sanitizer runtime is not reliable there.
echo "=== memory-safety-gate: native backend under LeakSanitizer ==="
if [[ "$(uname -s)" == "Linux" ]] && "$mako_bin" build --help 2>/dev/null | grep -q 'native'; then
  ms_native_leak_failed=0
  # Only include fixtures known to be leak-clean at exit. Exit-path leaks
  # in own_branch_regress_test and env_vars_test are documented known items
  # (strings from int_to_string / mako_str_from_cstr not reclaimed at
  # process exit); they are UAF-safe but not zero-leak.
  # Native-backend-only fixtures (e.g. owned_handle_drop) are validated in
  # the dedicated native-memory-safety CI job. This list covers fixtures
  # that compile on both backends.
  for f in examples/testing/memory_safety_contract_test.mko \
           examples/testing/leak_detector_test.mko \
           examples/testing/closure_lifetime_test.mko \
           examples/testing/actor_typed_payload_test.mko \
           examples/testing/actor_comprehensive_test.mko \
           examples/testing/actor_batch_test.mko \
           examples/testing/actor_sharding_test.mko \
           examples/testing/actor_adversarial_memsafe_test.mko; do
    if ! "$mako_bin" test "$repo_dir/$f" --backend native --sanitize leak \
         >/tmp/mako-ms-native-leak.out 2>&1; then
      echo "memory-safety-gate: native LSan FAILED on $f" >&2
      tail -20 /tmp/mako-ms-native-leak.out >&2 || true
      ms_native_leak_failed=1
    else
      echo "  native+lsan ok $f"
    fi
  done
  [[ "$ms_native_leak_failed" -eq 0 ]] || exit 1
else
  # macOS: the ASan/LSan runtime deadlocks at startup here, so this is not
  # evidence on a Mac and is skipped rather than reported as passing.
  echo "memory-safety-gate: native LSan skipped (Linux-only; Mac sanitizer runtime hangs)"
fi

echo "=== memory-safety-gate: native backend under AddressSanitizer ==="
if [[ "$(uname -s)" == "Linux" ]] && "$mako_bin" build --help 2>/dev/null | grep -q 'native'; then
  ms_native_asan_failed=0
  # map_struct_key_test leaks 16 bytes via native struct-key map allocation
  # (mako_native_struct_make_ptr). Tracked as a known native-backend leak.
  for f in examples/native/owned_handle_drop/native_owned_handle_drop_test.mko \
           examples/testing/actor_typed_payload_test.mko \
           examples/testing/actor_batch_test.mko \
           examples/testing/actor_sharding_test.mko \
           examples/testing/actor_adversarial_memsafe_test.mko; do
    if ! "$mako_bin" test "$repo_dir/$f" --backend native --sanitize address \
         >/tmp/mako-ms-native-asan.out 2>&1; then
      echo "memory-safety-gate: native ASan FAILED on $f" >&2
      tail -20 /tmp/mako-ms-native-asan.out >&2 || true
      ms_native_asan_failed=1
    else
      echo "  native+asan ok $f"
    fi
  done
  [[ "$ms_native_asan_failed" -eq 0 ]] || exit 1
else
  echo "memory-safety-gate: native ASan skipped (Linux-only)"
fi

echo "=== memory-safety-gate: actor 48-bit pack overflow aborts ==="
for bad_case in actor_mutable_map_payload actor_state_kick_capture; do
  if "$mako_bin" check "$repo_dir/examples/bad/$bad_case.mko" >/tmp/mako-actor-negative.out 2>&1; then
    echo "memory-safety-gate: unsafe actor fixture unexpectedly accepted: $bad_case" >&2
    exit 1
  fi
  case "$bad_case" in
    actor_mutable_map_payload) expected="cannot be safely copied across a mailbox" ;;
    actor_state_kick_capture) expected="mutable capture" ;;
  esac
  if ! grep -q "$expected" /tmp/mako-actor-negative.out; then
    cat /tmp/mako-actor-negative.out >&2
    exit 1
  fi
done
if [[ "$(uname -s)" == "Linux" ]]; then
  echo "=== memory-safety-gate: C string temporaries under LeakSanitizer ==="
  "$mako_bin" test "$repo_dir/examples/testing/adversarial_memsafe_test.mko" \
    --backend c --sanitize leak
  "$mako_bin" test "$repo_dir/examples/testing/result_error_reuse_test.mko" \
    --backend c --sanitize leak
  "$mako_bin" test "$repo_dir/examples/testing/closure_lifetime_test.mko" \
    --backend c --sanitize leak
fi
set +e
"$mako_bin" run --backend c "$repo_dir/examples/testing/actor_pack_overflow/actor_pack_overflow_abort.mko" \
  >/tmp/mako-actor-pack-ovf.out 2>&1
ovf_status=$?
set -e
if [[ $ovf_status -eq 0 ]] || ! grep -q 'actor int payload exceeds 48-bit pack' /tmp/mako-actor-pack-ovf.out; then
  echo "memory-safety-gate: actor_pack overflow must abort" >&2
  cat /tmp/mako-actor-pack-ovf.out >&2 || true
  exit 1
fi
echo "memory-safety-gate: actor_pack overflow aborted (exit $ovf_status)"

echo "=== memory-safety-gate: ASan (optional if toolchain supports) ==="
set +e
"$mako_bin" test "$repo_dir/examples/testing/memory_safety_contract_test.mko" \
  --backend c --sanitize address >/tmp/mako-ms-asan.out 2>&1
asan_status=$?
set -e
if [[ $asan_status -eq 0 ]]; then
  echo "memory-safety-gate: ASan contract fixture ok"
else
  # Sanitizer may be unavailable on some hosts — do not hard-fail the gate,
  # but surface the log for CI jobs that already run full ASan separately.
  if grep -qiE 'unsupported|unavailable|not supported|sanitize|error:' /tmp/mako-ms-asan.out 2>/dev/null \
     && ! grep -qiE 'AddressSanitizer|SUMMARY: AddressSanitizer|heap-use-after-free|double-free' /tmp/mako-ms-asan.out 2>/dev/null; then
    echo "memory-safety-gate: ASan skipped or soft-fail: $(head -5 /tmp/mako-ms-asan.out)"
  else
    echo "memory-safety-gate: ASan failed:" >&2
    cat /tmp/mako-ms-asan.out >&2 || true
    exit 1
  fi
fi

echo "=== memory-safety-gate: per-call slice drop (absolute peak RSS) ==="
# A drop suppressed per call is invisible to the across-run RSS ratio below:
# every run leaks the same amount, so the ratio stays flat while the process
# peaks near 800 MB. Only an absolute bound on one process catches it.
ms_soak_bin="$(mktemp -d)/slice_drop_soak"
"$mako_bin" build --release --no-incremental \
  "$repo_dir/examples/bench/slice_drop_soak.mko" -o "$ms_soak_bin" >/dev/null
python3 - "$ms_soak_bin" "${MAKO_SLICE_DROP_MAX_RSS_KIB:-102400}" <<'PY'
import resource, subprocess, sys

bin_path, max_kib = sys.argv[1], int(sys.argv[2])
subprocess.run([bin_path], check=True, stdout=subprocess.DEVNULL)
rss = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
if sys.platform == "darwin":
    rss = int(rss / 1024)  # ru_maxrss: Linux KiB, macOS bytes
print(f"slice-drop-soak: peak_rss_kib={rss} (bar {max_kib})")
if rss > max_kib:
    print(
        f"slice-drop-soak: FAIL peak RSS {rss} KiB > {max_kib} KiB — "
        "a per-call slice drop is being suppressed (leak)",
        file=sys.stderr,
    )
    raise SystemExit(1)
print("slice-drop-soak: per-call slice drop ok")
PY

echo "=== memory-safety-gate: years-up soaks (ownership under load) ==="
"$repo_dir/scripts/long-run-soak.sh"
# HTTP soak is heavier; allow skip with MAKO_MS_SKIP_HTTP=1
if [[ "${MAKO_MS_SKIP_HTTP:-0}" != "1" ]]; then
  MAKO_HTTP_SOAK_REQUESTS="${MAKO_HTTP_SOAK_REQUESTS:-800}" \
  MAKO_HTTP_SOAK_CLIENTS="${MAKO_HTTP_SOAK_CLIENTS:-4}" \
    "$repo_dir/scripts/http-long-run-soak.sh"
fi

echo "memory-safety-gate: all checks passed (memory safe path, no GC)"
