#!/bin/sh
# The proof must reject actual changes to each part of the machine.
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp proof.c kernel.h "$tmp"
mutant() {
    sed "$1" kernel.c > "$tmp/kernel.c"
    $CC $FLAGS kernel.c "$tmp/proof.c" -o "$tmp/check"
    if "$tmp/check" > "$tmp/output" 2>&1; then
        echo "unsound proof accepted mutant: $2" >&2
        exit 1
    fi
    grep -Fx "unproved: $2" "$tmp/output"
}
mutant 's/height == STACK/height > STACK/' 'stack access'
mutant 's/sub(POS, n, r)/sub(POS, n, 0)/' 'input access'
mutant 's/sub(DEC, r, one)/sub(DEC, r, (one \& 0))/' 'strict fuel decrease'
mutant 's/if (b != implies(a, f))/if (f \&\& b != implies(a, f))/' 'rule soundness'
