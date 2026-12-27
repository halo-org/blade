#!/bin/sh
# Use a supplied bootstrap directory or build fresh, never a stale compiler.
# Run after ./bootstrap.sh. Mutations target Core PC 198 and the audit trailer.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/.." ;; *) cd .. ;; esac
. ./test/blade/check_common.sh
check_workspace
tmp=$d
bin=${1:-$tmp/build}
if [ "$#" -eq 0 ]; then ./bootstrap.sh "$bin"; fi
compiler=$bin/blade_rel
checks=0
expect() { expect_status "$@"; checks=$((checks+1)); }
patch() {
    cp "$tmp/good" "$tmp/image"
    patch_bytes "$tmp/image" "$1" "$2"
    expect 8 "$compiler" verify "$tmp/image"
}
audit_pair() {
    verify_both "$@"
    checks=$((checks+2))
}
for f in blade1 blade2 blade_rel blade_rel2; do audit_pair 0 "$bin/$f"; done
compile() { dest=$1; shift; expect 0 fresh_build "$dest" "$compiler" "$@"; }
compile "$tmp/image" build src/*.blade
cmp "$compiler" "$tmp/image"
cat >"$tmp/input" <<'BLADE'
(module Probe (export main) (import)
  (fn main (params) u64 (uses)
    (bounds (stack 16) (heap 0) (steps 4)) (body (return 42))))
BLADE
compile "$tmp/good" build "$tmp/input"
expect 42 "$tmp/good"
size=$(wc -c <"$tmp/good")
patch "$((size - 24))" '\001'
patch 206 '\110\211\304\120' # mov rsp,rax; push rax
patch 206 '\120\110\211\300' # unmatched push before leave
patch 64 '\002' # not PT_LOAD
patch 205 '\200' # sub rsp,imm8 sign-extends a negative frame
for pc in 153 157 166 173 175 181 185 197; do
    patch "$pc" '\220' # corrupt a pop, compare or return in the index guard
done

# Never execute patched images or compile-only syscall probes.
mutate() {
    patch "$1" "$2"
    expect 8 "$bin/blade1" verify "$tmp/image"
}
bytes_at() {
    printf '%b' "$3" >"$tmp/expected"
    dd if="$tmp/good" bs=1 skip="$1" count="$2" 2>/dev/null >"$tmp/actual"
    cmp "$tmp/actual" "$tmp/expected"
}

# Tuned Release has caller cleanup and a compact guard. sum saves RBX
# and R12..R15, then calls add with two stack arguments. Its exact peak
# is 16 + 8 locals + 40 saves + 16 arguments + 16 in add = 96.
cat >"$tmp/input" <<'BLADE'
(module Tuned (export main) (import)
  (fn add (params (x u64) (y u64)) u64
    (bounds (stack 16) (steps 128)) (body (return (+ x y))))
  (fn sum (params (data (slice u32)) (x u64) (y u64)) u64
    (uses (read data)) (bounds (stack 96) (steps 4096))
    (body
      (var acc u64 0)
      (for i 0 (len data) (body
        (let value (at data i))
        (when (== value x) (body (return acc)))
        (set! acc (add acc (+ y value)))))
      (return acc)))
  (fn main (params) u64
    (bounds (stack 176) (steps 8192))
    (body (var data (array u32 4)) (put data 1 7) (put data 3 9)
      (return (sum data 9 10)))))
BLADE
compile "$tmp/good" --mode=release "$tmp/input"
audit_pair 0 "$tmp/good"
expect 37 "$tmp/good"
size=$(wc -c <"$tmp/good")
bytes_at 183 3 '\111\211\300'
bytes_at 212 9 '\123\101\124\101\125\101\126\101\127'
bytes_at 248 4 '\110\213\100\010'
bytes_at 260 6 '\017\203\121\000\000\000'
bytes_at 288 3 '\213\004\210'
bytes_at 309 11 '\101\137\101\136\101\135\101\134\133\311\303'
bytes_at 342 5 '\111\377\306\353\245'
bytes_at 350 11 '\101\137\101\136\101\135\101\134\133\311\303'
mutate 183 '\110\211\304' # MOV RSP,RAX
mutate 183 '\110\211\305' # MOV RBP,RAX
mutate 185 '\304'     # R12 without saving it
mutate 214 '\125'     # R13 in R12's slot
mutate 288 '\213\044\210' # load into ESP
mutate 290 '\204'     # RSP as SIB base
mutate 309 '\101\136'   # restore R14 before R15
mutate 350 '\311\303'   # exit without restoring any saved register
mutate 342 '\111\377\326' # indirect CALL instead of INC
mutate 342 '\101\377\346' # indirect JMP
mutate 346 '\306'     # back edge into the indexed load
mutate 262 '\055'     # branch into a partial restore
mutate 262 '\313\377\377\377' # branch back into the prologue
mutate 248 '\110\203\304\010' # ADD RSP,8 spends a saved word
mutate "$((size - 40))" '\137' # sum: 95 instead of 96
mutate "$((size - 24))" '\257' # main: 175 instead of 176
for policy in '\001' '\002' '\003' '\004'; do
    mutate "$((size - 44))" "$policy" 2>"$tmp/log"
    grep -Fq 'invalid PC range, policy, or cleanup' "$tmp/log"
done

# A volatile R11 spill must consume exactly one word above the saved
# registers. Keep the original instruction boundaries on either side.
patch_bytes "$tmp/good" 248 '\101\123\101\133'
audit_pair 0 "$tmp/good"
mutate 248 '\101\133' # no spill to pop
mutate 250 '\061\300' # outstanding word at the return or back edge
mutate 250 '\101\134' # a spill cannot restore R12

# The compact frame needs 96 bytes. At 80 only the wide ABI fits, and
# at 79 neither candidate may replace the last verified executable.
change '(stack 96)' '(stack 80)' <"$tmp/input" >"$tmp/tight"
compile "$tmp/raw" --mode=release "$tmp/tight"
audit_pair 8 "$tmp/raw"
compile "$tmp/good" build "$tmp/tight"
bytes_at 197 3 '\303\125\110'
audit_pair 0 "$tmp/good"
expect 37 "$tmp/good"
compile "$tmp/wide" build --cache "$tmp/tight" 2>"$tmp/log"
cmp "$tmp/good" "$tmp/wide"
change '(stack 96)' '(stack 79)' <"$tmp/input" >"$tmp/tight"
expect 8 "$compiler" build --cache "$tmp/tight" -o "$tmp/wide" 2>"$tmp/log"
grep -Fq 'native CFG peak requires 80 bytes' "$tmp/log"
cmp "$tmp/good" "$tmp/wide"

# Cached proofs of an unchanged module are independent of whether the
# other module forces a second emission. Check transitions in both directions.
cat >"$tmp/side" <<'BLADE'
(module Side (export f) (import)
  (fn f (params) u64 (bounds (stack 16) (steps 128)) (body (return 1))))
BLADE
change '(stack 96)' '(stack 80)' <"$tmp/input" >"$tmp/tight"
compile "$tmp/wide" build --cache "$tmp/tight" "$tmp/side" 2>"$tmp/log"
compile "$tmp/good" build --cache "$tmp/input" "$tmp/side" 2>"$tmp/log"
grep -Fxq "cache hit: $tmp/side" "$tmp/log"
audit_pair 0 "$tmp/good"
expect 37 "$tmp/good"
compile "$tmp/good" build --cache "$tmp/tight" "$tmp/side" 2>"$tmp/log"
grep -Fxq "cache hit: $tmp/side" "$tmp/log"
cmp "$tmp/good" "$tmp/wide"
audit_pair 0 "$tmp/good"
expect 37 "$tmp/good"

# A stateless handler without an escape lowers to ordinary direct calls.
cat >"$tmp/input" <<'BLADE'
(module Counter (export main) (import)
  (effect Step (op advance (params (x u64)) u64))
  (fn run (params) u64 (uses Step) (bounds (stack 128) (steps 1024))
    (body (var n u64 5)
      (for i 0 3 (body (set! n (Step.advance n))))
      (return n)))
  (fn main (params) u64 (bounds (stack 256) (steps 2048))
    (body (return (handle (run) (with Step
      (op advance (params (x u64)) u64 (body (return (+ x 2))))))))))
BLADE
compile "$tmp/raw" --mode=release "$tmp/input"
compile "$tmp/good" build --nonfunc "$tmp/input"
cmp "$tmp/raw" "$tmp/good"
bytes_at 166 3 '\127\303\125'
audit_pair 0 "$tmp/good"
expect 11 "$tmp/good"

# Every benchmark must select compact code, not a wide fallback. Verify
# both published images and pin the end of the short guard before edits.
tuned() {
    set -- "bench/blade/$1.blade" "bench/blade/native/$1.blade" bench/blade/lib/*.blade
    compile "$tmp/raw" --mode=release "$@"
    compile "$tmp/good" build "$@"
    cmp "$tmp/raw" "$tmp/good"
    bytes_at 166 3 '\127\303\125'
    audit_pair 0 "$tmp/raw"
    audit_pair 0 "$tmp/good"
    size=$(wc -c <"$tmp/good")
}
tuned mini_compile
tuned sexpr_parse
tuned sha256
short_stack() {
    bytes_at "$((size - $1))" 2 "$2"
    mutate "$((size - $1))" "$3" 2>"$tmp/log"
    grep -Fq 'declared stack bound exceeded' "$tmp/log"
}
tuned sat_tiny
short_stack 344 '\300\112' '\277' # search: 19135 instead of 19136
short_stack 328 '\020\113' '\017' # solve: 19215 instead of 19216
short_stack 296 '\140\113' '\137' # benchmark: 19295 instead of 19296

tuned btree_ops
short_stack 440 '\170\000' '\167' # permute: 119 instead of 120
bytes_at $((0x2f6)) 4 '\146\017\156\301'
mutate $((0x2f6)) '\362' # malformed SSE2 prefix
bytes_at $((0x30d)) 5 '\363\017\157\126\004'
mutate $((0x310)) '\125' # RBP in place of RSI
mutate $((0x311)) '\204' # negative vector offset
bytes_at $((0x355)) 5 '\363\017\157\126\060'
mutate $((0x359)) '\064' # partial last group must overlap its predecessor
bytes_at $((0x369)) 3 '\301\342\013'
mutate $((0x36b)) '\014' # shifted past the stop bit
bytes_at $((0x37b)) 6 '\017\207\014\375\377\377'
mutate $((0x37d)) '\015' # not the trap stub

# Entry feature discovery must save RBX, check OS support before XGETBV,
# and retain R14 as a feature mask on the way to the partition fast path.
tuned quicksort
bytes_at $((0x8c7)) 8 '\123\105\061\366\061\300\017\242'
mutate $((0x8c7)) '\120' # push RAX
mutate $((0x8ce)) '\005' # SYSCALL instead of CPUID
bytes_at $((0x8d2)) 6 '\017\202\144\000\000\000'
mutate $((0x8d4)) '\145' # skip the POP
bytes_at $((0x918)) 6 '\017\205\036\000\000\000'
mutate $((0x919)) '\204' # inverted OSXSAVE check
bytes_at $((0x920)) 3 '\017\001\320'
mutate $((0x922)) '\321' # XSETBV
bytes_at $((0x93c)) 2 '\133\123'
mutate $((0x93c)) '\134' # POP RSP
bytes_at $((0xb3)) 9 '\101\367\306\000\000\001\000\017\204'
mutate $((0xb8)) '\000' # remove the AVX-512F bit
mutate $((0xbc)) '\111' # bypass the fallback's first save
bytes_at $((0xce)) 6 '\017\207\271\377\377\377'
mutate $((0xcf)) '\206' # inverted end bound
bytes_at $((0xec)) 7 '\142\362\375\110\131\105\002'
mutate $((0xee)) '\371' # EVEX reserved bit
bytes_at $((0x14c)) 6 '\142\362\375\111\213\037'
mutate $((0x14f)) '\110' # unmasked store
mutate $((0x151)) '\034' # unlisted SIB
bytes_at $((0x161)) 5 '\351\242\377\377\377'
mutate $((0x162)) '\243' # branch inside the first loop instruction
bytes_at $((0x203)) 5 '\305\370\167\311\303'
mutate $((0x204)) '\374' # VZEROALL
mutate $((0x206)) '\133' # POP RBX without a save on this path
bytes_at $((0x217)) 3 '\111\211\305'
mutate $((0x219)) '\306' # overwrite R14

# Stop immediately after the feature probe. Its temporary RBX save
# raises the 16 + 120 byte frame to exactly 144 even with no callee saves.
bytes_at $((0x93d)) 2 '\123\101'
bytes_at "$((size - 280))" 2 '\000\100'
patch_bytes "$tmp/good" $((0x93d)) '\311\303'
patch_bytes "$tmp/good" "$((size - 280))" '\220\000'
audit_pair 0 "$tmp/good"
short_stack 280 '\220\000' '\217'

# An AVX2 region is atomic to the surrounding CFG. The lookup bytes may
# spell arbitrary data, but even an otherwise valid jump there must fail.
tuned byte_scan
bytes_at $((0x58d)) 6 '\123\061\300\017\242\133'
mutate $((0x592)) '\135' # POP RBP
bytes_at $((0x5b9)) 3 '\017\001\320'
mutate $((0x5bb)) '\321'
bytes_at $((0x5d4)) 6 '\017\204\033\001\000\000'
mutate $((0x5d6)) '\034' # fallback not at slow-path entry
bytes_at $((0x620)) 5 '\351\120\000\000\000'
mutate $((0x621)) '\117' # jump lands within the table
bytes_at $((0x675)) 9 '\304\342\175\132\005\247\377\377\377'
mutate $((0x676)) '\341' # unlisted VEX map
mutate $((0x67a)) '\246' # RIP-relative read before the table
bytes_at $((0x6d9)) 5 '\305\376\177\074\017'
mutate $((0x6dd)) '\014' # RSP as SIB base
bytes_at $((0x6e7)) 6 '\017\202\267\377\377\377'
mutate $((0x6e9)) '\270' # skip VEX prefix on second iteration
bytes_at $((0x635)) 2 '\000\000'
patch_bytes "$tmp/good" $((0x635)) '\353\376'
audit_pair 0 "$tmp/good"
bytes_at $((0x701)) 6 '\017\203\104\000\000\000'
mutate $((0x703)) '\056\377\377\377' # branch back to 0x635

# Return through the four callee restores at both exits to isolate the
# additional probe word. 16 frame + 32 saves + 8 transient = 56.
bytes_at $((0x6f5)) 2 '\061\300'
bytes_at $((0x74b)) 2 '\061\300'
bytes_at "$((size - 296))" 2 '\300\000'
for pc in $((0x6f5)) $((0x74b)); do
    patch_bytes "$tmp/good" "$pc" '\101\136\101\135\101\134\133\311\303'
done
patch_bytes "$tmp/good" "$((size - 296))" '\070'
audit_pair 0 "$tmp/good"
short_stack 296 '\070\000' '\067'

tuned simd_dot
bytes_at $((0x377)) 4 '\110\215\105\200'
mutate $((0x37a)) '\370' # 32-byte accumulator crosses the saved RBP
bytes_at $((0x38b)) 5 '\305\170\020\106\000'
mutate $((0x38c)) '\174' # wider load than the group stride
bytes_at $((0x3b3)) 5 '\305\070\131\107\000'
mutate $((0x3b7)) '\200' # negative displacement
bytes_at $((0x3e3)) 5 '\304\301\170\130\300'
mutate $((0x3e5)) '\171' # unlisted VEX prefix
bytes_at $((0x414)) 3 '\114\211\310'
mutate $((0x416)) '\320' # store through a different accumulator
bytes_at $((0x440)) 5 '\305\370\021\170\020'
mutate $((0x444)) '\030' # past the end of the accumulator
bytes_at $((0x448)) 5 '\351\035\003\000\000'
mutate $((0x449)) '\035\005\000\000' # join after this procedure

# One or two groups use 256-bit operations. Three or four groups split
# into pairs of 128-bit operations. Test the smaller shapes separately.
for lanes in 1 2 3; do
    second= third=
    if [ "$lanes" -gt 1 ]; then second='(set! b (+ b (* (load8 x (+ i 8)) (load8 y (+ i 8)))))'; fi
    if [ "$lanes" -gt 2 ]; then third='(set! c (+ c (* (load8 x (+ i 16)) (load8 y (+ i 16)))))'; fi
    cat >"$tmp/input" <<BLADE
(module Group (export main dot) (import load8 splat8)
  (fn dot (params (x (slice f32)) (y (slice f32))) u64
    (uses (read x y)) (bounds (stack 2048) (steps 1000000000))
    (body
      (var a (vec f32 8) (splat8 (f32 0)))
      (var b (vec f32 8) (splat8 (f32 0)))
      (var c (vec f32 8) (splat8 (f32 0)))
      (for batch 0 1024
        (body
          (let i (* batch $((lanes*8))))
          (set! a (+ a (* (load8 x i) (load8 y i))))
          $second $third))
      (return 0)))
  (fn main (params) u64 (bounds (stack 32) (steps 16)) (body (return 0))))
BLADE
    compile "$tmp/good" --mode=release "$tmp/input" bench/blade/lib/load8.blade bench/blade/lib/splat8.blade
    audit_pair 0 "$tmp/good"
    case $lanes in
        1) bytes_at $((0x1c8)) 5 '\305\334\131\147\000'
           mutate $((0x1c9)) '\330' ;; # narrow multiply
        2) bytes_at $((0x1e0)) 5 '\305\324\131\157\040'
           mutate $((0x1e4)) '\100' ;; # out of group
        3) bytes_at $((0x24b)) 5 '\304\301\120\130\355'
           mutate $((0x24f)) '\354' ;; # wrong accumulator
    esac
done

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
    compile "$tmp/good" build "$tmp/input"
    audit_pair 0 "$tmp/good"
    pc=$((206+3*n))
    bytes_at "$pc" 2 "$pop"
    mutate "$pc" '\101\133' # unlisted REX.B pop r11
    mutate "$pc" '\101\134' # pop r12 would clobber stack fuel
    mutate "$pc" '\061\300' # no pop, live word at leave
    mutate 206 "$pop"       # pop before the first push
    mutate 205 '\010'       # larger local frame exceeds the peak
    size=$(wc -c <"$tmp/good")
    byte=$(printf '\\%03o' "$((peak-1))")
    mutate "$((size - 24))" "$byte"
done

# A real be32 check needs both SUB RDX,imm8 and BSWAP EAX. Changing
# the destination to RSP or extending the register set is not allowed.
cat >"$tmp/input" <<'BLADE'
(module Network (export main) (import)
  (fn main (params) u64 (bounds (stack 128) (steps 256))
    (body (var octets (array u8 8)) (return (be32 octets 0)))))
BLADE
compile "$tmp/good" build "$tmp/input"
audit_pair 0 "$tmp/good"
bytes_at 226 4 '\110\203\352\003'
bytes_at 251 2 '\017\310'
mutate 228 '\354'
mutate 252 '\311'
# Model the sentinel's single-byte clear at the frame address in RAX.
# Keep the following instruction boundaries intact. This is decode only.
bytes_at 210 7 '\110\211\307\061\300\110\253'
patch_bytes "$tmp/good" 210 '\306\000\000\061\300\061\300'
audit_pair 0 "$tmp/good"
mutate 211 '\001'
mutate 212 '\001'

# The first product rounds to 1 before adding -1. Check every lane against
# scalar operations, including cancellation and distinct NaN payloads.
# The second fold reuses a destination, so its updates cannot be split.
cat >"$tmp/input" <<'BLADE'
(module Lanes (export main) (import load8 bits32 splat8)
  (fn run (params (x (slice f32)) (y (slice f32))) u64
    (uses (read x y)) (bounds (stack 2048) (steps 65536))
    (body
      (let minus (f32 (i32 0xffffffff)))
      (var a (vec f32 8) (splat8 minus)) (var b (vec f32 8) (splat8 minus))
      (var c (vec f32 8) (splat8 minus)) (var d (vec f32 8) (splat8 minus))
      (for k 0 2 (body
        (let i (* k 32))
        (set! a (+ a (* (load8 x i) (load8 y i))))
        (set! b (+ b (* (load8 x (+ i 8)) (load8 y (+ i 8)))))
        (set! c (+ c (* (load8 x (+ i 16)) (load8 y (+ i 16)))))
        (set! d (+ d (* (load8 x (+ i 24)) (load8 y (+ i 24)))))))
      (for j 0 32 (body
        (let lane (& j 7))
        (let v (select (< j 8) a (select (< j 16) b (select (< j 24) c d))))
        (let first (+ minus (* (at x j) (at y j))))
        (let e (+ first (* (at x (+ j 32)) (at y (+ j 32)))))
        (when (!= (bits32 (at v lane)) (bits32 e)) (body (return 7)))))
      (var total (vec f32 8) (splat8 minus))
      (for batch 0 4 (body
        (let base (* batch 16))
        (set! total (+ total (* (load8 x base) (load8 y base))))
        (set! total (+ total (* (load8 x (+ base 8)) (load8 y (+ base 8)))))))
      (for lane 0 8 (body
        (var sum f32 minus)
        (for block 0 8 (body
          (let pos (+ (* block 8) lane))
          (set! sum (+ sum (* (at x pos) (at y pos))))))
        (assert (== (bits32 (at total lane)) (bits32 sum)))))
      (return 0)))
  (fn main (params) u64 (uses linux) (bounds (stack 4096) (steps 131072))
    (body
      (var x (array u32 65)) (var y (array u32 65))
      (for j 1 33 (body
        (put x j 0x3f800001) (put y j 0x3f7ffffe)
        (put x (+ 32 j) (+ 0x3f800000 j)) (put y (+ 32 j) 0x3f800000)))
      (put x 33 0)
      (put x 3 0x7fc00001) (put y 35 0x7fc00002)
      (put x 34 0x7fc00123) (put y 34 0x7fc00456)
      (return (run (window (view-as f32 x) 1 (select (== (argc) 2) 63 64))
                   (window (view-as f32 y) 1 (select (== (argc) 3) 63 64)))))))
BLADE
for end in 0x08 0x07 08; do
    cat >"$tmp/load-$end" <<BLADE
(module load8 (export load8) (import)
  (fn load8 (params (a (slice f32)) (pos u64)) (vec f32 0x8)
    (uses (read a)) (bounds (stack 256) (steps 512))
    (body (var v (vec f32 0x08))
      (for j 0x0 $end (body (put v j (at a (+ pos j))))) (return v))))
BLADE
done
expect 3 "$compiler" build "$tmp/load-08" -o "$tmp/invalid" 2>"$tmp/invalid.err"
grep -Fq 'leading zeros are not allowed' "$tmp/invalid.err"
for mode in --mode=dev --mode=release build; do
    compile "$tmp/good" "$mode" "$tmp/input" bench/blade/lib/load8.blade \
        bench/blade/lib/bits32.blade bench/blade/lib/splat8.blade
    compile "$tmp/hex" "$mode" "$tmp/input" "$tmp/load-0x08" \
        bench/blade/lib/bits32.blade bench/blade/lib/splat8.blade
    cmp "$tmp/good" "$tmp/hex"
    expect 0 "$tmp/good"
    expect 255 "$tmp/good" short-x
    expect 255 "$tmp/good" short-y only
done
audit_pair 0 "$tmp/good"
# MOVUPS twice, MULPS, ADDPS. Test operand encodings and the backward edge.
bytes_at 396 18 '\104\017\020\106\000\104\017\020\117\000\105\017\131\301\101\017\130\300'
bytes_at 540 8 '\110\203\356\200\110\203\357\200'
bytes_at 548 9 '\110\071\326\017\202\137\377\377\377'
mutate 399 '\104' # unexpected SIB
mutate 409 '\300' # unlisted multiply source
mutate 413 '\301' # unlisted add source
mutate 542 '\354' # advance RSP instead of RSI
mutate 553 '\140' # jump into the first MOVUPS

# Keep the same names and signatures but exchange adjacent lanes. The
# substituted loader must run, and the scalar comparison must disagree.
cat >"$tmp/swapped" <<'BLADE'
(module load8 (export load8) (import)
  (fn load8 (params (a (slice f32)) (pos u64)) (vec f32 8)
    (uses (read a)) (bounds (stack 256) (steps 512))
    (body (var v (vec f32 8))
      (for j 0 8 (body (put v (^ j 1) (at a (+ pos j))))) (return v))))
BLADE
# The loader looks canonical except that the loop index shadows the offset.
cat >"$tmp/shadow" <<'BLADE'
(module load8 (export load8) (import)
  (fn load8 (params (a (slice f32)) (j u64)) (vec f32 8)
    (uses (read a)) (bounds (stack 256) (steps 512))
    (body (var v (vec f32 8))
      (for j 0 8 (body (put v j (at a (+ j j))))) (return v))))
BLADE
for helper in "$tmp/swapped" "$tmp/shadow" "$tmp/load-0x07"; do
    compile "$tmp/image" build "$tmp/input" "$helper" \
        bench/blade/lib/bits32.blade bench/blade/lib/splat8.blade
    expect 7 "$tmp/image"
done

# Compare the complete buffer to a forward scalar oracle on all byte values,
# including backwards, in-place and write-ahead overlap. Exercise each unroll width.
for limit in 256 257 260 261; do
    # The lookup must not erase an assertion in an otherwise pure helper.
    guard=
    if [ "$limit" = 261 ]; then guard='(assert (!= v 173))'; fi
    cat >"$tmp/input" <<BLADE
(module Map (export main) (import)
  (fn transform (params (x (slice u8)) (y (mut-slice u8))) unit
    (uses (read x) (write y)) (bounds (stack 256) (steps 65536))
    (body (for i 0 $limit (body (put y i (mark (at x i))))) (return unit)))
  (fn mark (params (v u8)) u8 (bounds (stack 80) (steps 64))
    (body $guard (let edge (<= (u8 (- v 247)) 12))
      (return (| (u8 edge) (<< (u8 (== v 173)) 5)))))
  (fn main (params) u64 (uses linux) (bounds (stack 2048) (steps 1048576))
    (body
      (var a (array u8 528)) (var b (array u8 528))
      (for mode 0 4 (body
        (for i 0 528 (body
          (let v (u8 (+ 17 (* i 197)))) (put a i v) (put b i v)))
        (let dst (select (== mode 0) (u64 266) mode))
        (call transform (window a 2 (- $limit (u64 (== (argc) 2))))
                        (window a dst (- $limit (u64 (== (argc) 3)))))
        (for i 0 $limit (body
          (let v (at b (+ i 2)))
          (put b (+ i dst) (select (== v 173) (u8 32) (u8 (or (< v 4) (> v 246)))))))
        (for i 0 528 (body (when (!= (at a i) (at b i)) (body (return 7)))))))
      (return 0))))
BLADE
    compile "$tmp/good" build "$tmp/input"
    audit_pair 0 "$tmp/good"
    if [ -n "$guard" ]; then expect 255 "$tmp/good"; continue; fi
    expect 0 "$tmp/good"
    expect 255 "$tmp/good" short-x
    expect 255 "$tmp/good" short-y only
    # MOVZX from the input followed by MOVZX from the 256-byte table.
    bytes_at 631 7 '\017\266\100\000\017\266\200'
done

# A handler can stop in the middle of the loop, before the current store.
cat >"$tmp/input" <<'BLADE'
(module Early (export main) (import)
  (effect Map (op mark (params (v u8)) u8))
  (fn transform (params (x (slice u8)) (y (mut-slice u8))) u64
    (uses Map (read x) (write y)) (bounds (stack 256) (steps 65536))
    (body (for i 0 256 (body (put y i (Map.mark (at x i))))) (return 0)))
  (fn main (params) u64 (bounds (stack 2048) (steps 1048576))
    (body (var x (array u8 256)) (var y (array u8 256)) (put x 129 3)
      (let r (handle (transform x y) (with Map
        (op mark (params (v u8)) u8
          (body (when (== v 3) (body (escape 77))) (return 1))))))
      (when (!= r 77) (body (return 8)))
      (for i 0 256 (body (when (!= (at y i) (u8 (< i 129))) (body (return 9)))))
      (return 0))))
BLADE
compile "$tmp/good" build "$tmp/input"
audit_pair 0 "$tmp/good"
expect 0 "$tmp/good"

# Only the exact raw exit_group sequence can include UD2. The ordinary
# epilogue is still checked even though the syscall does not return.
cat >"$tmp/input" <<'BLADE'
(module Quit (export main) (import) (axiom leave (nr 231) (args status))
  (fn quit (params) never (uses (syscall leave)) (bounds (stack 24) (steps 8))
    (body (return (syscall1 231 0))))
  (fn main (params) u64 (bounds (stack 24) (steps 8)) (body (return 0))))
BLADE
compile "$tmp/good" build "$tmp/input"
audit_pair 0 "$tmp/good"
bytes_at 210 9 '\270\347\000\000\000\017\005\017\013'
mutate 211 '\346'
mutate 218 '\014'
mutate 219 '\120'

# Exercise unmodified callers, including syscall4 and syscall6 in Linux
# and the full HMAC vectors. Exercise Dev and the checked Release ABI.
for tier in --mode=dev build; do
    compile "$tmp/async" "$tier" --nonfunc test/blade/nonfunc_syscalls.blade
    audit_pair 0 "$tmp/async"
    compile "$tmp/lib" "$tier" src/std/system/linux.blade src/std/core/ct.blade src/std/crypto/sha256.blade \
        src/std/collections/slab.blade src/std/collections/ring.blade src/std/collections/sort.blade test/blade/std_test.blade
    audit_pair 0 "$tmp/lib"
    compile "$tmp/hmac" "$tier" --nonfunc src/std/core/ct.blade src/std/crypto/sha256.blade \
        src/std/crypto/hmac.blade test/blade/std_hmac.blade
    audit_pair 0 "$tmp/hmac"
    expect 0 "$tmp/hmac"
done

# The checked SHA-256 fallback uses scalar builtins even when the benchmark
# helpers are linked. Importing any one shadows a builtin with a non-CT call.
set -- bench/blade/native/sha256.blade bench/blade/lib/*.blade
compile "$tmp/sha" build bench/blade/sha256.blade "$@"
audit_pair 0 "$tmp/sha"
for helper in be32 ror32 not32; do
    change '(import)' "(import $helper)" <bench/blade/sha256.blade >"$tmp/shadow.blade"
    expect 8 "$compiler" build "$tmp/shadow.blade" "$@" -o "$tmp/rejected" 2>"$tmp/log"
    grep -Fq "constant-time '(meta ct true)' check failed" "$tmp/log"
    no_output "$tmp/rejected"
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
    compile "$tmp/candidate" "$mode" "$tmp/input"
    expect 8 "$compiler" verify "$tmp/candidate"
    expect 8 "$compiler" build "$tmp/input" -o "$tmp/bad"
    no_output "$tmp/bad"
}
for mode in --mode=dev --mode=release; do
    probe '(meta ct true)' '(return (^ s 7))' 2048
    compile "$tmp/good" "$mode" "$tmp/input"
    expect 0 "$compiler" verify "$tmp/good"
    expect 34 "$tmp/good"
    size=$(wc -c <"$tmp/good")
    patch "$((size - 42))" '\020' # mismatched cleanup
    patch "$((size - 26))" '\010' # entry cannot drop arguments
    # Load secret stack argument, then dereference it, without a branch.
    patch 206 '\110\213\105\020\110\213\000\311\302\010\000'
    for body in '(when (< s 3) (body (return 2))) (return 1)' '(return (/ 100 s))'; do
        probe '(meta ct false)' "$body" 2048
        compile "$tmp/good" "$mode" "$tmp/input"
        expect 0 "$compiler" verify "$tmp/good"
        size=$(wc -c <"$tmp/good")
        patch "$((size - 44))" '\010'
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
    compile "$tmp/good" "$mode" "$tmp/input"
    expect 0 "$compiler" verify "$tmp/good"
    expect 42 "$tmp/good"
    for modrm in '\165' '\170'; do
        patch 211 "$modrm"
    done
    probe '' '(return s)' 32
    reject_build
    probe '' '(return (mix s))' 2048
    reject_build
    probe '(meta stack-fuel 2)' '(return (mix s))' 2048
    compile "$tmp/image" "$mode" "$tmp/input"
    expect 255 "$tmp/image"
    no_output "$tmp/bad"
done
run_pair() {
    for mode in --mode=dev --mode=release; do
        compile "$tmp/image" "$mode" "$tmp/input"
        expect 0 "$compiler" verify "$tmp/image"
        expect 42 "$tmp/image"
    done
}
# A caller can reach the same relocated string twice in Release. The
# jumps over the two descriptors and NUL-terminated payloads have original
# displacements of 127 and 128. Only the first fits a short jump.
ten=1234567890
hundred=$ten$ten$ten$ten$ten$ten$ten$ten$ten$ten
cat >"$tmp/input" <<BLADE
(module Slide (export main) (import)
  (fn first (params) u64 (bounds (stack 256) (steps 512))
    (body (let x "${hundred}123456789A") (return (at x 109))))
  (fn second (params) u64 (bounds (stack 256) (steps 512))
    (body (let y "$hundred${ten}B") (return (at y 110))))
  (fn main (params) u64 (bounds (stack 1024) (steps 4096))
    (body (let same "${hundred}123456789A")
      (assert (== (first) (at same 109))) (assert (== (second) 66))
      (return (- (first) 23)))))
BLADE
for mode in --mode=dev --mode=release; do
    compile "$tmp/good" "$mode" "$tmp/input"
    bytes_at 206 6 '\353\177\340\000\100\000'
    bytes_at 386 9 '\351\200\000\000\000\227\001\100\000'
    audit_pair 0 "$tmp/good"
    expect 42 "$tmp/good"
    mutate 207 '\176' # jump into the first NUL terminator
    mutate 387 '\177' # jump into the second NUL terminator
done

# Lookup must recover the outer dotted local after the inner binding dies.
# originalAx and originalBW collide under byte-wise base 33. The longer
# pair collides under word-wise base 33: the first word increases by 1
# and the second decreases by 33. Check both through full name equality.
cat >"$tmp/input" <<'BLADE'
(module Shadow (export main) (import)
  (struct S (layout 8 8) (x u64 0))
  (fn main (params) u64 (bounds (stack 512) (steps 512))
    (body (var r S) (set! r.x 5) (let r.x 7)
      (when true (body (let r.x 99) (assert (== r.x 99))))
      (let originalAx 11) (let originalBW 19)
      (let Aabcdefgxxxxxxxx 23) (let BabcdefgWxxxxxxx 42)
      (assert (== Aabcdefgxxxxxxxx 23)) (assert (== BabcdefgWxxxxxxx 42))
      (return (+ (+ (field r x) r.x) (+ originalAx originalBW))))))
BLADE
run_pair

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
      (let (mut a) (select true p (make 25))) (let (mut b) (select false (make 25) p))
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
run_pair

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
            compile "$tmp/image" build "$tmp/input"
            expect 255 "$tmp/image" ;;
        *) expect 14 "$compiler" build "$tmp/input" -o "$tmp/overflow" 2>"$tmp/log"; no_output "$tmp/overflow" ;;
    esac
done

# Cross-target builds still use their own writers, not the x86 audit.
compile "$tmp/arm" build --target=arm64 test/arm64/hello.blade
compile "$tmp/wasm" build --target=wasm32 test/wasm32_native/fib.blade
expect 8 "$compiler" verify "$tmp/arm"
expect 8 "$compiler" verify "$tmp/wasm"
expect 1 "$compiler" build --target=unknown "$tmp/input" -o "$tmp/bad"
no_output "$tmp/bad"

# Trace is raw, but cache hits must not bypass the build gate.
probe '(meta ct true)' '(return (^ s 7))' 2048
compile "$tmp/traced" --mode=trace "$tmp/input"
expect 34 "$tmp/traced" 2>"$tmp/log"
test -s "$tmp/log"
compile "$tmp/plain" build --cache "$tmp/input" 2>"$tmp/log"
expect 0 "$compiler" verify "$tmp/plain"
expect 34 "$tmp/plain" 2>"$tmp/log"
test ! -s "$tmp/log"
probe '(meta ct true)' '(return (/ 100 s))' 2048
compile "$tmp/raw" --mode=release --cache "$tmp/input" 2>"$tmp/log"
expect 8 "$compiler" build --cache "$tmp/input" -o "$tmp/plain" 2>"$tmp/log"
expect 34 "$tmp/plain"
printf 'native_audit_checks=%s\n' "$checks"
