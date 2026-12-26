#!/bin/sh
export CDPATH=
. "${0%/*}/unit_common.sh"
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
for mode in --mode=dev build --mode=trace --mode=release; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    for source in "$test" "$example"; do
        if [ "$source" = "$test" ]; then
            set -- "$lib" "$fd" "$source"
        else
            set -- "$source" "$lib" src/std/host.blade src/std/entry/stream.blade src/std/entry/host_linux.blade
        fi
        "$cc" "$mode" --nonfunc "$@" -o "$d/program"
        # Both fixed points check Dev, audited Release and Trace. Raw Release
        # also runs the canary and round-trip tests for execution parity.
        if [ "$mode" != --mode=release ]; then
            "$bin/blade1" verify "$d/program"
            "$bin/blade_rel" verify "$d/program"
        fi
        "$d/program" >"$d/actual"
        if [ "$source" = "$test" ]; then
            cmp "$d/numbers" "$d/actual"
        else
            cmp "$d/fizzbuzz" "$d/actual"
            status=0
            "$d/program" >&- || status=$?
            [ "$status" -eq 1 ] || { echo "closed stdout: expected 1, got $status" >&2; exit 1; }
            controls=$((controls+1))
        fi
        outputs=$((outputs+1))
    done
done
printf 'io_outputs=%d io_controls=%d\n' "$outputs" "$controls"
