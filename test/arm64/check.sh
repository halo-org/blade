#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; *) cd ../.. ;; esac
bin=${1:-build}
umask 077
# Defer interruption until the temporary directory has an exit trap.
interrupted=0
trap 'interrupted=1' HUP INT TERM
d=$(trap '' HUP INT TERM; mktemp -d "$bin/arm64.XXXXXXXX") || exit $?
trap 'trap "" HUP INT TERM; rm -rf "$d" || exit 1' 0
trap 'exit 1' HUP INT TERM
[ "$interrupted" -eq 0 ] || exit 1

same_bytes() { cmp "$1" "$2" || exit $?; }
positive() {
    case $1 in ''|0*|*[!0-9]*) printf 'invalid count: %s\n' "$1" >&2; exit 1 ;; esac
}
compile() {
    name=$1 src=${2:-test/arm64/$1.blade}
    "$bin/blade0" build --target=arm64 "$src" -o "$d/$name.stage0"
    "$bin/blade_rel" build --target=arm64 "$src" -o "$d/$name"
    "$bin/blade1" build --target=arm64 "$src" -o "$d/$name.dev"
    same_bytes "$d/$name" "$d/$name.dev"
    same_bytes "$d/$name" "$d/$name.stage0"
    test -x "$d/$name"
}
for name in hello fib sum forms; do compile "$name"; done
"$bin/blade_rel" --mode=release test/arm64/check.blade -o "$d/check"
"$d/check" "$d/hello" "$d/fib" "$d/sum" "$d/forms"

rejections=0
reject_compile() {
    src=$1 want=$2; shift 2
    for cc do
        status=0
        "$bin/$cc" build --target=arm64 "$src" -o "$d/rejected" || status=$?
        if [ "$status" -ne "$want" ] || [ -e "$d/rejected" ]; then
            echo "$cc: expected exit $want and no image for $src, got $status" >&2
            exit 1
        fi
    done
    rejections=$((rejections + 1))
}
reject() { reject_compile "$1" 7 blade_rel; }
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

translate() {
    guest=$1; shift
    "$d/sim" "$d/$guest" "$d/$guest.host" "$@" >/dev/null
}

# Callable records: address, count, output address, input size, result
# address and result size, then (only with --slices) output element count.
# Keep binary data, including zeros, out of shell variables.
transport() {
    octets=$(for v do
        printf '\\0%03o' "$((v & 255))" "$(((v >> 8) & 255))" \
            "$(((v >> 16) & 255))" "$(((v >> 24) & 255))" || exit $?
    done) || exit $?
    printf '%b' "$octets" || exit $?
}
transport 0 0 0 0 0 0 >"$d/empty"

# Exercise the callable ABI, including overlapping copies, independently of
# the large workloads.
for image in probe table; do
    compile "$image"
    translate "$image"
    answer=$("$d/$image.host" <"$d/empty")
    test "$answer" = 'OK!'
done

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

# Replace one instruction in a fresh copy of the guest image.
patch_word() {
    printf '%b' "$3" >"$d/patch" || exit $?
    cp "$d/$1" "$d/invalid" || exit $?
    dd if="$d/patch" of="$d/invalid" bs=1 seek="$2" conv=notrunc 2>/dev/null || exit $?
}

# The last four words form a Q literal. A misplaced reference
# or a branch to that pool must not be translated as guest code.
patch_word table 124 '\0040\0000\0000\0234'
reject_image "$d/invalid"
wc -c <"$d/table" >"$d/size" || exit $?
read -r size extra <"$d/size" || exit 1
positive "$size"
[ -z "$extra" ] && [ "$size" -ge 20 ] || exit 1
last=$((size - 20))
patch_word table "$last" '\0001\0000\0000\0024'
reject_image "$d/invalid"
for params in '' '(x u32)' '(x u32) (y u32) (z u32) (extra u32)'; do
    printf '(module Invalid (export run) (import) (meta linear-memory true) (fn run (params %s) u32 (uses) (bounds (stack 64) (heap 0) (steps 16)) (body (return 0))))\n' "$params" > "$d/invalid.blade"
    reject "$d/invalid.blade"
