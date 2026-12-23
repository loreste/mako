#!/usr/bin/env bash
set -euo pipefail

repo_dir="$(cd "$(dirname "$0")/.." && pwd)"
stage0="${MAKO_STAGE0:-$repo_dir/target/debug/mako}"
stage1="${MAKO_STAGE1_OUT:-/tmp/makoc-stage1}"
export MAKO_RUNTIME="${MAKO_SELFHOST_RUNTIME:-$repo_dir/runtime}"
# Stage 0 still performs recursive typed/codegen walks over this monolithic
# bootstrap package. Stage 1 uses flat arenas and does not inherit this setting.
export MAKO_COMPILER_STACK_MB="${MAKO_SELFHOST_STACK_MB:-64}"

if [[ ! -x "$stage0" ]]; then
  cargo build --manifest-path "$repo_dir/Cargo.toml"
fi

"$stage0" check "$repo_dir/compiler/main.mko" --no-incremental
"$stage0" check "$repo_dir/compiler/testdata/literals.mko" --no-incremental
"$stage0" build "$repo_dir/compiler/main.mko" --no-incremental -o "$stage1"

for source in \
  "$repo_dir/examples/hello.mko" \
  "$repo_dir/examples/integers.mko" \
  "$repo_dir/examples/concurrency.mko" \
  "$repo_dir/compiler/testdata/structure.mko" \
  "$repo_dir/compiler/testdata/literals.mko" \
  "$repo_dir/compiler/lexer.mko" \
  "$repo_dir/compiler/parser.mko" \
  "$repo_dir/compiler/z_expression.mko" \
  "$repo_dir/compiler/z_statement.mko" \
  "$repo_dir/compiler/z_type.mko" \
  "$repo_dir/compiler/zz_expression_attach.mko" \
  "$repo_dir/compiler/zz_symbols.mko" \
  "$repo_dir/compiler/zzz_resolution.mko" \
  "$repo_dir/compiler/zzzz_locals.mko" \
  "$repo_dir/compiler/zzzzz_types.mko" \
  "$repo_dir/compiler/zzzzzz_ir.mko" \
  "$repo_dir/compiler/zzzzzzz_sh_defs.mko" \
  "$repo_dir/compiler/zzzzzzz_sh_opt.mko" \
  "$repo_dir/compiler/zzzzzzzz_arm64_emit.mko" \
  "$repo_dir/compiler/zzzzzzzzz_x64_emit.mko" \
  "$repo_dir/compiler/zzzzzzzzzz_coff_emit.mko" \
  "$repo_dir/compiler/main.mko"
do
  result="$($stage1 "$source")"
  if [[ "$result" != tokens\ *\ items\ * ]]; then
    echo "selfhost frontend gate: unexpected output for $source: $result" >&2
    exit 1
  fi
done

literal_result="$($stage1 "$repo_dir/compiler/testdata/literals.mko")"
if [[ "$literal_result" != "tokens 172 items 3 types 0 signatures 1 parameters 0 statements 13 bodies 1 expressions 79 symbols 3 resolved 3 locals 10 local_refs 10 typed 38 ir_functions 0 ir_blocks 0 ir_instructions 0 ir_constants 0 ir_values 0 ir_skipped 1 ir_verified 0" ]]; then
  echo "selfhost frontend gate: literal arena shape changed: $literal_result" >&2
  exit 1
fi

typed_ir_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir.mko")"
if [[ "$typed_ir_result" != "tokens 42 items 1 types 3 signatures 1 parameters 2 statements 6 bodies 1 expressions 10 symbols 1 resolved 0 locals 7 local_refs 4 typed 10 ir_functions 1 ir_blocks 1 ir_instructions 10 ir_constants 4 ir_values 8 ir_skipped 0 ir_verified 8" ]]; then
  echo "selfhost frontend gate: typed IR shape changed: $typed_ir_result" >&2
  exit 1
fi

typed_ir_cfg_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_cfg.mko")"
if [[ "$typed_ir_cfg_result" != "tokens 22 items 1 types 2 signatures 1 parameters 1 statements 3 bodies 1 expressions 5 symbols 1 resolved 0 locals 1 local_refs 2 typed 5 ir_functions 1 ir_blocks 3 ir_instructions 7 ir_constants 2 ir_values 4 ir_skipped 0 ir_verified 4" ]]; then
  echo "selfhost frontend gate: typed IR CFG shape changed: $typed_ir_cfg_result" >&2
  exit 1
fi

typed_ir_if_else_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_if_else.mko")"
if [[ "$typed_ir_if_else_result" != "tokens 25 items 1 types 2 signatures 1 parameters 1 statements 3 bodies 1 expressions 5 symbols 1 resolved 0 locals 1 local_refs 2 typed 5 ir_functions 1 ir_blocks 4 ir_instructions 9 ir_constants 2 ir_values 5 ir_skipped 0 ir_verified 5" ]]; then
  echo "selfhost frontend gate: typed IR if/else shape changed: $typed_ir_if_else_result" >&2
  exit 1
fi

typed_ir_merge_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_merge.mko")"
if [[ "$typed_ir_merge_result" != "tokens 35 items 1 types 2 signatures 1 parameters 1 statements 5 bodies 1 expressions 7 symbols 1 resolved 0 locals 4 local_refs 2 typed 7 ir_functions 1 ir_blocks 4 ir_instructions 10 ir_constants 4 ir_values 6 ir_skipped 0 ir_verified 6" ]]; then
  echo "selfhost frontend gate: typed IR merge shape changed: $typed_ir_merge_result" >&2
  exit 1
fi

