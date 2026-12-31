#!/bin/sh
# Build and verify exprc before executing its output on x86-64 Linux.
set -efu
case $0 in */*) base=${0%/*} ;; *) base=. ;; esac
. "$base/../../test/blade/check_common.sh"
check_root
[ "$#" -le 1 ] || { echo "usage: $0 [BUILD]" >&2; exit 1; }
bin=${1:-build}
case $bin in -*) bin=./$bin ;; esac
[ -d build ] || mkdir -p build
check_workspace build/exprc.XXXXXXXX
umask 077
src=examples/exprc
set -- "$src/expr.blade" "$src/emit.blade" "$src/main.blade"
"$bin/blade" test --nonfunc "$@"
"$bin/blade" build --nonfunc "$@" -o "$d/exprc"
"$bin/blade" verify "$d/exprc"

cases=0
check() {
    cases=$((cases + 1))
    file=$d/program-$cases
    printf '%s\n' "$2" >"$d/expected"
    "$d/exprc" --interpret "$1" >"$d/reference"
    cmp "$d/expected" "$d/reference" || { echo "wrong interpreter result: $1" >&2; exit 1; }
    "$d/exprc" -o "$file" "$1"
    "$file" >"$d/native" || { echo "native program failed: $1" >&2; exit 1; }
    cmp "$d/reference" "$d/native" || { echo "wrong native result: $1" >&2; exit 1; }
}

reject() {
    status=0
    "$d/exprc" -o "$d/invalid" "$1" 2>"$d/log" || status=$?
    [ "$status" -eq 2 ] && [ ! -e "$d/invalid" ] || {
        echo "expected rejection: $1" >&2; exit 1;
    }
}

check 0 0
check -0 0
check -1 -1
check 9223372036854775807 9223372036854775807
check -9223372036854775808 -9223372036854775808
check '9223372036854775807 1 +' -9223372036854775808
check '-9223372036854775808 1 -' 9223372036854775807
check '-9223372036854775808 neg' -9223372036854775808
check '-9223372036854775808 -1 *' -9223372036854775808
check '9223372036854775807 2 *' -2
check '4294967296 4294967296 *' 0
check '4294967297 4294967297 *' 8589934593
check '-9223372036854775808 ~' 9223372036854775807
check '0 ~' -1
check '-1 9223372036854775807 ^' -9223372036854775808
check '1 2 3 4 5 - - - -' 3
check '9 3 * neg 7 | ~' 24
check '  4  3
  +  ' 7

i=1
while [ "$i" -le 16 ]; do
    a=$((i * 89 - 741))
    b=$((i * i + 47))
    c=$((3 - i))
    check "$a $b + $c -" "$((a + b - c))"
    check "$a $b $c - -" "$((a - (b - c)))"
    check "$a $b * $c neg *" "$((a * b * -c))"
    check "$a $b & $c |" "$(((a & b) | c))"
    check "$a $b ^ $c & ~" "$((~((a ^ b) & c)))"
    check "$a $b + $c $a - *" "$(((a + b) * (c - a)))"
    check "$a $b * neg $c ^" "$((-(a * b) ^ c))"
    check "$a $b ~ | $c $a * $b + -" "$(((a | ~b) - (c * a + b)))"
    i=$((i + 1))
done

# Check node count, tree height, peak operand count and source size separately.
balanced=1
i=0
while [ "$i" -lt 7 ]; do
    balanced="$balanced $balanced +"
    i=$((i + 1))
done
check "$balanced" 128
reject "$balanced neg"
deep=1
right=1
i=1
while [ "$i" -lt 64 ]; do
    deep="$deep neg"
    right="1 $right +"
    i=$((i + 1))
done
check "$deep" -1
reject "$deep neg"
check "$right" 64
reject "1 $right +"
source=1
padding=' '
i=1
while [ "$i" -lt 8192 ]; do
    source="$source$padding"
    padding="$padding$padding"
    i=$((i * 2))
done
check "$source" 1
reject "$source "
for invalid in '' '  ' '1 -' 'neg' '2 3' '1 2 ++' '1.0' '1 2 /' \
    '9223372036854775808' '-9223372036854775809'; do
    reject "$invalid"
done

# The compiler must not overwrite an existing file.
printf '%s\n' unchanged >"$d/keep"
status=0
"$d/exprc" -o "$d/keep" 42 2>"$d/log" || status=$?
[ "$status" -eq 3 ]
printf '%s\n' unchanged >"$d/expected"
cmp "$d/expected" "$d/keep"
printf 'PASS exprc: %d native programs matched the interpreter and expected output\n' "$cases"
