#!/bin/sh
# Compare the whole deterministic run, including the certificate fingerprint.
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
fuzzer=test/blade/kernel_fuzz.blade
"$blade" fmt "$fuzzer" >"$d/fmt"
cmp "$d/fmt" "$fuzzer"
"$blade" core "$fuzzer"
for mode in dev release; do
    "$blade" "--mode=$mode" src/lex.blade src/parse.blade src/check.blade src/mir.blade \
        src/vcgen.blade src/kernel.blade src/solver.blade test/blade/support.blade \
        "$fuzzer" -o "$d/fuzz-$mode"
    "$d/fuzz-$mode" >"$d/$mode" || {
        rc=$?
        cat "$d/$mode" >&2
        fail "$mode kernel fuzz failed: $rc"
    }
done
expect_output 1 wc -l <"$d/dev"
count='[1-9][0-9]*'
grep -Exq "fuzz_proofs=$count fuzz_words=$count fuzz_false_goals=$count fuzz_rules=766 fuzz_kinds=262142 fuzz_fingerprint=[0-9]+" "$d/dev"
cmp "$d/dev" "$d/release"
cat "$d/release"