typed_ir_statement_merge_owned_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_statement_merge_owned.mko")"
if [[ "$typed_ir_statement_merge_owned_result" != "tokens 43 items 2 types 3 signatures 2 parameters 1 statements 5 bodies 2 expressions 7 symbols 2 resolved 2 locals 3 local_refs 1 typed 5 ir_functions 2 ir_blocks 5 ir_instructions 13 ir_constants 2 ir_values 6 ir_skipped 0 ir_verified 6" ]]; then
  echo "selfhost frontend gate: typed IR owned statement-merge shape changed: $typed_ir_statement_merge_owned_result" >&2
  exit 1
fi

typed_ir_cfg_owned_alias_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_cfg_owned_alias.mko")"
if [[ "$typed_ir_cfg_owned_alias_result" != "tokens 37 items 1 types 2 signatures 1 parameters 1 statements 6 bodies 1 expressions 6 symbols 1 resolved 0 locals 5 local_refs 2 typed 6 ir_functions 1 ir_blocks 4 ir_instructions 14 ir_constants 4 ir_values 6 ir_skipped 0 ir_verified 6" ]]; then
  echo "selfhost frontend gate: typed IR owned alias shape changed: $typed_ir_cfg_owned_alias_result" >&2
  exit 1
fi

typed_ir_owned_drop_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_owned_drop.mko")"
if [[ "$typed_ir_owned_drop_result" != "tokens 21 items 1 types 1 signatures 1 parameters 0 statements 2 bodies 1 expressions 8 symbols 1 resolved 0 locals 1 local_refs 0 typed 7 ir_functions 1 ir_blocks 1 ir_instructions 9 ir_constants 4 ir_values 7 ir_skipped 0 ir_verified 7" ]]; then
  echo "selfhost frontend gate: typed IR owned-drop shape changed: $typed_ir_owned_drop_result" >&2
  exit 1
fi

typed_ir_owned_move_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_owned_move.mko")"
if [[ "$typed_ir_owned_move_result" != "tokens 23 items 1 types 2 signatures 1 parameters 0 statements 2 bodies 1 expressions 8 symbols 1 resolved 0 locals 1 local_refs 1 typed 7 ir_functions 1 ir_blocks 1 ir_instructions 8 ir_constants 3 ir_values 7 ir_skipped 0 ir_verified 7" ]]; then
  echo "selfhost frontend gate: typed IR owned-move shape changed: $typed_ir_owned_move_result" >&2
  exit 1
fi

typed_ir_owned_cfg_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_owned_cfg.mko")"
if [[ "$typed_ir_owned_cfg_result" != "tokens 37 items 1 types 7 signatures 1 parameters 3 statements 3 bodies 1 expressions 3 symbols 1 resolved 0 locals 3 local_refs 3 typed 3 ir_functions 1 ir_blocks 4 ir_instructions 10 ir_constants 0 ir_values 4 ir_skipped 0 ir_verified 4" ]]; then
  echo "selfhost frontend gate: typed IR owned-CFG shape changed: $typed_ir_owned_cfg_result" >&2
  exit 1
fi

typed_ir_owned_string_drop_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_owned_string_drop.mko")"
if [[ "$typed_ir_owned_string_drop_result" != "tokens 15 items 1 types 1 signatures 1 parameters 0 statements 2 bodies 1 expressions 2 symbols 1 resolved 0 locals 1 local_refs 0 typed 2 ir_functions 1 ir_blocks 1 ir_instructions 4 ir_constants 2 ir_values 2 ir_skipped 0 ir_verified 2" ]]; then
  echo "selfhost frontend gate: typed IR string-drop shape changed: $typed_ir_owned_string_drop_result" >&2
  exit 1
fi

typed_ir_owned_string_move_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_owned_string_move.mko")"
if [[ "$typed_ir_owned_string_move_result" != "tokens 15 items 1 types 1 signatures 1 parameters 0 statements 2 bodies 1 expressions 2 symbols 1 resolved 0 locals 1 local_refs 1 typed 2 ir_functions 1 ir_blocks 1 ir_instructions 3 ir_constants 1 ir_values 2 ir_skipped 0 ir_verified 2" ]]; then
  echo "selfhost frontend gate: typed IR string-move shape changed: $typed_ir_owned_string_move_result" >&2
  exit 1
fi

typed_ir_owned_string_array_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_owned_string_array.mko")"
if [[ "$typed_ir_owned_string_array_result" != "tokens 19 items 1 types 1 signatures 1 parameters 0 statements 2 bodies 1 expressions 6 symbols 1 resolved 0 locals 1 local_refs 0 typed 5 ir_functions 1 ir_blocks 1 ir_instructions 7 ir_constants 3 ir_values 5 ir_skipped 0 ir_verified 5" ]]; then
  echo "selfhost frontend gate: typed IR string-array ownership shape changed: $typed_ir_owned_string_array_result" >&2
  exit 1
fi

typed_ir_call_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_call.mko")"
if [[ "$typed_ir_call_result" != "tokens 27 items 2 types 3 signatures 2 parameters 1 statements 2 bodies 2 expressions 4 symbols 2 resolved 1 locals 1 local_refs 1 typed 3 ir_functions 2 ir_blocks 2 ir_instructions 5 ir_constants 1 ir_values 3 ir_skipped 0 ir_verified 3" ]]; then
  echo "selfhost frontend gate: typed IR call shape changed: $typed_ir_call_result" >&2
  exit 1
fi

typed_ir_owned_call_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_owned_call_result.mko")"
if [[ "$typed_ir_owned_call_result" != "tokens 23 items 2 types 2 signatures 2 parameters 0 statements 2 bodies 2 expressions 3 symbols 2 resolved 1 locals 0 local_refs 0 typed 2 ir_functions 2 ir_blocks 2 ir_instructions 6 ir_constants 1 ir_values 4 ir_skipped 0 ir_verified 4" ]]; then
  echo "selfhost frontend gate: typed IR owned call-result shape changed: $typed_ir_owned_call_result" >&2
  exit 1
