#!/bin/sh
# Use a supplied bootstrap directory or build fresh, never a stale compiler.
# Run after ./bootstrap.sh. Mutations target Core PC 198 and the audit trailer.
set -eu
case $0 in */*) cd "${0%/*}/.." ;; esac
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM
d=${1:-$tmp/build}
if [ "$#" -eq 0 ]; then ./bootstrap.sh "$d"; fi
compiler=$d/blade_rel
checks=0
expect() {
    wanted=$1; shift
    status=0
    "$@" || status=$?
    if [ "$status" -ne "$wanted" ]; then
        echo "expected $wanted, got $status: $*" >&2
        exit 1
    fi
    checks=$((checks+1))
}
patch() {
    printf '%b' "$2" | dd of="$tmp/image" bs=1 seek="$1" conv=notrunc 2>/dev/null
    expect 8 "$compiler" verify "$tmp/image"
}
for host in "$d/blade1" "$compiler"; do
    for f in blade1 blade2 blade_rel blade_rel2; do
        expect 0 "$host" verify "$d/$f"
    done
done
expect 0 "$compiler" build src/*.blade -o "$tmp/image"
cmp "$compiler" "$tmp/image"
cat >"$tmp/input" <<'BLADE'
(module Probe (export main) (import)
  (fn main (params) u64 (uses)
    (bounds (stack 16) (heap 0) (steps 4)) (body (return 42))))
BLADE
expect 0 "$compiler" build "$tmp/input" -o "$tmp/positive"
expect 42 "$tmp/positive"
cp "$tmp/positive" "$tmp/image"
patch "$(( $(wc -c < "$tmp/image") - 24 ))" '\001'
cp "$tmp/positive" "$tmp/image"
patch 206 '\110\211\304\120' # mov rsp,rax; push rax
cp "$tmp/positive" "$tmp/image"
patch 206 '\120\110\211\300' # unmatched push before leave
cp "$tmp/positive" "$tmp/image"
patch 64 '\002' # not PT_LOAD
cp "$tmp/positive" "$tmp/image"
patch 205 '\200' # sub rsp,imm8 sign-extends a negative frame
for pc in 153 157 166 173 175 181 185 197; do
    cp "$tmp/positive" "$tmp/image"
    patch "$pc" '\220' # corrupt a pop, compare or return in the index guard
done

# Never execute patched images or compile-only syscall probes.
verify_both() {
    expect "$1" "$d/blade1" verify "$2"
    expect "$1" "$compiler" verify "$2"
}
mutate() {
    cp "$tmp/good" "$tmp/image"
    patch "$1" "$2"
    expect 8 "$d/blade1" verify "$tmp/image"
}
bytes_at() {
    printf '%b' "$3" >"$tmp/expected"
    dd if="$tmp/good" bs=1 skip="$1" count="$2" 2>/dev/null | cmp - "$tmp/expected"
}

# Force the exact maximum stack depth. The entry frame starts at 16
# bytes and every zero argument is xor eax,eax followed by push rax.
for n in 4 5 6; do
    case $n in
        4) call=epoll_wait; nr=232; args='fd events count timeout'; zero='0 0 0 0'
           pop='\101\132' ;;
        5) call=ppoll; nr=271; args='fds count timeout mask size'; zero='0 0 0 0 0'
           pop='\101\130' ;;
        6) call=io_uring_enter; nr=426; args='fd submit complete flags sig size'; zero='0 0 0 0 0 0'
           pop='\101\131' ;;
    esac
    peak=$((16+8*n))
    cat >"$tmp/input" <<BLADE
(module Probe (export main) (import)
  (axiom $call (nr $nr) (args $args))
  (fn main (params) u64 (uses (syscall $call))
    (bounds (stack $peak) (steps 64))
    (body (call syscall$n $nr $zero) (return 0))))
BLADE
    expect 0 "$compiler" build "$tmp/input" -o "$tmp/good"
    verify_both 0 "$tmp/good"
    pc=$((206+3*n))
    bytes_at "$pc" 2 "$pop"
    mutate "$pc" '\101\133' # unlisted REX.B pop r11
    mutate "$pc" '\101\134' # pop r12 would clobber stack fuel
    mutate "$pc" '\061\300' # no pop, live word at leave
    mutate 206 "$pop"       # pop before the first push
    mutate 205 '\010'       # larger local frame exceeds the peak
    mutate "$(( $(wc -c < "$tmp/good") - 24 ))" "$(printf '\\%03o' "$((peak-1))")"
done

# A real be32 check needs both SUB RDX,imm8 and BSWAP EAX. Changing
# the destination to RSP or extending the register set is not allowed.
cat >"$tmp/input" <<'BLADE'
(module Network (export main) (import)
  (fn main (params) u64 (bounds (stack 128) (steps 256))
    (body (var octets (array u8 8)) (return (be32 octets 0)))))
BLADE
expect 0 "$compiler" build "$tmp/input" -o "$tmp/good"
verify_both 0 "$tmp/good"
bytes_at 226 4 '\110\203\352\003'
bytes_at 251 2 '\017\310'
mutate 228 '\354'
mutate 252 '\311'
# Model the sentinel's single-byte clear at the frame address in RAX.
# Keep the following instruction boundaries intact. This is decode only.
bytes_at 210 7 '\110\211\307\061\300\110\253'
printf '\306\000\000\061\300\061\300' | dd of="$tmp/good" bs=1 seek=210 conv=notrunc 2>/dev/null
verify_both 0 "$tmp/good"
mutate 211 '\001'
mutate 212 '\001'

# Only the exact raw exit_group sequence can include UD2. The ordinary
# epilogue is still checked even though the syscall does not return.
cat >"$tmp/input" <<'BLADE'
(module Quit (export main) (import) (axiom leave (nr 231) (args status))
  (fn quit (params) never (uses (syscall leave)) (bounds (stack 24) (steps 8))
    (body (return (syscall1 231 0))))
  (fn main (params) u64 (bounds (stack 24) (steps 8)) (body (return 0))))
BLADE
expect 0 "$compiler" build "$tmp/input" -o "$tmp/good"
verify_both 0 "$tmp/good"
bytes_at 210 9 '\270\347\000\000\000\017\005\017\013'
mutate 211 '\346'
mutate 218 '\014'
mutate 219 '\120'

# Exercise unmodified callers, including syscall4 and syscall6 in Linux
# and the full HMAC vectors. Raw tuned Release has a different ABI.
for tier in --mode=dev build; do
    expect 0 "$compiler" "$tier" --nonfunc test/blade/nonfunc_syscalls.blade -o "$tmp/async"
    verify_both 0 "$tmp/async"
    expect 0 "$compiler" "$tier" src/std/linux.blade src/std/ct.blade src/std/sha256.blade \
        src/std/slab.blade src/std/ring.blade src/std/sort.blade test/blade/std_test.blade -o "$tmp/lib"
    verify_both 0 "$tmp/lib"
    expect 0 "$compiler" "$tier" --nonfunc src/std/ct.blade src/std/sha256.blade \
        src/std/hmac.blade test/blade/std_hmac.blade -o "$tmp/hmac"
    verify_both 0 "$tmp/hmac"
    expect 0 "$tmp/hmac"
done

probe() {
    cat >"$tmp/input" <<BLADE
(module Probe (export main) (import)
  (fn mix (params (s u64)) u64 $1 (uses)
    (bounds (stack 1024) (heap 0) (steps 256)) (body $2))
  (fn main (params) u64 (uses)
    (bounds (stack $3) (heap 0) (steps 512)) (body (return (mix 37)))))
BLADE
}
reject_build() {
    expect 0 "$compiler" "$mode" "$tmp/input" -o "$tmp/candidate"
    expect 8 "$compiler" verify "$tmp/candidate"
    expect 8 "$compiler" build "$tmp/input" -o "$tmp/bad"
    test ! -e "$tmp/bad"
}
for mode in --mode=dev --mode=release; do
    probe '(meta ct true)' '(return (^ s 7))' 2048
    expect 0 "$compiler" "$mode" "$tmp/input" -o "$tmp/image"
    expect 0 "$compiler" verify "$tmp/image"
    expect 34 "$tmp/image"
    cp "$tmp/image" "$tmp/good"
    patch "$(( $(wc -c < "$tmp/image") - 42 ))" '\020' # mismatched cleanup
    cp "$tmp/good" "$tmp/image"
    patch "$(( $(wc -c < "$tmp/image") - 26 ))" '\010' # entry cannot drop arguments
    cp "$tmp/good" "$tmp/image"
    # Load secret stack argument, then dereference it, without a branch.
    patch 206 '\110\213\105\020\110\213\000\311\302\010\000'
    for body in '(when (< s 3) (body (return 2))) (return 1)' '(return (/ 100 s))'; do
        probe '(meta ct false)' "$body" 2048
        expect 0 "$compiler" "$mode" "$tmp/input" -o "$tmp/image"
        expect 0 "$compiler" verify "$tmp/image"
        patch "$(( $(wc -c < "$tmp/image") - 44 ))" '\010'
        probe '(meta ct true)' "$body" 2048
        reject_build
    done
    # The first instruction after the 11-byte prologue compares a qword
    # argument with imm8. Force disp32 and both immediate widths for
    # dword locals. A different group-1 operation or base is not a CMP
    # on the frame, even if its encoded length happens to match.
    probe '' '(when (!= s 37) (body (return 0)))
      (var pad (array u8 128)) (let u (u32 0xffffffff)) (let x (i32 u))
      (assert (> u 0x7fffffff)) (assert (< x 128))
      (assert (< x 127)) (assert (> u 127))
      (var byte u8 u) (var neg i8 u)
      (assert (== byte 255)) (assert (< byte 256))
      (assert (< neg 0)) (assert (< neg 128))
      (assert (< s 0x7fffffff)) (return 42)' 2048
    expect 0 "$compiler" "$mode" "$tmp/input" -o "$tmp/good"
    expect 0 "$compiler" verify "$tmp/good"
    expect 42 "$tmp/good"
    for modrm in '\165' '\170'; do
        cp "$tmp/good" "$tmp/image"
        patch 211 "$modrm"
    done
    probe '' '(return s)' 32
    reject_build
    probe '' '(return (mix s))' 2048
    reject_build
    probe '(meta stack-fuel 2)' '(return (mix s))' 2048
    expect 0 "$compiler" "$mode" "$tmp/input" -o "$tmp/image"
    expect 255 "$tmp/image"
    test ! -e "$tmp/bad"
done
# Lookup must recover the outer dotted local after the inner binding dies.
# The two long names also collide in the base-33 hash.
cat >"$tmp/input" <<'BLADE'
(module Shadow (export main) (import)
  (struct S (layout 8 8) (x u64 0))
  (fn main (params) u64 (bounds (stack 512) (steps 512))
    (body (var r S) (set! r.x 5) (let r.x 7)
      (when true (body (let r.x 99) (assert (== r.x 99))))
      (let originalAx 11) (let originalBW 19)
      (return (+ (+ (field r x) r.x) (+ originalAx originalBW))))))
BLADE
for mode in --mode=dev --mode=release; do
    expect 0 "$compiler" "$mode" "$tmp/input" -o "$tmp/image"
    expect 0 "$compiler" verify "$tmp/image"
    expect 42 "$tmp/image"
done

# A direct aggregate result has a private slot. Copies from locals or
# conditional results still need distinct storage, whichever arm runs.
cat >"$tmp/input" <<'BLADE'
(module Aggregate (export main) (import)
  (struct Pair (layout 16 8) (a u64 0) (b u64 8))
  (struct Record (layout 152 8) (x Pair 0) (y Pair 136))
  (fn edit (params (p (ref Pair))) unit (uses (write p))
    (bounds (stack 128) (steps 128))
    (body (set! p.b (+ p.a 5)) (return unit)))
  (fn make (params (n u64)) Pair (bounds (stack 128) (steps 128))
    (body (return (Pair n (+ n 1)))))
  (fn main (params) u64 (bounds (stack 512) (steps 1024))
    (body (var p Pair (make 19)) (let q p)
      (let a (select true p (make 25))) (let b (select false (make 25) p))
      (var r Record)
      (set! r.x.a 4) (set! (field (field r y) a) 18)
      (call edit (ref (field r y)))
      (assert (== (field (field r x) a) 4))
      (assert (== r.y.b 23))
      (var pairs (array Pair 2))
      (put pairs 0 (make 38)) (put pairs 1 (Pair 13 17))
      (assert (== (field (at pairs 0) b) 39))
      (assert (== (field (at pairs 1) a) 13))
      (set! p.a 0) (set! p.b 0) (set! a.a 2) (set! b.b 1)
      (return (+ (+ q.a q.b) (+ a.a b.b))))))
BLADE
for mode in --mode=dev --mode=release; do
    expect 0 "$compiler" "$mode" "$tmp/input" -o "$tmp/image"
    expect 0 "$compiler" verify "$tmp/image"
    expect 42 "$tmp/image"
done

# Decimal and hexadecimal digits share an overflow check. Leading hex
# zeros do not consume significant digits.
for n in 18446744073709551615 0x000fFffFfffFfffFfff 18446744073709551616 18446744073709551620 0x10000000000000000; do
    cat >"$tmp/input" <<BLADE
(module Number (export main) (import)
  (fn main (params) u64 (bounds (stack 64) (steps 32))
    (body (return $n))))
BLADE
    case $n in
        18446744073709551615|0x000fFffFfffFfffFfff)
            expect 0 "$compiler" build "$tmp/input" -o "$tmp/image"
            expect 255 "$tmp/image" ;;
        *) expect 14 "$compiler" build "$tmp/input" -o "$tmp/overflow" 2>"$tmp/log" ;;
    esac
done

# Cross-target builds still use their own writers, not the x86 audit.
expect 0 "$compiler" build --target=arm64 test/arm64/hello.blade -o "$tmp/arm"
expect 0 "$compiler" build --target=wasm32 test/wasm32_native/fib.blade -o "$tmp/wasm"
expect 8 "$compiler" verify "$tmp/arm"
expect 8 "$compiler" verify "$tmp/wasm"
expect 1 "$compiler" build --target=unknown "$tmp/input" -o "$tmp/bad"

# Trace is raw, but cache hits must not bypass the build gate.
probe '(meta ct true)' '(return (^ s 7))' 2048
expect 0 "$compiler" --mode=trace "$tmp/input" -o "$tmp/traced"
expect 34 "$tmp/traced" 2>"$tmp/log"
test -s "$tmp/log"
expect 0 "$compiler" build --cache "$tmp/input" -o "$tmp/plain" 2>"$tmp/log"
expect 0 "$compiler" verify "$tmp/plain"
expect 34 "$tmp/plain" 2>"$tmp/log"
test ! -s "$tmp/log"
probe '(meta ct true)' '(return (/ 100 s))' 2048
expect 0 "$compiler" --mode=release --cache "$tmp/input" -o "$tmp/raw" 2>"$tmp/log"
expect 8 "$compiler" build --cache "$tmp/input" -o "$tmp/plain" 2>"$tmp/log"
expect 34 "$tmp/plain"
printf 'native_audit_checks=%s\n' "$checks"
