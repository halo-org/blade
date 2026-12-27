#!/bin/sh
# ./bootstrap.sh build && test/blade/check_kernel_self.sh
# Only the compiler and native Blade executables inspect or change source.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
boot=${1:-build}
if [ ! -x "$boot/blade_rel" ]; then ./bootstrap.sh "$boot"; fi
check_workspace "$boot/kernel-self.XXXXXXXX"
kernel=src/kernel.blade
compile() {
    "$boot/blade_rel" --mode=release src/lex.blade src/parse.blade \
        src/check.blade src/mir.blade src/vcgen.blade "$1" \
        test/blade/kernel_self_verify.blade -o "$2"
}
reject() {
    status=0
    "$1" < "$2" || status=$?
    if [ "$status" -ne "$3" ]; then
        printf 'Expected refusal %s for %s on %s, got %s\n' "$3" "$1" "$2" "$status" >&2
        exit 1
    fi
}
compile "$kernel" "$d/replay"
"$d/replay" <"$kernel" >"$d/results"
expect_output 6 wc -l <"$d/results"
for field in cursor_transitions stack_depths boolean_rows unit_transitions replayed_sequents rejected_controls; do
    expect_output 1 grep -Ec "^$field=[1-9][0-9]*$" "$d/results"
done
cat "$d/results"
# Vary the input first. In particular, stride 5 makes the cursor projection
# fail against the original linked kernel without performing a bad load.
for mutation in stride range conjunction pivot suffix passes; do
    case $mutation in
        stride|range) expected=4 ;;
        conjunction) expected=5 ;;
        pivot|suffix) expected=6 ;;
        passes) expected=7 ;;
    esac
    "$d/replay" "$mutation" < "$kernel" > "$d/$mutation.blade"
    expect_miss "unchanged $mutation mutant" cmp -s "$kernel" "$d/$mutation.blade"
    reject "$d/replay" "$d/$mutation.blade" "$expected"
    # Now hold the obligations fixed but link an incorrect implementation.
    # Compiler failures, traps and refusals at the wrong stage are not passes.
    if [ "$mutation" != stride ]; then
        compile "$d/$mutation.blade" "$d/$mutation"
        reject "$d/$mutation" "$kernel" "$expected"
    fi
done
# Test every constant column across 8-, 16-, 32- and 64-bit operands.
# Reading only bit zero makes the verifier accept a changed high bit.
lanes() {
    rm -f "$d/lanes"
    "$boot/blade_rel" --mode=release src/lex.blade src/parse.blade src/check.blade src/mir.blade src/vcgen.blade \
        "$1" test/proof/lanes.blade -o "$d/lanes"
}
lanes "$kernel"
"$d/lanes"
"$d/replay" column <"$kernel" >"$d/column.blade"
reject "$d/replay" "$d/column.blade" 9
lanes "$d/column.blade"
reject "$d/lanes" /dev/null 2
printf 'bit_columns=120 source_mutants_rejected=7 linked_kernel_mutants_rejected=6\n'