fi

typed_ir_owned_call_argument_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_owned_call_argument.mko")"
if [[ "$typed_ir_owned_call_argument_result" != "tokens 27 items 2 types 3 signatures 2 parameters 1 statements 2 bodies 2 expressions 4 symbols 2 resolved 1 locals 1 local_refs 1 typed 3 ir_functions 2 ir_blocks 2 ir_instructions 7 ir_constants 1 ir_values 5 ir_skipped 0 ir_verified 5" ]]; then
  echo "selfhost frontend gate: typed IR owned call-argument policy changed: $typed_ir_owned_call_argument_result" >&2
  exit 1
fi

typed_ir_multi_call_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_multi_call.mko")"
if [[ "$typed_ir_multi_call_result" != "tokens 35 items 2 types 4 signatures 2 parameters 2 statements 2 bodies 2 expressions 8 symbols 2 resolved 1 locals 2 local_refs 2 typed 7 ir_functions 2 ir_blocks 2 ir_instructions 12 ir_constants 2 ir_values 8 ir_skipped 0 ir_verified 8" ]]; then
  echo "selfhost frontend gate: typed IR multi-call shape changed: $typed_ir_multi_call_result" >&2
  exit 1
fi

typed_ir_call_clone_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_call_clone.mko")"
if [[ "$typed_ir_call_clone_result" != "tokens 35 items 2 types 3 signatures 2 parameters 1 statements 4 bodies 2 expressions 6 symbols 2 resolved 1 locals 3 local_refs 3 typed 5 ir_functions 2 ir_blocks 2 ir_instructions 9 ir_constants 1 ir_values 6 ir_skipped 0 ir_verified 6" ]]; then
  echo "selfhost frontend gate: typed IR call-clone policy changed: $typed_ir_call_clone_result" >&2
  exit 1
fi

typed_ir_cfg_call_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_cfg_call.mko")"
if [[ "$typed_ir_cfg_call_result" != "tokens 39 items 2 types 4 signatures 2 parameters 2 statements 4 bodies 2 expressions 8 symbols 2 resolved 2 locals 2 local_refs 2 typed 6 ir_functions 2 ir_blocks 4 ir_instructions 10 ir_constants 2 ir_values 6 ir_skipped 0 ir_verified 6" ]]; then
  echo "selfhost frontend gate: typed IR CFG-call shape changed: $typed_ir_cfg_call_result" >&2
  exit 1
fi

typed_ir_cfg_owned_call_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_cfg_owned_call_result.mko")"
if [[ "$typed_ir_cfg_owned_call_result" != "tokens 34 items 2 types 3 signatures 2 parameters 1 statements 4 bodies 2 expressions 6 symbols 2 resolved 2 locals 1 local_refs 1 typed 4 ir_functions 2 ir_blocks 4 ir_instructions 9 ir_constants 1 ir_values 5 ir_skipped 0 ir_verified 5" ]]; then
  echo "selfhost frontend gate: typed IR owned CFG-call result shape changed: $typed_ir_cfg_owned_call_result" >&2
  exit 1
fi

typed_ir_cfg_owned_call_argument="$($stage1 "$repo_dir/compiler/testdata/typed_ir_cfg_owned_call_argument.mko")"
if [[ "$typed_ir_cfg_owned_call_argument" != "tokens 40 items 2 types 5 signatures 2 parameters 3 statements 4 bodies 2 expressions 6 symbols 2 resolved 1 locals 3 local_refs 2 typed 5 ir_functions 2 ir_blocks 4 ir_instructions 14 ir_constants 2 ir_values 7 ir_skipped 0 ir_verified 7" ]]; then
  echo "selfhost frontend gate: typed IR owned CFG-call argument shape changed: $typed_ir_cfg_owned_call_argument" >&2
  exit 1
fi

typed_ir_cfg_hold_call_argument="$($stage1 "$repo_dir/compiler/testdata/typed_ir_cfg_hold_call_argument.mko")"
if [[ "$typed_ir_cfg_hold_call_argument" != "tokens 41 items 2 types 4 signatures 2 parameters 2 statements 5 bodies 2 expressions 7 symbols 2 resolved 1 locals 3 local_refs 2 typed 6 ir_functions 2 ir_blocks 4 ir_instructions 12 ir_constants 3 ir_values 6 ir_skipped 0 ir_verified 6" ]]; then
  echo "selfhost frontend gate: typed IR hold CFG-call argument shape changed: $typed_ir_cfg_hold_call_argument" >&2
  exit 1
fi

if typed_ir_hold_after_move_result="$($stage1 "$repo_dir/compiler/testdata/typed_ir_call_hold_after_move.mko" 2>&1)"; then
  echo "selfhost frontend gate: hold binding unexpectedly remained usable after call transfer" >&2
  exit 1
fi
if [[ "$typed_ir_hold_after_move_result" != *": typed IR verification failed: IR instruction uses consumed owned value" ]]; then
  echo "selfhost frontend gate: unexpected hold use-after-move diagnostic: $typed_ir_hold_after_move_result" >&2
  exit 1
fi

if oversized_ir_result="$("$stage1" "$repo_dir/compiler/testdata/oversized_ir_integer.mko" 2>&1)"; then
  echo "selfhost frontend gate: oversized IR integer unexpectedly accepted" >&2
  exit 1
fi
if [[ "$oversized_ir_result" != *": typed IR lowering failed: integer constant is out of range" ]]; then
  echo "selfhost frontend gate: unexpected oversized IR integer diagnostic: $oversized_ir_result" >&2
  exit 1
fi

if "$stage1" "$repo_dir/compiler/testdata/unbalanced.mko" >/dev/null 2>&1; then
  echo "selfhost frontend gate: unbalanced source unexpectedly parsed" >&2
  exit 1
