#!/bin/sh
# Compare the whole deterministic run, including the certificate fingerprint.
. "${0%/*}/unit_common.sh"
fuzzer=test/blade/kernel_fuzz.blade
"$blade" fmt "$fuzzer" >"$d/fmt"
cmp "$d/fmt" "$fuzzer"
"$blade" core "$fuzzer"
for mode in dev release; do
    "$blade" "--mode=$mode" src/lex.blade src/parse.blade src/check.blade src/mir.blade \
        src/vcgen.blade src/kernel.blade src/solver.blade test/blade/support.blade \
        "$fuzzer" -o "$d/fuzz"
    "$d/fuzz" >"$d/$mode" || {
        rc=$?
        cat "$d/$mode" >&2
        fail "$mode kernel fuzz failed: $rc"
    }
done
[ -s "$d/dev" ] || fail "empty kernel fuzz transcript"
cmp "$d/dev" "$d/release"
cat "$d/release"
