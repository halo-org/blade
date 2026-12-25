#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/bytes.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/bytes.blade
test=test/blade/std_bytes.blade
./check.sh --built "$bin" "$lib" "$test" >/dev/null

# The caller must prove a strict bound from the fill length and preserve
# the non-strict copy bound, independent of file order.
"$bin/blade_rel" audit --status "$test" "$lib" >"$d/status"
grep -Fq 'ensures [proved] (< result (len dst))' "$d/status"
[ "$(grep -Fc 'ensures [proved] (<= result (len src))' "$d/status")" -eq 2 ]

reject() {
    reason=$1 expression=$2
    cat >"$d/input" <<BLADE
(module Misuse (export main) (import Bytes)
  (fn invalid (params (dst (mut-slice u8)) (src (slice u8))) u64
    (uses (write dst) (read src))
    (bounds (stack 131072) (steps 100000000))
    (spec (requires (<= (len dst) 65536)) (ensures (== result 0)))
    (body (var large (array u8 65537)) (let x $expression) (return 0)))
  (fn main (params) u64 (bounds (stack 262144) (steps 1000000000))
    (body (var a (array u8 1)) (return (invalid a "x")))))
BLADE
    "$cc" fmt "$d/input" >"$d/bad.blade"
    status=0
    "$cc" "$mode" --nonfunc "$d/bad.blade" "$lib" -o "$d/rejected" 2>"$d/err" || status=$?
    if [ "$status" -ne 6 ] || [ -e "$d/rejected" ] ||
       ! grep -Fq "Unproved VC: $reason invalid:" "$d/err"; then
        cat "$d/err" >&2
        echo "Expected $reason rejection for $expression, got $status" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

runs=0 controls=0
for mode in --mode=dev build --mode=release; do
    cc=$bin/blade_rel
    set -- "$lib" "$test"
    if [ "$mode" = --mode=dev ]; then
        cc=$bin/blade1
        set -- "$test" "$lib"
    fi
    "$cc" "$mode" --nonfunc "$@" -o "$d/program"
    # Raw Release adds execution coverage beyond the audited instruction set.
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/program"
        "$bin/blade_rel" verify "$d/program"
    fi
    "$d/program"
    runs=$((runs + 1))
    reject 'slice index' '(at src (copy-bytes dst src))'
    reject 'slice index' '(at dst (fill-bytes dst 1))'
    reject requires '(fill-bytes large 1)'
done
printf 'bytes_runs=%d bytes_controls=%d\n' "$runs" "$controls"