fi

if "$stage1" "$repo_dir/compiler/testdata/bad_signature.mko" >/dev/null 2>&1; then
  echo "selfhost frontend gate: malformed function signature unexpectedly parsed" >&2
  exit 1
fi

if "$stage1" "$repo_dir/compiler/testdata/bad_statement.mko" >/dev/null 2>&1; then
  echo "selfhost frontend gate: malformed statement unexpectedly parsed" >&2
  exit 1
fi

if "$stage1" "$repo_dir/compiler/testdata/duplicate_symbol.mko" >/dev/null 2>&1; then
  echo "selfhost frontend gate: duplicate top-level symbol unexpectedly accepted" >&2
  exit 1
fi

if "$stage1" "$repo_dir/compiler/testdata/duplicate_parameter.mko" >/dev/null 2>&1; then
  echo "selfhost frontend gate: duplicate function parameter unexpectedly accepted" >&2
  exit 1
fi

if call_type_result="$("$stage1" "$repo_dir/compiler/testdata/bad_call_type.mko" 2>&1)"; then
  echo "selfhost frontend gate: mismatched call argument type unexpectedly accepted" >&2
  exit 1
fi
if [[ "$call_type_result" != *":4:13: function call argument type does not match parameter" ]]; then
  echo "selfhost frontend gate: unexpected call type diagnostic: $call_type_result" >&2
  exit 1
fi

if call_arity_result="$("$stage1" "$repo_dir/compiler/testdata/bad_call_arity.mko" 2>&1)"; then
  echo "selfhost frontend gate: mismatched call arity unexpectedly accepted" >&2
  exit 1
fi
if [[ "$call_arity_result" != *":4:9: function call argument count does not match declaration" ]]; then
  echo "selfhost frontend gate: unexpected call arity diagnostic: $call_arity_result" >&2
  exit 1
fi

if return_type_result="$("$stage1" "$repo_dir/compiler/testdata/bad_return_type.mko" 2>&1)"; then
  echo "selfhost frontend gate: mismatched return type unexpectedly accepted" >&2
  exit 1
fi
if [[ "$return_type_result" != *":3:16: return value type does not match function result" ]]; then
  echo "selfhost frontend gate: unexpected return type diagnostic: $return_type_result" >&2
  exit 1
fi

if return_value_result="$("$stage1" "$repo_dir/compiler/testdata/bad_return_value.mko" 2>&1)"; then
  echo "selfhost frontend gate: value returned from result-less function unexpectedly accepted" >&2
  exit 1
fi
if [[ "$return_value_result" != *":2:12: function without result type cannot return a value" ]]; then
  echo "selfhost frontend gate: unexpected result-less return diagnostic: $return_value_result" >&2
  exit 1
fi

if return_missing_result="$("$stage1" "$repo_dir/compiler/testdata/bad_return_missing.mko" 2>&1)"; then
  echo "selfhost frontend gate: missing return value unexpectedly accepted" >&2
  exit 1
fi
if [[ "$return_missing_result" != *":2:5: return value required by function declaration" ]]; then
  echo "selfhost frontend gate: unexpected missing return diagnostic: $return_missing_result" >&2
  exit 1
fi

if binary_operator_result="$("$stage1" "$repo_dir/compiler/testdata/bad_binary_operator.mko" 2>&1)"; then
  echo "selfhost frontend gate: invalid binary operands unexpectedly accepted" >&2
  exit 1
fi
if [[ "$binary_operator_result" != *":2:21: type error: cannot apply arithmetic to operands" ]]; then
  echo "selfhost frontend gate: unexpected binary operator diagnostic: $binary_operator_result" >&2
  exit 1
fi

if unary_operator_result="$("$stage1" "$repo_dir/compiler/testdata/bad_unary_operator.mko" 2>&1)"; then
  echo "selfhost frontend gate: invalid unary operand unexpectedly accepted" >&2
  exit 1
fi
if [[ "$unary_operator_result" != *":2:19: invalid unary operand" ]]; then
  echo "selfhost frontend gate: unexpected unary operator diagnostic: $unary_operator_result" >&2
  exit 1
fi

if if_condition_result="$("$stage1" "$repo_dir/compiler/testdata/bad_if_condition.mko" 2>&1)"; then
  echo "selfhost frontend gate: non-boolean if condition unexpectedly accepted" >&2
  exit 1
fi
if [[ "$if_condition_result" != *":2:8: if condition must be bool" ]]; then
  echo "selfhost frontend gate: unexpected if condition diagnostic: $if_condition_result" >&2
  exit 1
fi

if while_condition_result="$("$stage1" "$repo_dir/compiler/testdata/bad_while_condition.mko" 2>&1)"; then
  echo "selfhost frontend gate: non-boolean while condition unexpectedly accepted" >&2
  exit 1
fi
if [[ "$while_condition_result" != *":2:11: while condition must be bool" ]]; then
  echo "selfhost frontend gate: unexpected while condition diagnostic: $while_condition_result" >&2
  exit 1
fi

if array_element_result="$("$stage1" "$repo_dir/compiler/testdata/bad_array_element.mko" 2>&1)"; then
  echo "selfhost frontend gate: heterogeneous array unexpectedly accepted" >&2
  exit 1
fi
if [[ "$array_element_result" != *":2:23: array element type mismatch" ]]; then
  echo "selfhost frontend gate: unexpected array element diagnostic: $array_element_result" >&2
  exit 1
fi

if array_index_result="$("$stage1" "$repo_dir/compiler/testdata/bad_array_index.mko" 2>&1)"; then
  echo "selfhost frontend gate: non-integer array index unexpectedly accepted" >&2
  exit 1
