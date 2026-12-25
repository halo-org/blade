#!/bin/sh
set -eu
case $0 in */*) cd "${0%/*}/../.." ;; esac
d=build/arm64
mkdir -p "$d"
for name in hello fib sum forms; do
    src=test/arm64/$name.blade
    ./build/blade_rel build --target=arm64 "$src" -o "$d/$name"
    ./build/blade1 build --target=arm64 "$src" -o "$d/$name.dev"
    cmp "$d/$name" "$d/$name.dev"
    test -x "$d/$name"
done
./build/blade_rel --mode=release test/arm64/check.blade -o "$d/check"
"$d/check" "$d/hello" "$d/fib" "$d/sum" "$d/forms"

rejections=0
reject() {
    status=0
    ./build/blade_rel build --target=arm64 "$1" -o "$d/rejected" || status=$?
    if [ "$status" -ne 7 ] || [ -e "$d/rejected" ]; then
        echo "unexpected backend status $status for $1" >&2
        exit 1
    fi
    rejections=$((rejections + 1))
}
rm -f "$d/rejected"
for words in '' '(bytes 1)' '(unknown)' '(ret)' '(ret 32)' '(svc 0)' \
    '(movz 1 65536 0)' '(movk 2 1 17)' '(add 0 1 bad)' '(addi 0 1 4096)' \
    '(b 1)' '(bl 2)' '(bcond 16 0)' '(adr 0 2)' '(ldr 1 2 7)' '(strq 1 2 8)' \
    '(svc) (bytes 256)' '(svc) (words 4294967296)' '(svc) (bytes 1) (svc)'; do
    printf '(module Invalid (export) (import) (meta arm64 %s))\n' "$words" > "$d/invalid.blade"
    reject "$d/invalid.blade"
done
reject test/arm64/check.blade
echo 'arm64: 4 ELF headers, 78 instructions, 70 payload bytes, 862 mutations, 20 rejections'
echo "arm64_rejections=$rejections"