done

# The taken branch skips one word. Counting must not clobber CMP flags.
printf '%s\n' '(module Count (export) (import) (meta arm64 (cmp 0 1) (bcond 0 3) (b 3) (ret 30)))' >"$d/count.blade"
compile count "$d/count.blade"
translate count --count
"$d/count.host" <"$d/empty" >/dev/null 2>"$d/count.txt"
count=$(cat "$d/count.txt") || exit $?
test "$count" = 3

# Clobbering a saved register or executing integer division by zero
# must fail in the translated image, not produce a plausible result.
trap_guest() {
    compile invalid "$d/invalid.blade"
    translate invalid
    status=0
    "$d/invalid.host" <"$d/empty" >/dev/null || status=$?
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
compile filter
reject_image "$d/filter"
translate filter --linux
printf 'Blade:\nHELLO, WORLD!\n' >"$d/expected"
printf 'Hello, World!\n' >"$d/input"
"$d/filter.host" <"$d/input" >"$d/actual"
same_bytes "$d/expected" "$d/actual"
"$d/filter.host" </dev/null >"$d/actual"
test ! -s "$d/actual"
dd if=/dev/zero of="$d/chunk" bs=32768 count=1 2>/dev/null
cat "$d/chunk" "$d/chunk" >"$d/input"
for i in 1 2; do printf 'Blade:\n'; cat "$d/chunk"; done >"$d/expected"
"$d/filter.host" <"$d/input" >"$d/actual"
same_bytes "$d/expected" "$d/actual"

# The guest cannot select a different syscall or request a different mapping.
patch_word filter 144 '\0250\0033\0200\0122'
reject_image "$d/invalid" --linux
patch_word filter 132 '\0003\0000\0200\0122'
reject_run() {
    translate "$1" --linux
    status=0
    printf x >"$d/input"
    "$d/$1.host" <"$d/input" >"$d/actual" || status=$?
    test "$status" -eq "$2" && test ! -s "$d/actual" || exit 1
    rejections=$((rejections+1))
}
reject_run invalid 66

# A count beyond the 64 KiB output area must fail before writing any bytes.
filter_source() {
    printf '(module Size (export run) (import) (meta linear-memory true) %s (fn run (params (p u32) (n u32) (q u32)) u32 (uses) (bounds (stack 64) (heap 0) (steps 16)) (body (return 65537))))\n' "$1" >"$d/invalid.blade"
}
filter_source '(meta arm64-linux true)'
compile oversized "$d/invalid.blade"
reject_run oversized 65

# Independently exercise the simulator range check: read at the end of RAM.
patch_word oversized 184 '\0341\0201\0100\0221'
reject_run invalid 66
for spec in '(meta arm64-linux)' '(meta arm64-linux false)' '(meta arm64-linux true 0)' \
            '(meta arm64-linux true) (meta arm64-linux true)'; do
    filter_source "$spec"
    reject "$d/invalid.blade"
done
padding=$(printf '%016381d' 0) || exit $?
filter_source "(meta arm64-linux true \"$padding\")"
reject "$d/invalid.blade"
echo 'arm64: Linux filter, EOF, repeated reads, short writes, syscall and output bounds'

# Require a guest BRK #1, not a transport error or a simulator memory fault.
bounds_trap() {
    image=$1; shift
    status=0
    transport "$@" >"$d/input"
    "$d/$image.host" <"$d/input" >"$d/actual" || status=$?
    test "$status" -eq 67 && test ! -s "$d/actual" || exit 1
    rejections=$((rejections+1))
}
compile slices; translate slices --slices
compile records; translate records
compile words; translate words --slices
{ transport 131069 3 256 3 256 15 15; printf ABC; } >"$d/input"
"$d/slices.host" <"$d/input" >"$d/actual"
printf 'Header: ABC\n"\\!' >"$d/text"
{ transport 15; cat "$d/text"; } >"$d/expected"
same_bytes "$d/expected" "$d/actual"
transport 131072 0 256 0 256 12 12 >"$d/input"
"$d/slices.host" <"$d/input" >"$d/actual"
{ transport 12; printf 'Header: \n"\\!'; } >"$d/expected"
same_bytes "$d/expected" "$d/actual"
bounds_trap slices 128 3 256 0 256 0 14
bounds_trap slices 131073 0 256 0 256 0 12
bounds_trap slices 131071 2 256 0 256 0 14
bounds_trap slices 128 1 131060 0 0 0 13
{ transport 32 3 131060 3 131060 12; printf ABC; } >"$d/input"
"$d/records.host" <"$d/input" >"$d/actual"
transport 65 3 208 >"$d/header"
{ transport 12; cat "$d/header"; } >"$d/expected"
same_bytes "$d/expected" "$d/actual"
bounds_trap records 32 3 131064 0 0 0
bounds_trap records 32 3 65 0 0 0
bounds_trap records 32 0 64 0 0 0
{ transport 131064 2 1024 8 1024 4 1; transport 99 258; } >"$d/input"
"$d/words.host" <"$d/input" >"$d/actual"
transport 259 259 >"$d/expected"
same_bytes "$d/expected" "$d/actual"
bounds_trap words 128 0 256 0 0 0 1
bounds_trap words 128 1 256 0 0 0 0
bounds_trap words 128 4294967295 256 0 0 0 1
bounds_trap words 131069 1 256 0 0 0 1
bounds_trap words 128 1 256 0 0 0 1073741825

# A record with alignment one can start on an odd byte.
cat >"$d/byte.blade" <<'BYTE'
(module Byte (export run) (import) (meta checked-slices true)
 (struct Tag (layout 1 0x0000000001) (n u8 0))
 (fn run (params (a (slice u8)) (b (ref Tag))) u32 (uses (read a) (write b))
  (bounds (stack 128) (steps 2048)) (body (set! b.n (u8 (len a))) (return 1))))
BYTE
compile byte "$d/byte.blade"
translate byte
transport 128 65 131071 0 131071 1 >"$d/input"
"$d/byte.host" <"$d/input" >"$d/actual"
{ transport 1; printf A; } >"$d/expected"
same_bytes "$d/expected" "$d/actual"

# Compile the same bodies as standalone filters. The read count and
# output capacity describe bytes, so a pair of word slices is invalid.
for image in slices records words; do
    while IFS= read -r line; do
        printf '%s\n' "$line"
        case $line in *'(meta checked-slices true)'*) echo '  (meta arm64-linux true)' ;; esac
    done <"test/arm64/$image.blade" >"$d/standalone.blade"
    if [ "$image" = words ]; then reject "$d/standalone.blade"; continue; fi
    compile standalone "$d/standalone.blade"
    translate standalone --linux
    printf ABC >"$d/input"
    "$d/standalone.host" <"$d/input" >"$d/actual"
    case $image in slices) same_bytes "$d/text" "$d/actual" ;; records) same_bytes "$d/header" "$d/actual" ;; esac
