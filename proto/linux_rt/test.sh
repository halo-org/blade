#!/bin/sh
set -eu
umask 077
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
passed=$(timeout 5 env -i BLADE=test ./tests.bin probe "$d/io")
echo "native_checks=$passed"

check() {
    "$@" || { echo "failed: $*" >&2; exit 1; }
    passed=$((passed + 1))
}
check test "$(wc -c < hist.bin)" -lt 8000
readelf -lW hist.bin > "$d/elf"
readelf -dW hist.bin >> "$d/elf"
check test "$(grep -Ec 'INTERP|NEEDED|RWE' "$d/elf" || :)" -eq 0
check grep -q 'GNU_STACK .* RW ' "$d/elf"

# Exercise a partial tail, high bytes, NUL, two full reads and empty stdin.
expected() {
    i=0
    while [ "$i" -lt 256 ]; do
        n=0
        case $i in
            0) n=$1 ;;
            1|65|128|255) n=$2 ;;
        esac
        printf '%02x %d\n' "$i" "$n"
        i=$((i + 1))
    done
}
printf '\000\000\001A\200\377' > "$d/bytes"
expected 2 1 > "$d/want"
./hist.bin "$d/bytes" > "$d/out"
check cmp "$d/want" "$d/out"
./hist.bin < "$d/bytes" > "$d/out"
check cmp "$d/want" "$d/out"
dd if=/dev/zero bs=65536 count=2 2>/dev/null > "$d/large"
cat "$d/bytes" >> "$d/large"
expected 131074 1 > "$d/want"
./hist.bin "$d/large" > "$d/out"
check cmp "$d/want" "$d/out"
expected 0 0 > "$d/want"
./hist.bin < /dev/null > "$d/out"
check cmp "$d/want" "$d/out"

status=0; ./hist.bin "$d/missing" 2> "$d/err" > "$d/out" || status=$?
check test "$status" -eq 1
check test ! -s "$d/out"
printf 'openat: errno=2\n' > "$d/want"
check cmp "$d/want" "$d/err"
status=0; ./hist.bin <&- 2> "$d/err" || status=$?
check test "$status" -eq 1
printf 'read: errno=9\n' > "$d/want"
check cmp "$d/want" "$d/err"
status=0; ./hist.bin "$d/bytes" >&- 2> "$d/err" || status=$?
check test "$status" -eq 1
printf 'write: errno=9\n' > "$d/want"
check cmp "$d/want" "$d/err"
status=0; ./hist.bin a b 2> "$d/err" || status=$?
check test "$status" -eq 2
printf 'usage: hist [FILE]\n' > "$d/want"
check cmp "$d/want" "$d/err"
echo "tests_passed=$passed"