fi
if [[ "$array_index_result" != *":2:26: index must be int" ]]; then
  echo "selfhost frontend gate: unexpected array index diagnostic: $array_index_result" >&2
  exit 1
fi

if slice_bound_result="$("$stage1" "$repo_dir/compiler/testdata/bad_slice_bound.mko" 2>&1)"; then
  echo "selfhost frontend gate: non-integer slice bound unexpectedly accepted" >&2
  exit 1
fi
if [[ "$slice_bound_result" != *":2:26: slice low bound must be int" ]]; then
  echo "selfhost frontend gate: unexpected slice bound diagnostic: $slice_bound_result" >&2
  exit 1
fi

if make_length_result="$("$stage1" "$repo_dir/compiler/testdata/bad_make_length.mko" 2>&1)"; then
  echo "selfhost frontend gate: non-integer make length unexpectedly accepted" >&2
  exit 1
fi
if [[ "$make_length_result" != *":2:31: make len must be int" ]]; then
  echo "selfhost frontend gate: unexpected make length diagnostic: $make_length_result" >&2
  exit 1
fi

if make_capacity_result="$("$stage1" "$repo_dir/compiler/testdata/bad_make_capacity.mko" 2>&1)"; then
  echo "selfhost frontend gate: non-integer make capacity unexpectedly accepted" >&2
  exit 1
fi
if [[ "$make_capacity_result" != *":2:34: make cap must be int" ]]; then
  echo "selfhost frontend gate: unexpected make capacity diagnostic: $make_capacity_result" >&2
  exit 1
fi

if make_missing_result="$("$stage1" "$repo_dir/compiler/testdata/bad_make_missing_length.mko" 2>&1)"; then
  echo "selfhost frontend gate: array make without length unexpectedly accepted" >&2
  exit 1
fi
if [[ "$make_missing_result" != *":2:19: make([]T) needs len: make([]int, n) or make([]int, n, cap)" ]]; then
  echo "selfhost frontend gate: unexpected missing make length diagnostic: $make_missing_result" >&2
  exit 1
fi

if make_map_result="$("$stage1" "$repo_dir/compiler/testdata/bad_make_map_capacity.mko" 2>&1)"; then
  echo "selfhost frontend gate: map make with capacity unexpectedly accepted" >&2
  exit 1
fi
if [[ "$make_map_result" != *":2:19: make(map[K]V) takes at most one size hint" ]]; then
  echo "selfhost frontend gate: unexpected map make diagnostic: $make_map_result" >&2
  exit 1
fi

if len_arity_result="$("$stage1" "$repo_dir/compiler/testdata/bad_len_arity.mko" 2>&1)"; then
  echo "selfhost frontend gate: len without argument unexpectedly accepted" >&2
  exit 1
fi
if [[ "$len_arity_result" != *":2:22: expected 1 args, got 0" ]]; then
  echo "selfhost frontend gate: unexpected len arity diagnostic: $len_arity_result" >&2
  exit 1
fi

if len_argument_result="$("$stage1" "$repo_dir/compiler/testdata/bad_len_argument.mko" 2>&1)"; then
  echo "selfhost frontend gate: scalar len argument unexpectedly accepted" >&2
  exit 1
fi
if [[ "$len_argument_result" != *":2:23: len needs slice/array/string/map/string_view, got int" ]]; then
  echo "selfhost frontend gate: unexpected len argument diagnostic: $len_argument_result" >&2
  exit 1
fi

if cap_argument_result="$("$stage1" "$repo_dir/compiler/testdata/bad_cap_argument.mko" 2>&1)"; then
  echo "selfhost frontend gate: string cap argument unexpectedly accepted" >&2
  exit 1
fi
if [[ "$cap_argument_result" != *":2:23: cap needs slice ([]int), got string" ]]; then
  echo "selfhost frontend gate: unexpected cap argument diagnostic: $cap_argument_result" >&2
  exit 1
fi

if format_argument_result="$("$stage1" "$repo_dir/compiler/testdata/bad_format_int_argument.mko" 2>&1)"; then
  echo "selfhost frontend gate: string format_int argument unexpectedly accepted" >&2
  exit 1
fi
if [[ "$format_argument_result" != *":2:30: argument type mismatch: expected int, got string" ]]; then
  echo "selfhost frontend gate: unexpected format_int diagnostic: $format_argument_result" >&2
  exit 1
fi

# Straight-line integer program emission gate: the stage-1 compiler emits a
# platform-native object (Mach-O on macOS, ELF on Linux, COFF on Windows)
# and links it; the resulting executable must print the expected output
# through the raw syscall path.
if [[ "$(uname -s)" == "Linux" ]]; then
  marker="elf: "
elif [[ "$(uname -s)" == "Darwin" ]]; then
  marker="mach-o: "
elif [[ "$(uname -s)" == "MINGW*" || "$(uname -s)" == "MSYS*" || "$(uname -s)" == "CYGWIN*" ]]; then
  marker="coff: "
else
  echo "selfhost frontend gate: unsupported OS for straight-line emission" >&2
  exit 1
fi
straight_result="$("$stage1" "$repo_dir/compiler/testdata/straight_line_integer.mko")"
if [[ "$straight_result" != *"$marker"* ]]; then
  echo "selfhost frontend gate: straight-line emission did not fire" >&2
  exit 1
fi
straight_exe="$(echo "$straight_result" | sed -n "s/^${marker}//p")"
if [[ -z "$straight_exe" || ! -x "$straight_exe" ]]; then
  echo "selfhost frontend gate: straight-line executable not produced" >&2
  exit 1
fi
straight_output="$("$straight_exe" 2>&1)"
straight_expected="9
-95
-99999"
if [[ "$straight_output" != "$straight_expected" ]]; then
  echo "selfhost frontend gate: straight-line output mismatch: '$straight_output'" >&2
  exit 1
fi

