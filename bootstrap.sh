#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}";; esac
D=${1:-build/bootstrap}
if [ "$#" -gt 1 ] || [ -z "$D" ]; then
    printf 'usage: %s [output-directory]\n' "$0" >&2
    exit 1
fi

# Keep binary bytes (especially NUL) out of shell variables. POSIX printf
# accepts octal escapes in %b and hex integer operands for %o.
decode() (
    set -f
    IFS=$(printf ' \t\v\f\r')
    digits= operands=
    while IFS= read -r line || [ -n "$line" ]; do
        for group in ${line%%#*}; do
            case $group in *[!0-9A-Fa-f]*) echo 'invalid hex seed' >&2; exit 1;; esac
            digits=$digits$group
            while [ "${#digits}" -ge 2 ]; do
                tail=${digits#??}
                operands="$operands 0x${digits%"$tail"}"
                digits=$tail
            done
        done
    done
    [ -z "$digits" ] && [ -n "$operands" ] || { echo 'incomplete hex seed' >&2; exit 1; }
    # Split the validated 0xNN words once instead of rebuilding "$@" per byte.
    octets=$(printf '\\0%03o' $operands)
    printf '%b' "$octets"
)
executable() {
    for file do [ -x "$file" ] || chmod +x "$file"; done
}
if [ ! -d "$D" ]; then
    mkdir -p "$D"
    # A fresh build needs only one chmod for the three redirected seeds.
    # Redirection preserves the mode when it fills each file below.
    for seed in hex0 asm0 lisp0; do : >>"$D/$seed"; done
    chmod +x "$D/hex0" "$D/asm0" "$D/lisp0"
fi
decode <bootstrap/hex/hex0.hex >"$D/hex0"
executable "$D/hex0"
"$D/hex0" < bootstrap/assembler/asm0.hex > "$D/asm0"
executable "$D/asm0"
"$D/asm0" < bootstrap/lisp/lisp0.asm > "$D/lisp0"
executable "$D/lisp0"

set -- compiler/*/*.blade
"$D/lisp0" bootstrap/compiler/boot.lisp "$@" -o "$D/blade0"
executable "$D/blade0"

# Each tier may start its rebuild and verification as soon as its first
# image is written. Both shells reap every compiler even on failure.
trap 'wait' 0
trap 'exit 1' HUP INT TERM
(
    trap 'wait' 0
    trap 'exit 1' HUP INT TERM
    "$D/blade0" --internal-release "$@" -o "$D/blade_rel0"
    executable "$D/blade_rel0"
    "$D/blade_rel0" --internal-release "$@" -o "$D/blade_rel2" &
    rebuild=$!
    "$D/blade_rel0" verify "$D/blade_rel0"
    wait "$rebuild"
) &
release=$!
"$D/blade0" --internal-dev "$@" -o "$D/blade1"
executable "$D/blade1"
"$D/blade1" --internal-dev "$@" -o "$D/blade2" &
dev=$!
"$D/blade1" --internal-release "$@" -o "$D/blade_rel" &
from_dev=$!
"$D/blade1" verify "$D/blade1"
for pid in "$dev" "$release" "$from_dev"; do wait "$pid"; done
executable "$D/blade2" "$D/blade_rel" "$D/blade_rel2"

# Require the final marker too. Lisp0 accepts an empty program.
fixed=$("$D/lisp0" bootstrap/compiler/fixed.lisp "$D/blade1" "$D/blade2" \
    "$D/blade_rel" "$D/blade_rel0" "$D/blade_rel2" "$D/blade")
[ "$fixed" = 1 ] || { echo 'incomplete fixed-point check' >&2; exit 1; }
executable "$D/blade"