done
checked_source() {
    printf '(module Bounds (export run) (import) (meta checked-slices true) %s\n' "$1"
    printf '(fn run (params (a (slice u8)) (b (mut-slice u8))) u32 (uses (read a) (write b)) (bounds (stack 256) (steps 2048)) (body %s)))\n' "$2"
}
checked_source '(meta arm64-linux true)' '(put b (len b) 0) (return 1)' >"$d/invalid.blade"
compile bound "$d/invalid.blade"
reject_run bound 67

# A scalar tail beyond the first 16 KiB follows the full Q literals.
large_string() {
    padding=$(printf '%065520d' 0) || exit $?
    checked_source "$1" "(return (at \"$padding!\" 65520))"
}
large_string '' >"$d/large.blade"
compile large "$d/large.blade"
translate large --slices
transport 65536 0 65536 0 0 0 0 >"$d/input"
"$d/large.host" <"$d/input" >"$d/actual"
transport 33 >"$d/expected"
same_bytes "$d/expected" "$d/actual"
large_string '(meta arm64-linux true)' >"$d/large.blade"
reject "$d/large.blade"

# Type and layout failures come from the shared Wasm32 frontend (4),
# before any target can publish an executable.
reject_type() { reject_compile "$d/invalid.blade" 4 blade0 blade1 blade_rel 2>/dev/null; }
for body in '(put a 0 1) (return 0)' '(put "abc" 0 1) (return 0)' '(return (run a a))' '(return (run a))'; do
    checked_source '' "$body" >"$d/invalid.blade"
    reject_type