# Simple if/else statement emission gate: the stage-1 compiler emits a
# platform-native object for a void `fn main()` with a simple if/else
# whose arms contain print_int calls.
if_else_result="$("$stage1" "$repo_dir/compiler/testdata/if_else_print_arms.mko")"
if [[ "$if_else_result" != *"$marker"* ]]; then
  echo "selfhost frontend gate: if/else emission did not fire" >&2
  exit 1
fi
if_else_exe="$(echo "$if_else_result" | sed -n "s/^${marker}//p")"
if [[ -z "$if_else_exe" || ! -x "$if_else_exe" ]]; then
  echo "selfhost frontend gate: if/else executable not produced" >&2
  exit 1
fi
if_else_output="$("$if_else_exe" 2>&1)"
if [[ "$if_else_output" != "42" ]]; then
  echo "selfhost frontend gate: if/else output mismatch: '$if_else_output'" >&2
  exit 1
fi

# ---------------------------------------------------------------------------
# Full 3-stage self-hosting bootstrap fixed-point gate:
#   Stage 0 (Rust)  builds compiler/main.mko -> stage 1
#   Stage 1 (Mako)  builds compiler/main.mko -> stage 2 (+ stage2.o)
#   Stage 2 (Mako)  builds compiler/main.mko -> stage 3 (+ stage3.o)
#   Verify: stage2.o == stage3.o byte-for-byte, Stage 2 passes frontend/IR/
#   negative/native-emission checks, and Stage 3 matches Stage 0 output on the
#   bootstrap differential fixture.
# ---------------------------------------------------------------------------
rt_obj="/tmp/makoc-selfhost-rt.o"
stage2_obj="/tmp/makoc-stage2.o"
stage3_obj="/tmp/makoc-stage3.o"
stage2="/tmp/makoc-stage2"
stage3="/tmp/makoc-stage3"
cc -std=c11 -O2 -pthread -c "$repo_dir/runtime/selfhost_rt.c" -o "$rt_obj"

"$stage1" build "$repo_dir/compiler/main.mko" --rt "$rt_obj" --emit-obj "$stage2_obj" -o "$stage2"
"$stage2" build "$repo_dir/compiler/main.mko" --rt "$rt_obj" --emit-obj "$stage3_obj" -o "$stage3"

if ! cmp -s "$stage2_obj" "$stage3_obj"; then
  echo "selfhost bootstrap gate: stage2.o and stage3.o are NOT byte-identical!" >&2
  exit 1
fi

# Verify Stage 2 passes all internal smoke tests, literal/IR/negative/native gates,
# plus the full 45k-token sh_lower frontend pass (0.12s in self-hosted Stage 2).
stage2_sh_lower="$("$stage2" "$repo_dir/compiler/zzzzzzz_sh_lower.mko")"
if [[ "$stage2_sh_lower" != tokens\ *\ items\ * ]]; then
  echo "selfhost bootstrap gate: stage2 frontend failed on zzzzzzz_sh_lower.mko: $stage2_sh_lower" >&2
  exit 1
fi
stage2_lit="$("$stage2" "$repo_dir/compiler/testdata/literals.mko")"
if [[ "$stage2_lit" != "$literal_result" ]]; then
  echo "selfhost bootstrap gate: stage2 literal output differs from stage1: $stage2_lit" >&2
  exit 1
fi
stage2_ir="$("$stage2" "$repo_dir/compiler/testdata/typed_ir.mko")"
if [[ "$stage2_ir" != "$typed_ir_result" ]]; then
  echo "selfhost bootstrap gate: stage2 typed_ir output differs from stage1: $stage2_ir" >&2
  exit 1
fi
if "$stage2" "$repo_dir/compiler/testdata/typed_ir_call_hold_after_move.mko" >/dev/null 2>&1; then
  echo "selfhost bootstrap gate: stage2 failed to reject hold use-after-move" >&2
  exit 1
fi
stage2_straight="$("$stage2" "$repo_dir/compiler/testdata/straight_line_integer.mko")"
stage2_straight_exe="$(echo "$stage2_straight" | sed -n "s/^${marker}//p")"
if [[ "$("$stage2_straight_exe" 2>&1)" != "$straight_expected" ]]; then
  echo "selfhost bootstrap gate: stage2 straight-line output mismatch" >&2
  exit 1
fi

# Differential test: Stage 0 vs Stage 3 on selfhost_bootstrap_smoke.mko + full-language parity suite
smoke_src="$repo_dir/compiler/testdata/selfhost_bootstrap_smoke.mko"
smoke_s0_exe="/tmp/makoc-smoke-s0"
smoke_s3_exe="/tmp/makoc-smoke-s3"
"$stage0" build "$smoke_src" --no-incremental -o "$smoke_s0_exe" >/dev/null
"$stage3" build "$smoke_src" --rt "$rt_obj" -o "$smoke_s3_exe" >/dev/null
smoke_s0_out="$("$smoke_s0_exe" 2>&1)"
smoke_s3_out="$("$smoke_s3_exe" 2>&1)"
if [[ "$smoke_s0_out" != "$smoke_s3_out" ]]; then
  echo "selfhost bootstrap gate: stage0 vs stage3 output mismatch on smoke:" >&2
  echo "--- stage0 ---" >&2
  echo "$smoke_s0_out" >&2
  echo "--- stage3 ---" >&2
  echo "$smoke_s3_out" >&2
  exit 1
fi

