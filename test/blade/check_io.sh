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
# A constant overrun, a reversed guard and either changed exit must all
# fail preflight. Opaque clauses stay opaque even in the valid program.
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
}
reject() {
    mutate "$1" "$2"
    status 6 "$blade" audit --status "$d/change.blade" >"$d/status" 2>"$d/error"
    grep -Fq 'Unproved VC: ensures format-number:' "$d/error"
    status 6 "$blade" build "$d/change.blade" "$fd" "$test" -o "$d/bad" 2>"$d/error"
    grep -Fq 'Unproved VC: ensures format-number:' "$d/error"
    [ ! -e "$d/bad" ] || fail 'published an unchecked formatting program'
    controls=$((controls+1))
}
guard='(when (> size (len out)) (body (return 0)))'
reject "$guard" '(when (> size (len out)) (body (return 1)))'
reject "$guard" '(when (< size (len out)) (body (return 0)))'
reject '(when (== value 0) (body (return size)))' '(when (== value 0) (body (return (+ size 1))))'
reject '      (return size)))' '      (return (+ size 1))))'

# A guard on just one path or on a shadowed name proves nothing. Wrappers
# lose their proof as well. A modified wrapper cannot inherit a bound.
for replacement in "(when negative (body $guard))" "$guard (let size (+ size 1))" \
    '(when (> size (len out)) (body))' "$guard (let p (ref size))"; do
    mutate "$guard" "$replacement"
    "$blade" audit --status "$d/change.blade" >"$d/status"
    expect_output 4 grep -Fxc "$unproved" "$d/status"
    controls=$((controls+1))
done
for args in 'n 10 false' 'magnitude 10 negative' 'n 16 false'; do
    call="(format-number out $args)"
    mutate "$call" "(+ $call 1)"
    "$blade" audit --status "$d/change.blade" >"$d/status"
    expect_output 1 grep -Fxc "$unproved" "$d/status"
    expect_output 3 grep -Fxc "$proved" "$d/status"
    controls=$((controls+1))
done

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
