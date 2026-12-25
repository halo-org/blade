#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
lib=src/std/uri.blade
suite=test/blade/std_uri.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null
d=$(mktemp -d "$bin/uri.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM

# The parser and its caller both prove a non-strict bound. That bound
# alone must not justify an index into the input.
"$bin/blade_rel" audit --status "$suite" "$lib" >"$d/status"
[ "$(grep -Fc 'ensures [proved] (<= result (len s))' "$d/status")" -eq 2 ]
cat >"$d/input" <<'BLADE'
(module Misuse (export main) (import Uri)
  (fn invalid (params (s (slice u8)) (out (ref UriParts))) u64
    (uses (read s) (write out))
    (bounds (stack 2048) (steps 20000000))
    (spec (ensures (== result 0)))
    (body (let x (at s (parse-uri s out))) (return 0)))
  (fn main (params) u64 (bounds (stack 8192) (steps 30000000))
    (body (var p UriParts) (return (invalid "x" (ref p))))))
BLADE
"$bin/blade_rel" fmt "$d/input" >"$d/bad.blade"

reduce_steps() {
    active=no
    while IFS= read -r line; do
        case $line in
            "  (fn $fn"|"  (fn $fn "*) active=yes ;;
            "    (bounds "*)
                if [ "$active" = yes ]; then
                    tail=${line#*"(steps "}
                    value=${tail%%")"*}
                    line=${line%"$tail"}$((value - 1))${tail#"$value"}
                    active=no
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib"
}

reject() {
    expected=$1 reason=$2 status=0
    shift 2
    "$cc" "$mode" --nonfunc "$@" -o "$d/rejected" 2>"$d/error" || status=$?
    if [ "$status" -ne "$expected" ] || [ -e "$d/rejected" ] ||
       ! grep -Fq "$reason" "$d/error"; then
        cat "$d/error" >&2
        echo "$mode: expected $reason (exit $expected), got $status" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

runs=0 controls=0
for mode in --mode=dev build --mode=release; do
    cc=$bin/blade_rel
    set -- "$lib" "$suite"
    if [ "$mode" = --mode=dev ]; then
        cc=$bin/blade1
        set -- "$suite" "$lib"
    fi
    "$cc" "$mode" --nonfunc "$@" -o "$d/program"
    # Raw Release adds execution coverage beyond the audited instruction set.
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/program"
        "$bin/blade_rel" verify "$d/program"
    fi
    "$d/program"
    runs=$((runs + 1))
    reject 6 'Unproved VC: slice index invalid:' "$d/bad.blade" "$lib"
    for fn in uri-part parse-uri query-next percent-encode percent-decode remove-dot-segments normalize-path; do
        reduce_steps >"$d/less.blade"
        reject 53 "steps budget: $fn" "$d/less.blade" "$suite"
    done
done
printf 'uri_runs=%d uri_controls=%d\n' "$runs" "$controls"