# Comprehensive full-language parity differential fixture (generics, on Type, mut self,
# interfaces, enums, Result/?, match, tuples, maps, for, defer, f-strings, arena, fan)
parity_src="$repo_dir/compiler/testdata/selfhost_lang_parity.mko"
parity_s0_exe="/tmp/makoc-parity-s0"
parity_s3_exe="/tmp/makoc-parity-s3"
"$stage0" build --backend c "$parity_src" --no-incremental -o "$parity_s0_exe" >/dev/null
"$stage3" build "$parity_src" --rt "$rt_obj" -o "$parity_s3_exe" >/dev/null
parity_s0_out="$("$parity_s0_exe" 2>&1)"
parity_s3_out="$("$parity_s3_exe" 2>&1)"
if [[ "$parity_s0_out" != "$parity_s3_out" ]]; then
  echo "selfhost bootstrap gate: stage0 vs stage3 output mismatch on selfhost_lang_parity:" >&2
  echo "--- stage0 ---" >&2
  echo "$parity_s0_out" >&2
  echo "--- stage3 ---" >&2
  echo "$parity_s3_out" >&2
  exit 1
fi

# Canonical Mako examples differential sweep (Stage 0 vs Stage 3 native)
for ex in \
  "$repo_dir/examples/mako_style.mko" \
  "$repo_dir/examples/extern_c.mko" \
  "$repo_dir/examples/on_methods.mko" \
  "$repo_dir/examples/enum_method.mko" \
  "$repo_dir/examples/defer.mko" \
  "$repo_dir/examples/hold_move.mko" \
  "$repo_dir/examples/map.mko" \
  "$repo_dir/examples/result.mko" \
  "$repo_dir/examples/match.mko" \
  "$repo_dir/examples/iface_dyn.mko" \
  "$repo_dir/examples/concurrency.mko" \
  "$repo_dir/examples/parallel.mko" \
  "$repo_dir/examples/select_syntax.mko" \
  "$repo_dir/examples/actor.mko" \
  "$repo_dir/examples/tuples_chan.mko" \
  "$repo_dir/examples/channels.mko" \
  "$repo_dir/examples/generics_iface.mko" \
  "$repo_dir/examples/share_rc.mko" \
  "$repo_dir/examples/arena.mko" \
  "$repo_dir/examples/share_match_arm.mko" \
  "$repo_dir/examples/base64.mko" \
  "$repo_dir/examples/hold_const_false_ok.mko" \
  "$repo_dir/examples/hold_continue_ok.mko" \
  "$repo_dir/examples/cancel.mko" \
  "$repo_dir/examples/labeled_break.mko" \
  "$repo_dir/examples/range.mko" \
  "$repo_dir/examples/bytes.mko" \
  "$repo_dir/examples/convert.mko" \
  "$repo_dir/examples/slice64.mko" \
  "$repo_dir/examples/stdlib.mko" \
  "$repo_dir/examples/make_bytes.mko" \
  "$repo_dir/examples/fmt_demo.mko" \
  "$repo_dir/examples/log_ts.mko" \
  "$repo_dir/examples/metrics.mko" \
  "$repo_dir/examples/extras.mko" \
  "$repo_dir/examples/derive_json.mko" \
  "$repo_dir/examples/json_array.mko" \
  "$repo_dir/examples/pb_simple.mko" \
  "$repo_dir/examples/pb_key.mko" \
  "$repo_dir/examples/pb_varint.mko" \
  "$repo_dir/examples/sort.mko" \
  "$repo_dir/examples/regex_seed.mko" \
  "$repo_dir/examples/regex_capture.mko" \
  "$repo_dir/examples/errors_wrap.mko" \
  "$repo_dir/examples/dbg_demo.mko" \
  "$repo_dir/examples/fs_polish.mko" \
  "$repo_dir/examples/path_join.mko" \
  "$repo_dir/examples/iface_method.mko" \
  "$repo_dir/examples/iface_self.mko" \
  "$repo_dir/examples/import_main.mko" \
  "$repo_dir/examples/import_as_main.mko" \
  "$repo_dir/examples/actor_sharded.mko" \
  "$repo_dir/examples/io_wait.mko" \
  "$repo_dir/examples/http_get.mko"
do
  ex_s0_exe="/tmp/makoc-ex-s0"
  ex_s3_exe="/tmp/makoc-ex-s3"
  "$stage0" build "$ex" --no-incremental -o "$ex_s0_exe" >/dev/null 2>/dev/null
  "$stage3" build "$ex" --rt "$rt_obj" -o "$ex_s3_exe" >/dev/null
  ex_s0_out="$("$ex_s0_exe" 2>/dev/null)"
  ex_s3_out="$("$ex_s3_exe" 2>/dev/null)"
  if [[ "$ex_s0_out" != "$ex_s3_out" ]]; then
    echo "selfhost bootstrap gate: stage0 vs stage3 mismatch on $ex" >&2
    echo "--- stage0 ---" >&2
    echo "$ex_s0_out" >&2
    echo "--- stage3 ---" >&2
    echo "$ex_s3_out" >&2
    exit 1
  fi
done

