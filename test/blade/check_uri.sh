#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/net/uri.blade
suite=test/blade/std_uri.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null

# The parser and its caller both prove a non-strict bound. That bound
# alone must not justify an index into the input.
"$bin/blade_rel" audit --status "$suite" "$lib" >"$d/status"
expect_output 2 grep -Fc 'ensures [proved] (<= result (len s))' "$d/status"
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
    rm -f "$d/program"
    cc=$bin/blade_rel
    set -- "$lib" "$suite"
    if [ "$mode" = --mode=dev ]; then
        cc=$bin/blade1
        set -- "$suite" "$lib"
    fi
    "$cc" "$mode" --nonfunc "$@" -o "$d/program"
    # Raw Release adds execution coverage beyond the audited instruction set.
    if [ "$mode" != --mode=release ]; then
        verify_both 0 "$d/program"
    fi
    "$d/program"
    runs=$((runs + 1))
    reject 6 'Unproved VC: slice index invalid:' "$d/bad.blade" "$lib"
    for fn in uri-part parse-uri query-next percent-encode percent-decode remove-dot-segments normalize-path; do
        lower_bound "$fn" steps <"$lib" >"$d/less.blade"
        reject 53 "steps budget: $fn" "$d/less.blade" "$suite"
    done
done
printf 'uri_runs=%d uri_controls=%d\n' "$runs" "$controls"