done
checked_source '(struct Bad (layout 8 4) (n u32 2))' '(return 1)' >"$d/invalid.blade"
reject_type
cat >"$d/invalid.blade" <<'BAD'
(module Nominal (export run) (import) (meta checked-slices true)
 (struct A (layout 4 4) (x u32 0)) (struct B (layout 4 4) (x u32 0))
 (fn run (params (a (slice u8)) (b (ref B))) u32 (bounds (stack 128) (steps 128)) (body (return (read-a b))))
 (fn read-a (params (x (ref A))) u32 (bounds (stack 64) (steps 32)) (body (return x.x))))
BAD
reject_type
echo 'arm64: checked byte/word slices, strings, nominal records, nested calls and bounds traps'

# POSIX reports only the final pipeline status. Send one byte per success
# down a separate pipe; cat waits for all three writers, even on shells
# that wait only for the last stage. Keep the large corpus streaming.
stage() {
    "$@" || exit $?
    printf . >&3
}
passed=0
while read -r name expected; do
    # ELF bytes and dynamic instructions must not exceed the canonical budgets.
    case $name in
        quicksort) id=1; max_elf=436; max_steps=253125826 ;;
        sha256) id=2; max_elf=1544; max_steps=4275049249 ;;
        byte_scan) id=3; max_elf=300; max_steps=2550136841 ;;
        sexpr_parse) id=4; max_elf=608; max_steps=226811651 ;;
        btree_ops) id=5; max_elf=1928; max_steps=977358850 ;;
        simd_dot) id=6; max_elf=288; max_steps=375000279 ;;
        sat_tiny) id=7; max_elf=1248; max_steps=376217890 ;;
        mini_compile) id=8; max_elf=660; max_steps=4529624 ;;
        *) exit 1 ;;
    esac
    compile "$name" "test/wasm32_native/canonical/$name.blade"
    sizes=$("$d/sim" "$d/$name" "$d/$name.host" --count)
    completed=$(
        {
            stage "$d/corpus" "$id" input |
                stage "$d/$name.host" 2>"$d/$name.count" |
                stage "$d/corpus" "$id" check >"$d/checksum"
        } 3>&1 | cat
    ) || exit $?
    [ "$completed" = ... ] || { echo "$name: corpus pipeline failed" >&2; exit 1; }
    actual=$(cat "$d/checksum") || exit $?
    if [ "$actual" != "$expected" ]; then
        printf '%s: expected %s but got %s\n' "$name" "$expected" "$actual" >&2
        exit 1
    fi
    instructions=$(cat "$d/$name.count") || exit $?
    case $sizes in *' '*) elf=${sizes% *} code=${sizes#* } ;; *) exit 1 ;; esac
    positive "$instructions"
    positive "$elf"
    positive "$code"
    [ "$code" -le "$elf" ] || exit 1
    [ "$elf" -le "$max_elf" ] && [ "$instructions" -le "$max_steps" ] || {
        echo "$name: exceeds $max_elf ELF bytes or $max_steps guest instructions" >&2
        exit 1
    }
    printf '%s code_bytes=%s elf_bytes=%s instructions=%s checksum=%s\n' "$name" "$code" "$elf" "$instructions" "$actual"
    passed=$((passed+1))
done <bench/blade/checksums.txt
test "$passed" -eq 8
echo "arm64_checksums=$passed arm64_rejections=$rejections"