# CLI parity checks: version, check (path-sensitive NLL positive & negative), run, test, lint, fmt, doc, pkg, prove, and microbench checksums
"$stage3" version >/dev/null
"$stage3" check "$repo_dir/examples/hold_if_return_ok.mko" >/dev/null
"$stage3" check "$repo_dir/examples/hold_break_ok.mko" >/dev/null
"$stage3" check "$repo_dir/examples/hold_reassign.mko" >/dev/null
"$stage3" test "$repo_dir/examples/testing/add_test.mko" --rt "$rt_obj" >/dev/null
"$stage3" test "$repo_dir/examples/testing/compound_assign_test.mko" --rt "$rt_obj" >/dev/null
"$stage3" test "$repo_dir/examples/testing/raw_array_safety_test.mko" --rt "$rt_obj" >/dev/null
"$stage3" test "$repo_dir/examples/testing/chan_string_send_timeout_test.mko" --rt "$rt_obj" >/dev/null
"$stage3" test "$repo_dir/examples/testing/actor_nested_state_test.mko" --rt "$rt_obj" >/dev/null
"$stage3" test "$repo_dir/examples/testing/iface_multi_test.mko" --rt "$rt_obj" >/dev/null
"$stage3" test "$repo_dir/examples/testing/capturing_closure_test.mko" --rt "$rt_obj" >/dev/null
"$stage3" test "$repo_dir/examples/testing/map_chan_test.mko" --rt "$rt_obj" >/dev/null
"$stage3" lint --identity "$repo_dir/compiler/testdata/selfhost_lang_parity.mko" >/dev/null
"$stage3" fmt --check "$repo_dir/compiler/testdata/selfhost_lang_parity.mko" >/dev/null
"$stage3" doc "$repo_dir/compiler/testdata/selfhost_lang_parity.mko" -o /tmp/makoc-doc-gate.md >/dev/null
rm -f /tmp/makoc-doc-gate.md /tmp/makoc-pkg-gate.toml
"$stage3" pkg init gateapp /tmp/makoc-pkg-gate.toml >/dev/null
"$stage3" pkg check /tmp/makoc-pkg-gate.toml >/dev/null
rm -f /tmp/makoc-pkg-gate.toml
"$stage3" prove "$repo_dir/examples/testing/contracts_test.mko" >/dev/null
printf 'fn bad() requires false {}\n' > /tmp/makoc-bad-prove.mko
if "$stage3" prove /tmp/makoc-bad-prove.mko >/dev/null 2>&1; then
  echo "selfhost bootstrap gate: makoc prove unexpectedly accepted requires false" >&2
  exit 1
fi
rm -f /tmp/makoc-bad-prove.mko

# General CFG-aware heap drop stress check under AddressSanitizer (0 double-free / 0 UAF)
cat << 'EOF' > /tmp/makoc-drop-stress.mko
fn work(n: int) -> int {
    let mut total = 0
    let mut i = 0
    while i < n {
        let mut xs = make([]int, 0, 16)
        xs = append(xs, i)
        xs = append(xs, i + 1)
        let mut m = make(map[int]int)
        m[1] = xs[0] + xs[1]
        let sb = str_builder()
        builder_write(sb, "v=")
        let num = format_int(m[1])
        builder_write(sb, num)
        let mut s = builder_string(sb)
        s = s + "!"
        total = total + len(s)
        if i == n - 1 { return total }
        i = i + 1
    }
    return total
}
fn main() { print_int(work(500)) }
EOF
"$stage3" build /tmp/makoc-drop-stress.mko --emit-obj /tmp/makoc-drop-stress.o >/dev/null
asan_pie_flag=""
if [[ "$(uname -s)" == "Linux" ]]; then asan_pie_flag="-no-pie"; fi
cc -O2 $asan_pie_flag -fsanitize=address -pthread /tmp/makoc-drop-stress.o "$repo_dir/runtime/selfhost_rt.c" -o /tmp/makoc-drop-stress-asan
if [[ "$(/tmp/makoc-drop-stress-asan)" != "2945" ]]; then
  echo "selfhost bootstrap gate: ASan CFG drop stress output mismatch" >&2
  exit 1
fi
rm -f /tmp/makoc-drop-stress.mko /tmp/makoc-drop-stress.o /tmp/makoc-drop-stress-asan

# Verify all 8 kernels of examples/bench/micro.mko build and execute with exact checksums on Stage 3
micro_s3_exe="/tmp/makoc-micro-s3"
"$stage3" build "$repo_dir/examples/bench/micro.mko" --rt "$rt_obj" -o "$micro_s3_exe" >/dev/null
micro_out="$("$micro_s3_exe" 2>&1)"
for expected_ck in 4160200 1000000000000 100000 2499950000 188890 1249975000 200000 43000000; do
  if [[ "$micro_out" != *"$expected_ck"* ]]; then
    echo "selfhost bootstrap gate: bench/micro.mko missing expected checksum $expected_ck" >&2
    exit 1
  fi
done

# Path-sensitive NLL negative `hold` use-after-move checks in Stage 3
for bad_hold in \
  "$repo_dir/compiler/testdata/selfhost_bad_hold_move.mko" \
  "$repo_dir/examples/bad/hold_use_after_move.mko" \
  "$repo_dir/examples/bad/hold_if_else_after.mko" \
  "$repo_dir/examples/bad/hold_loop_carried.mko"
do
  if bad_hold_out="$("$stage3" check "$bad_hold" 2>&1)"; then
    echo "selfhost bootstrap gate: stage3 unexpectedly accepted moved hold value in $bad_hold" >&2
    exit 1
  fi
  if [[ "$bad_hold_out" != *"use of moved hold value"* ]]; then
    echo "selfhost bootstrap gate: unexpected stage3 hold diagnostic for $bad_hold: $bad_hold_out" >&2
    exit 1
  fi
done

# Cross-target ELF64 (Linux ARM64, Linux x86_64) & PE/COFF (Windows x86_64) full-compiler object emission
MAKO_HOST_OVERRIDE_OS=linux MAKO_HOST_OVERRIDE_ARCH=arm64 "$stage3" build "$repo_dir/compiler/main.mko" --emit-obj /tmp/makoc-elf-arm64.o >/dev/null
MAKO_HOST_OVERRIDE_OS=linux MAKO_HOST_OVERRIDE_ARCH=x86_64 "$stage3" build "$repo_dir/compiler/main.mko" --emit-obj /tmp/makoc-elf-x64.o >/dev/null
MAKO_HOST_OVERRIDE_OS=windows MAKO_HOST_OVERRIDE_ARCH=x86_64 "$stage3" build "$repo_dir/compiler/main.mko" --emit-obj /tmp/makoc-win64.obj >/dev/null

echo "selfhost frontend + 3-stage bootstrap fixed-point + full-language parity gate: ok"
