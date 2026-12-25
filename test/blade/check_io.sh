#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/io.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/io.blade
test=test/blade/std_io.blade
example=examples/fizzbuzz.blade
./check.sh --built "$bin" "$lib" "$test" "$example" >/dev/null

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
        "$cc" "$mode" --nonfunc "$lib" "$source" -o "$d/program"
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
