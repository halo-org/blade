#!/bin/sh
export CDPATH=
. "${0%/*}/unit_common.sh"
. test/blade/check_common.sh
lib=src/std/io.blade
test=test/blade/std_io.blade
fd=src/std/fd_io.blade
example=examples/fizzbuzz.blade
./check.sh --built "$bin" "$lib" "$fd" "$test" >/dev/null
./check.sh --built "$bin" "$example" "$lib" src/std/host.blade src/std/entry/stream.blade src/std/entry/host_linux.blade >/dev/null

printf '%s\n' '42:' '18446744073709551615 -9223372036854775808 deadbeef' >"$d/numbers"
n=1
while [ "$n" -le 100 ]; do
    case $((n % 15)) in
        0) echo FizzBuzz ;;
        3|6|9|12) echo Fizz ;;
        5|10) echo Buzz ;;
        *) echo "$n" ;;
    esac
    n=$((n+1))
done >"$d/fizzbuzz"

outputs=0 controls=0
# Unsupported exits must lose evidence both locally and at direct callers.
# Unrelated behavioral clauses remain opaque even in the valid program.
proved='  ensures [proved] (<= result (len out))'
unproved='  ensures [unproved] (<= result (len out))'
"$blade" audit --status "$lib" >"$d/status"
expect_output 4 grep -Fxc "$proved" "$d/status"
expect_output 3 grep -Fxc '  ensures [unproved] (preserved-suffix (old out) out result)' "$d/status"
mutate() {
    hits=0
    while IFS= read -r line; do
        case $line in
            *"$1"*) line=${line%%"$1"*}$2${line#*"$1"}; hits=$((hits+1)) ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/change.blade"
    [ "$hits" -eq 1 ] || fail "expected one occurrence of $1"
    "$blade" audit --status "$d/change.blade" >"$d/status"
    expect_output "$3" grep -Fxc "$unproved" "$d/status"
    controls=$((controls+1))
}
guard='(when (> size (len out)) (body (return 0)))'
for replacement in '(when (> size (len out)) (body (return 1)))' \
    '(when (< size (len out)) (body (return 0)))' '(when (> size (len out)) (body))' \
    "(when negative (body $guard))" "$guard (let size (+ size 1))" \
    "$guard (let p (ref size))"; do
    mutate "$guard" "$replacement" 4
done
mutate '(when (== value 0) (body (return size)))' '(when (== value 0) (body (return (+ size 1))))' 4
mutate '      (return size)))' '      (return (+ size 1))))' 4
for args in 'n 10 false' 'magnitude 10 negative' 'n 16 false'; do
    call="(format-number out $args)"
    mutate "$call" "(+ $call 1)" 1
    expect_output 3 grep -Fxc "$proved" "$d/status"
done

# A narrower operand must compile normally but stay unproved. Changing
# only the helper's body may reuse a cached caller, never its audit evidence.
clip() {
    cat >"$d/clip.blade" <<END
(module Clip (export clipped) (import)
  (fn clipped (params (out (mut-slice u8)) (size $1)) u64
    (uses (write out)) (bounds (stack 512) (steps 1024))
    (spec (ensures (<= result (len out))))
    (body
      (when ($2 size (len out)) (body (return 0)))
      $extra
      (for i 0 2 (body (when (== i 1) (body (return size)))))
      (return size))))
END
    cat >"$d/caller.blade" <<END
(module ClipCall (export forwarded main) (import Clip)
  (fn forwarded (params (dst (mut-slice u8)) (count $1)) u64
    (uses (write dst)) (bounds (stack 1024) (steps 2048))
    (spec (ensures (<= result (len dst)) (published dst result)))
    (body (return (clipped dst count))))
  (fn main (params) u64
    (bounds (stack 2048) (steps 4096)) (spec (ensures (checked result)))
    (body (var a (array u8 3)) (return (forwarded a 2)))))
END
    "$blade" build --cache="$d" "$d/caller.blade" "$d/clip.blade" -o "$d/probe" 2>"$d/log"
    status "$3" "$d/probe"
    status "$4" "$blade" audit --strict "$d/clip.blade" >"$d/status"
    "$blade" audit --status "$d/caller.blade" "$d/clip.blade" >"$d/status"
    grep -Fxq "  ensures [$5] (<= result (len dst))" "$d/status"
    grep -Fxq "  ensures [$5] (<= result (len out))" "$d/status"
    controls=$((controls+1))
}
extra=
clip u32 '>' 2 6 unproved
clip u64 '>=' 2 0 proved
extra='(set! size (+ size 2))'
clip u64 '>' 4 6 unproved
extra=
clip u64 '>' 2 0 proved
clip u64 '<' 0 6 unproved
grep -Fxq "cache hit: $d/caller.blade" "$d/log"
grep -Fxq "cache miss: $d/clip.blade" "$d/log"

for mode in --mode=dev build --mode=trace --mode=release; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    for source in "$test" "$example"; do
        if [ "$source" = "$test" ]; then
            set -- "$lib" "$fd" "$source"
        else
            set -- "$source" "$lib" src/std/host.blade src/std/entry/stream.blade src/std/entry/host_linux.blade
        fi
        rm -f "$d/program"
        "$cc" "$mode" --nonfunc "$@" -o "$d/program"
        # Both fixed points check Dev, audited Release and Trace. Raw Release
        # also runs the canary and round-trip tests for execution parity.
        if [ "$mode" != --mode=release ]; then
            verify_both 0 "$d/program"
        fi
        "$d/program" >"$d/actual"
        if [ "$source" = "$test" ]; then
            cmp "$d/numbers" "$d/actual"
        else
            cmp "$d/fizzbuzz" "$d/actual"
            status 1 "$d/program" >&-
            controls=$((controls+1))
        fi
        outputs=$((outputs+1))
    done
done
printf 'io_outputs=%d io_controls=%d\n' "$outputs" "$controls"
