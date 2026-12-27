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
# Count both the size helpers and the public returns. A bad size must
# fail even when the corresponding output buffer has plenty of space.
"$blade" audit --status "$lib" >"$d/status"
expect_output 3 grep -Fxc '  ensures [proved] (<= result 20)' "$d/status"
expect_output 2 grep -Fxc '  ensures [proved] (<= result 16)' "$d/status"
grep -Fxq '  requires [proved] (< n 1000000)' "$d/status"
reject_width() {
    change "$1" "$2" <"$lib" >"$d/bad.blade"
    for cc in "$bin/blade1" "$blade"; do
        status 6 "$cc" audit --status "$d/bad.blade" >"$d/status" 2>"$d/err"
        grep -Fq "Unproved VC: $3:" "$d/err"
        controls=$((controls+1))
    done
}
reject_width '(when (< n 1000000)' '(when (< n 1000001)' 'requires decimal-width'
reject_width '(+ 5 (u64' '(+ 6 (u64' 'ensures leading-width'
reject_width '(+ sign 19)' '(+ sign 20)' 'ensures decimal-width'
reject_width '(+ skip-two 1)' '(+ skip-two 2)' 'ensures hex-width'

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
