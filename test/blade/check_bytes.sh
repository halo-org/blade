#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/encoding/bytes.blade
test=test/blade/std_bytes.blade
./check.sh --built "$bin" "$lib" "$test" >/dev/null

# The caller must prove a strict bound from the fill length and preserve
# the non-strict copy bound, independent of file order.
"$bin/blade_rel" audit --status "$test" "$lib" >"$d/status"
grep -Fq 'ensures [proved] (< result (len dst))' "$d/status"
expect_output 2 grep -Fc 'ensures [proved] (<= result (len src))' "$d/status"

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

# A prefix and its fallback must both come from the original parameter.
view() {
    cat >"$d/view" <<BLADE
(module Views (export prefix) (import)
  $5
  (fn prefix (params (s (slice u8)) (other (slice u8))) (slice u8)
    (uses (read s other)) (bounds (stack 512) (steps 1048576))
    (spec (ensures ($2 (len result) (len s))))
    (body
      (for i 0 (len s)
        (invariant (<= i (len s)))
        (body (when (== (at s i) 0) (body (return (window s 0 i))))))
      $3
      (return $4))))
BLADE
    expected=proved
    if [ "$1" != 0 ]; then expected=unproved; controls=$((controls+1)); fi
    for tier in blade1 blade_rel; do
        "$bin/$tier" audit --status "$d/view" >"$d/$tier.status"
        status "$1" "$bin/$tier" audit --strict "$d/view" >"$d/strict" 2>"$d/$tier.err"
        if [ "$1" = 24 ]; then
            [ ! -s "$d/strict" ]
            grep -Fq 'cannot rebind a read-only slice parameter' "$d/$tier.err"
        else
            cmp "$d/$tier.status" "$d/strict"
        fi
    done
    cmp "$d/blade1.status" "$d/blade_rel.status"
    cmp "$d/blade1.err" "$d/blade_rel.err"
    grep -Fq "ensures [$expected] ($2 (len result) (len s))" "$d/blade1.status"
}

runs=0 controls=0
expect_output 2 grep -Fc 'ensures [proved] (<= (len result) (len s))' "$d/status"
whole='(window s 0 (len s))'
view 0 '<=' '' "$whole" ''
view 6 '<' '' "$whole" ''
view 6 '<=' '' '"longer"' ''
view 6 '<=' '' '(window other 0 (len other))' ''
view 24 '<=' '(set! s other)' "$whole" ''
view 6 '<=' '(let s other)' "$whole" ''
view 6 '<=' '(let alias (ref s))' "$whole" ''
view 6 '<=' '' "$whole" '(fn window (params (s (slice u8)) (i u64) (n u64)) (slice u8)
  (uses (read s)) (bounds (stack 64) (steps 64)) (body (return "longer")))'

# Straight-line functions must discharge this clause during preflight,
# not just record optional evidence when auditing a loop.
for base in s other; do
    cat >"$d/sub" <<BLADE
(module Sub (export sub) (import)
  (fn sub (params (s (slice u8)) (other (slice u8)) (pos u64) (n u64)) (slice u8)
    (uses (read s other)) (bounds (stack 512) (steps 1024))
    (spec (ensures (<= (len result) (len s))))
    (body (when (== n 0) (body (return (window s 0 0)))) (window $base pos n))))
BLADE
    for cc in "$bin/blade1" "$bin/blade_rel"; do
        if [ "$base" = s ]; then
            "$cc" audit --strict "$d/sub" >"$d/proved"
            grep -Fq 'ensures [proved] (<= (len result) (len s))' "$d/proved"
        else
            status 6 "$cc" audit --strict "$d/sub" 2>"$d/err"
            grep -Fq 'Unproved VC: ensures sub:' "$d/err"
            controls=$((controls+1))
        fi
    done
done

# Both out-of-window indices still point inside the backing array. Try
# the read and write independently so neither guard can mask the other.
cat >"$d/window.blade" <<'BLADE'
(module ByteWindow (export main) (import)
  (fn main (params) u64 (uses linux) (bounds (stack 256) (steps 512))
    (body
      (var bytes (array u8 6))
      (let view (window bytes 1 2))
      (let i (argc))
      (when (!= i 2) (body (put view i 211)))
      (when (!= i 3)
        (body
          (let b (at view i))
          (when (== i 1) (body (assert (and (== b 211) (== (at bytes 2) 211)))))))
      (return 0))))
BLADE
for mode in build --mode=dev --mode=release --mode=trace; do
    fresh_build "$d/program" "$blade" "$mode" "$d/window.blade"
    status 0 "$d/program"
    status 255 "$d/program" read
    status 255 "$d/program" write only
    runs=$((runs+1)) controls=$((controls+2))
done

# Replacing the borrowed descriptor is invalid even via a forwarding call.
# A local with the same name owns its descriptor and can be reassigned.
for copy in '' '(var s (slice u8) s)'; do
    cat >"$d/rebind.blade" <<BLADE
(module Rebind (export main) (import)
  (struct Row (data (slice u8)))
  (fn replace (params (s (slice u8))) u64
    (uses (read s)) (bounds (stack 512) (steps 4096))
    (body
      (for i 0 (len s) (body (when (== (at s i) 0) (body (return i)))))
      $copy
      (set! s "longer")
      (return (len s))))
  (fn forward (params (s (slice u8))) u64
    (uses (read s)) (bounds (stack 1024) (steps 8192)) (body (return (replace s))))
  (fn main (params) u64 (bounds (stack 2048) (steps 32768))
    (body
      (var row Row (Row ""))
      (set! row.data "abc")
      (assert (== (replace "abc") 6))
      (assert (== (forward (window row.data 0 3)) 6))
      (assert (== (forward row.data) 6))
      (return (- (len row.data) 3)))))
BLADE
    for mode in --mode=dev build --mode=release --mode=trace; do
        cc=$bin/blade_rel
        if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
        if [ -z "$copy" ]; then
            status 24 "$cc" "$mode" "$d/rebind.blade" -o "$d/rejected" 2>"$d/err"
            no_output "$d/rejected"
            grep -Fq 'error[E024]: cannot rebind a read-only slice parameter' "$d/err"
            grep -Fq "copy the slice into a local 'var'" "$d/err"
            controls=$((controls+1))
        else
            fresh_build "$d/program" "$cc" "$mode" "$d/rebind.blade"
            "$d/program"
            runs=$((runs+1))
        fi
    done
done

for mode in --mode=dev build --mode=release; do
    rm -f "$d/program"
    cc=$bin/blade_rel
    set -- "$lib" "$test"
    if [ "$mode" = --mode=dev ]; then
        cc=$bin/blade1
        set -- "$test" "$lib"
    fi
    "$cc" "$mode" --nonfunc "$@" -o "$d/program"
    # Raw Release adds execution coverage beyond the audited instruction set.
    if [ "$mode" != --mode=release ]; then
        verify_both 0 "$d/program"
    fi
    "$d/program"
    runs=$((runs + 1))
    reject 'slice index' '(at src (copy-bytes dst src))'
    reject 'slice index' '(at dst (fill-bytes dst 1))'
    reject requires '(fill-bytes large 1)'
done
printf 'bytes_runs=%d bytes_controls=%d\n' "$runs" "$controls"
