#!/bin/sh
set -eu
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
d=$bin/arm64
mkdir -p "$d"
compile() {
    name=$1 src=$2
    "$bin/blade0" build --target=arm64 "$src" -o "$d/$name.stage0"
    "$bin/blade_rel" build --target=arm64 "$src" -o "$d/$name"
    "$bin/blade1" build --target=arm64 "$src" -o "$d/$name.dev"
    cmp "$d/$name" "$d/$name.dev"
    cmp "$d/$name" "$d/$name.stage0"
    test -x "$d/$name"
}
for name in hello fib sum forms; do
    compile "$name" "test/arm64/$name.blade"
done
"$bin/blade_rel" --mode=release test/arm64/check.blade -o "$d/check"
"$d/check" "$d/hello" "$d/fib" "$d/sum" "$d/forms"

rejections=0
reject() {
    status=0
    "$bin/blade_rel" build --target=arm64 "$1" -o "$d/rejected" || status=$?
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

# The simulator consumes only the ELF. It translates the decoded instructions
# to x86-64 register-file operations so the full inputs can run on every host.
"$bin/blade_rel" --mode=dev test/arm64/sim.blade -o "$d/sim"
"$bin/blade_rel" --mode=release test/arm64/corpus.blade test/arm64/*-input.blade \
    bench/blade/byte_scan.blade bench/blade/sexpr_parse.blade bench/blade/btree_ops.blade \
    bench/blade/sat_tiny.blade bench/blade/simd_dot.blade bench/blade/mini_compile.blade \
    bench/blade/lib/*.blade -o "$d/corpus"

# Exercise the callable ABI, including overlapping copies, independently of
# the large workloads. The six fields of the transport record are all zero.
empty_record() {
    printf '\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000'
}
compile probe test/arm64/probe.blade
"$d/sim" "$d/probe" "$d/probe.host" >/dev/null
answer=$(empty_record | "$d/probe.host")
test "$answer" = 'OK!'

# Reject calls to the supervisor and do not allow branch targets in literal data.
reject_image() {
    status=0
    guest=$1
    shift
    "$d/sim" "$guest" "$d/rejected" "$@" 2>/dev/null || status=$?
    test "$status" -eq 5 && test ! -e "$d/rejected" || exit 1
    rejections=$((rejections+1))
}
reject_image "$d/forms"
compile table test/arm64/table.blade
"$d/sim" "$d/table" "$d/table.host" >/dev/null
answer=$(empty_record | "$d/table.host")
test "$answer" = 'OK!'

# The last four words form a Q literal. A misplaced reference
# or a branch to that pool must not be translated as guest code.
cp "$d/table" "$d/invalid"
printf '\040\000\000\234' | dd of="$d/invalid" bs=1 seek=124 conv=notrunc 2>/dev/null
reject_image "$d/invalid"
cp "$d/table" "$d/invalid"
last=$(($(wc -c <"$d/invalid") - 20))
printf '\001\000\000\024' | dd of="$d/invalid" bs=1 seek="$last" conv=notrunc 2>/dev/null
reject_image "$d/invalid"
for params in '' '(x u32)' '(x u32) (y u32) (z u32) (extra u32)'; do
    printf '(module Invalid (export run) (import) (meta linear-memory true) (fn run (params %s) u32 (uses) (bounds (stack 64) (heap 0) (steps 16)) (body (return 0))))\n' "$params" > "$d/invalid.blade"
    reject "$d/invalid.blade"
done

# The taken branch skips one word. Counting must not clobber CMP flags.
printf '%s\n' '(module Count (export) (import) (meta arm64 (cmp 0 1) (bcond 0 3) (b 3) (ret 30)))' >"$d/count.blade"
compile count "$d/count.blade"
"$d/sim" "$d/count" "$d/count.host" --count >/dev/null
empty_record | "$d/count.host" >/dev/null 2>"$d/count.txt"
test "$(cat "$d/count.txt")" = 3

# Clobbering a saved register or executing integer division by zero
# must fail in the translated image, not produce a plausible result.
trap_guest() {
    compile invalid "$d/invalid.blade"
    "$d/sim" "$d/invalid" "$d/invalid.host" >/dev/null
    status=0
    empty_record | "$d/invalid.host" >/dev/null || status=$?
    test "$status" -eq 65
    rejections=$((rejections+1))
}
printf '%s\n' '(module Clobber (export) (import) (meta arm64 (add 19 0 0) (ret 30)))' >"$d/invalid.blade"
trap_guest
for op in / %; do
    printf '(module Divide (export run) (import) (meta linear-memory true) (fn run (params (p u32) (n u32) (out u32)) u32 (uses) (bounds (stack 64) (heap 0) (steps 16)) (body (return (%s 7 n)))))\n' "$op" >"$d/invalid.blade"
    trap_guest
done

# Only the explicit Linux mode accepts the filter syscall subset.
compile filter test/arm64/filter.blade
reject_image "$d/filter"
"$d/sim" "$d/filter" "$d/filter.host" --linux >/dev/null
printf 'Blade:\nHELLO, WORLD!\n' >"$d/expected"
printf 'Hello, World!\n' | "$d/filter.host" >"$d/actual"
cmp "$d/expected" "$d/actual"
"$d/filter.host" </dev/null >"$d/actual"
test ! -s "$d/actual"
dd if=/dev/zero of="$d/chunk" bs=32768 count=1 2>/dev/null
cat "$d/chunk" "$d/chunk" >"$d/input"
for i in 1 2; do printf 'Blade:\n'; cat "$d/chunk"; done >"$d/expected"
"$d/filter.host" <"$d/input" >"$d/actual"
cmp "$d/expected" "$d/actual"

# The guest cannot select a different syscall or request a different mapping.
cp "$d/filter" "$d/invalid"
printf '\250\033\200\122' | dd of="$d/invalid" bs=1 seek=144 conv=notrunc 2>/dev/null
reject_image "$d/invalid" --linux
cp "$d/filter" "$d/invalid"
printf '\003\000\200\122' | dd of="$d/invalid" bs=1 seek=132 conv=notrunc 2>/dev/null
reject_run() {
    "$d/sim" "$1" "$d/invalid.host" --linux >/dev/null
    status=0
    printf x | "$d/invalid.host" >"$d/actual" || status=$?
    test "$status" -eq "$2" && test ! -s "$d/actual" || exit 1
    rejections=$((rejections+1))
}
reject_run "$d/invalid" 66

# A count beyond the 64 KiB output area must fail before writing any bytes.
filter_source() {
    printf '(module Size (export run) (import) (meta linear-memory true) %s (fn run (params (p u32) (n u32) (q u32)) u32 (uses) (bounds (stack 64) (heap 0) (steps 16)) (body (return 65537))))\n' "$1" >"$d/invalid.blade"
}
filter_source '(meta arm64-linux true)'
compile oversized "$d/invalid.blade"
reject_run "$d/oversized" 65

# Independently exercise the simulator range check: read at the end of RAM.
cp "$d/oversized" "$d/invalid"
printf '\341\201\100\221' | dd of="$d/invalid" bs=1 seek=184 conv=notrunc 2>/dev/null
reject_run "$d/invalid" 66
for spec in '(meta arm64-linux)' '(meta arm64-linux false)' '(meta arm64-linux true 0)' \
            '(meta arm64-linux true) (meta arm64-linux true)'; do
    filter_source "$spec"
    reject "$d/invalid.blade"
done
filter_source "(meta arm64-linux true \"$(printf '%016381d' 0)\")"
reject "$d/invalid.blade"
echo 'arm64: Linux filter, EOF, repeated reads, short writes, syscall and output bounds'

passed=0
while read -r name expected; do
    case $name in
        quicksort) id=1 ;; sha256) id=2 ;; byte_scan) id=3 ;; sexpr_parse) id=4 ;;
        btree_ops) id=5 ;; simd_dot) id=6 ;; sat_tiny) id=7 ;; mini_compile) id=8 ;;
        *) exit 1 ;;
    esac
    compile "$name" "test/wasm32_native/canonical/$name.blade"
    sizes=$("$d/sim" "$d/$name" "$d/$name.host" --count)
    actual=$("$d/corpus" "$id" input | "$d/$name.host" 2>"$d/$name.count" | "$d/corpus" "$id" check)
    if [ "$actual" != "$expected" ]; then
        printf '%s: expected %s but got %s\n' "$name" "$expected" "$actual" >&2
        exit 1
    fi
    instructions=$(cat "$d/$name.count")
    case $instructions in ''|*[!0-9]*|0) exit 1 ;; esac
    printf '%s code_bytes=%d elf_bytes=%d instructions=%s checksum=%s\n' "$name" "${sizes#* }" "${sizes% *}" "$instructions" "$actual"
    passed=$((passed+1))
done <bench/blade/checksums.txt
test "$passed" -eq 8
echo "arm64_checksums=$passed arm64_rejections=$rejections"
