#!/bin/sh
# ./test/proof_cache.sh [--check] [bootstrap-directory]
# --check exercises one cold/hot/edit cycle without host timers.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/.." ;; *) cd .. ;; esac
. ./test/blade/check_common.sh
rounds=21
if [ "${1:-}" = --check ]; then rounds=1; shift; fi
check_workspace
work=$d
boot=${1:-$work/bootstrap}
if [ "$#" -eq 0 ]; then ./bootstrap.sh "$boot"; fi
blade=$boot/blade_rel
checks=0
controls=0
same() {
    cmp "$1" "$2"
    checks=$((checks+1))
}

# Native SHA-256 oracle for resealing deliberately malformed test records.
cat >"$work/digest.blade" <<'BLADE'
(module Digest
  (export main)
  (import Cache)
  (fn main (params) u64
    (uses linux)
    (bounds (stack 4096) (heap 1048576) (steps 34359740000))
    (body
      (let data (mmap 1048576))
      (var used u64 0)
      (while (< used (len data))
        (decreases (- (len data) used))
        (body
          (let n (read 0 (window data used (- (len data) used))))
          (when (< n 0)
            (body (return 1)))
          (when (== n 0)
            (body
              (var digest (array u8 32))
              (call sha256 (window data 0 used) digest)
              (when (!= (write 1 digest) 32)
                (body (return 1)))
              (return 0)))
          (set! used (+ used (u64 n)))))
      (return 1))))
BLADE
fresh_build "$work/digest" "$blade" --mode=release src/cache.blade src/lex.blade src/parse.blade src/check.blade \
    src/mir.blade src/vcgen.blade src/kernel.blade src/solver.blade \
    "$work/digest.blade"
digest_is() {
    "$work/digest" <"$work/input" >"$work/actual"
    "$boot/hex0" >"$work/expected" <<END
$1
END
    same "$work/actual" "$work/expected"
}
vector() {
    printf '%s' "$1" >"$work/input"
    digest_is "$2"
}
vector '' e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
vector abc ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
vector abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq 248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1

# Four full blocks, with distinct bytes in both halves of every word pair.
i=0
while [ "$i" -lt 256 ]; do
    printf '%02x' "$i"
    i=$((i+1))
done >"$work/hex"
"$boot/hex0" <"$work/hex" >"$work/input"
digest_is 40aff2e9d2d8922e47afd4648e6967497158785fbd1da870e7110266bf944880

# Resolve in reverse topological order. Side is independent of Leaf -> Mid -> App.
app=$work/app.blade
mid=$work/mid.blade
side=$work/side.blade
leaf=$work/leaf.blade
api=$leaf.biface
proof=$leaf.bproof
saved_proof=$work/orig/leaf.blade.bproof
leaf_body() {
    cat >"$leaf" <<BLADE
(module Leaf (export number) (import)
  (axiom limit (floor $1))
  (fn number (params) u64 (uses (trust limit))
    (bounds (stack 64) (heap 0) (steps 64)) (body (return $2))))
BLADE
}
module() {
    cat >"$1" <<BLADE
(module $2 (export $3) (import $4)
  (fn $3 (params) u64 (uses) (bounds (stack 256) (heap 0) (steps 256))
    (body (return $5))))
BLADE
}
leaf_body 0 41
module "$mid" Mid value Leaf '(number)'
module "$app" App main Mid '(+ (value) 1)'
module "$side" Side unused '' 0
set -- "$app" "$mid" "$leaf" "$side"
log=$work/log
out=$work/a.out
cached() {
    cache_mode=$1; shift
    fresh_build "$out" "$blade" --mode="$cache_mode" --cache "$@" 2>"$log"
}
expect() {
    expect_status "$@" || { cat "$log" >&2; exit 1; }
    checks=$((checks+1))
}
reject() {
    expect "$1" cached dev "$app" "$mid" "$leaf" "$side"
    no_output "$out"
    controls=$((controls+1))
}
counts() {
    nm=0 nh=0
    while IFS= read -r line || [ -n "$line" ]; do
        case $line in
            'cache miss: '*) nm=$((nm+1)) ;;
            'cache hit: '*) nh=$((nh+1)) ;;
            *) printf 'unexpected cache message: %s\n' "$line" >&2; exit 1 ;;
        esac
    done <"$log"
    [ "$nm" = "$1" ] && [ "$nh" = "$2" ] || exit 1
    checks=$((checks+2))
}
check_cache() {
    misses=$1 hits=$2; shift 2
    cached "$@"
    counts "$misses" "$hits"
}
# Keep binary data out of shell variables, including NULs in SHA digests.
part() {
    dd if="$1" bs=1 skip="$2" count="$3" 2>/dev/null
}
prefix() {
    bytes=$(wc -c <"$1")
    part "$1" 0 "$((bytes - 32))"
}
trailer() {
    bytes=$(wc -c <"$1")
    part "$1" "$((bytes - 32))" 32
}
fresh_build "$work/plain" "$blade" --mode=dev "$@"
no_output "$api"
no_output "$proof"
check_cache 4 0 dev "$@"
same "$work/plain" "$out"
expect 42 "$out"
mkdir "$work/orig"
cp "$work"/*.biface "$work"/*.bproof "$work/orig/"
for f do
    "$work/digest" <"$f" >"$work/hash"
    part "$f.bproof" 8 32 >"$work/chunk"
    same "$work/hash" "$work/chunk"
    trailer "$f.biface" >"$work/hash"
    part "$f.bproof" 40 32 >"$work/chunk"
    same "$work/hash" "$work/chunk"
    for record in "$f.biface" "$f.bproof"; do
        prefix "$record" >"$work/prefix"
        "$work/digest" <"$work/prefix" >"$work/hash"
        trailer "$record" >"$work/chunk"
        same "$work/hash" "$work/chunk"
    done
done
check_cache 0 4 dev "$@"
same "$work/plain" "$out"
rm "$work"/*.biface "$work"/*.bproof
fresh_build "$out" "$boot/blade0" --mode=dev --cache "$leaf" "$mid" "$side" "$app" 2>"$log"
counts 4 0
for f in "$work/orig/"*; do same "$f" "$work/${f##*/}"; done

# Changed bytes, truncation, missing pair, symlink and re-sealed invalid proof.
for f in "$api" "$proof"; do
    patch_bytes "$f" 12 X
    reject 8
    cp "$work/orig/${f##*/}" "$f"
done
: >"$proof"
reject 8
rm "$proof"
reject 8
ln -s "$saved_proof" "$proof"
reject 8
rm "$proof"
cp "$saved_proof" "$proof"
# BPROOF02 stores this four-word certificate in six bytes. Re-encode
# the same words at full width, then corrupt a high byte of the rule.
seal_proof() {
    { cat "$work/prefix"; "$work/digest" <"$work/prefix"; } >"$proof"
}
reject_proof() {
    seal_proof
    reject "$1"
    cp "$saved_proof" "$proof"
}
expect_output 110 wc -c <"$proof"
{
    part "$proof" 0 72
    printf '\004\200'
    for pos in 74 75 76 77; do
        part "$proof" "$pos" 1
        printf '\000\000\000\000\000\000\000'
    done
} >"$work/prefix"
seal_proof
check_cache 0 4 dev "$@"
same "$work/plain" "$out"
patch_bytes "$work/prefix" 81 '\001'
reject_proof 6
# A re-sealed short record must not read into the trailer or next module.
part "$proof" 0 76 >"$work/prefix"
reject_proof 6
# Keep every key and checksum valid, change only the kernel rule in record one.
prefix "$proof" >"$work/prefix"
patch_bytes "$work/prefix" 74 '\377'
reject_proof 6
{ prefix "$proof"; printf 'trailing'; } >"$work/prefix"
reject_proof 8
leaf_body 0 '(/ 3 0)'
reject 6
same "$proof" "$saved_proof"
# The caller can specialize a single-return body. Even a same-shape
# change can affect proofs about the result. The second edit also adds
# a new arithmetic obligation in Mid. Neither may replay stale proofs.
for value in 42 '(+ 40 2)'; do
    leaf_body 0 "$value"
    check_cache 3 1 dev "$@"
    grep -Fxq "cache hit: $side" "$log"
    expect 43 "$out"
    check_cache 0 4 dev "$@"
done
leaf_body 1 '(+ 40 2)'
check_cache 3 1 dev "$@"
grep -Fxq "cache hit: $side" "$log"
check_cache 4 0 release "$@"
check_cache 0 4 release "$@"
expect 43 "$out"
module "$leaf" Leaf number Mid 41
reject 8
grep -Fq 'Cyclic module imports' "$log"
module "$leaf" Leaf number 'Side Side' 41
reject 4
grep -Fq "error[E004]: duplicate import of module 'Side'" "$log"
module "$leaf" Leaf number Missing 41
reject 4
grep -Fq "error[E004]: imported module 'Missing' was not provided" "$log"
printf 'SHA-256 vectors, deterministic pairs, trust closure, replay and rejection passed\n'

# Only the pure root contributes a source digest to the policy. Both
# modules still bind their own proof to the exact original source bytes.
mkdir "$work/inputs" "$work/objects"
caller=$work/inputs/app.blade
root=$work/inputs/leaf.blade
module "$caller" App main Leaf '(number)'
cat >"$root" <<'BLADE'
(module Leaf (pure) (export number) (import)
  (fn number (params) u64 (bounds (stack 64) (steps 64)) (body (return 42))))
BLADE
fresh_build "$work/plain" "$blade" build "$caller" "$root"
for phase in cold warm caller-edit root-edit; do
    case $phase in
        caller-edit) printf '\n' >>"$caller" ;;
        root-edit) printf '\n' >>"$root" ;;
    esac
    fresh_build "$out" "$blade" build --cache="$work/objects" "$caller" "$root" 2>"$log"
    case $phase in
        warm) counts 0 2 ;;
        caller-edit) counts 1 1; grep -Fxq "cache hit: $root" "$log" ;;
        *) counts 2 0 ;;
    esac
    same "$work/plain" "$out"
    for name in App Leaf; do
        input=$caller
        if [ "$name" = Leaf ]; then input=$root; fi
        no_output "$input.biface"
        no_output "$input.bproof"
        "$work/digest" <"$input" >"$work/hash"
        part "$work/objects/$name.bproof" 8 32 >"$work/chunk"
        same "$work/hash" "$work/chunk"
    done
done

# Cached self-compilation must preserve both of the uncached fixed points.
mkdir "$work/self"
cp src/*.blade "$work/self/"
for mode in dev release; do
    reference=$boot/blade1
    if [ "$mode" = release ]; then reference=$boot/blade_rel; fi
    for pass in cold hot; do
        cached "$mode" "$work/self/"*.blade
        same "$reference" "$out"
    done
done

# Stack fuel in an independent module disables intrinsic guards across
# the whole image. Release proof streams from the two profiles differ.
profile=$work/profile
mkdir "$profile"
cp bench/blade/sha256.blade bench/blade/lib/be32.blade bench/blade/lib/not32.blade \
    bench/blade/lib/ror32.blade "$profile/"
module "$profile/main.blade" Entry main '' 42
for policy in '' '(meta stack-fuel 1)' ''; do
    printf '(module Extra (export zed) (import) (fn zed (params) u64 %s (bounds (stack 64) (steps 64)) (body (return 0))))\n' \
        "$policy" >"$profile/side.blade"
    fresh_build "$work/plain" "$blade" --mode=release "$profile/"*.blade
    check_cache 6 0 release "$profile/"*.blade
    same "$work/plain" "$out"
    check_cache 0 6 release "$profile/"*.blade
    same "$work/plain" "$out"
done

# Wall times include process launch and the native monotonic timer.
# Report uncached too: these tiny proofs may cost less than cache I/O.
# Creation/deletion of fixture inputs and all validations are outside the timer.
if [ "$rounds" -gt 1 ]; then
    . ./bench/metrics.sh
    build_timer "$blade" "$work/timer"
fi
mkdir "$work/bench"
set -- "$work/bench/M0.blade"
i=1
while [ "$i" -lt 48 ]; do
    file=$work/bench/M$i.blade
    set -- "$@" "$file"
    name=g$i
    if [ "$i" -eq 47 ]; then name=main; fi
    module "$file" M$i "$name" "M$((i-1))" "(+ (g$((i-1))) (+ 1 0))"
    i=$((i+1))
done
# Multiple statements keep an implementation detail out of caller VCs.
private_edit() {
    printf '(module M0 (export g0) (import) (fn g0 (params) u64 (bounds (stack 256) (steps %s)) (body (let x %s) (return x))))\n' "${3:-256}" "$2" >"$1"
}
time_build() {
    phase=$1 misses=$2 hits=$3 result=$4
    shift 4
    if [ "$phase" != plain ]; then set -- --cache "$@"; fi
    clear_output "$out"
    if [ "$rounds" -gt 1 ]; then start=$("$work/timer"); fi
    "$blade" --mode=release "$@" -o "$out" 2>"$log"
    if [ "$rounds" -gt 1 ]; then
        end=$("$work/timer")
        [ "$end" -gt "$start" ]
        echo $((end-start)) >>"$work/$phase.ns"
    fi
    [ -s "$out" ]
    counts "$misses" "$hits"
    case $phase in
        plain) cp "$out" "$work/plain" ;;
        cold|hot) same "$work/plain" "$out" ;;
    esac
    expect "$result" "$out"
}
r=0
while [ "$r" -lt "$rounds" ]; do
    rm -f "$work/bench/"*.biface "$work/bench/"*.bproof
    private_edit "$1" 1
    time_build plain 0 0 48 "$@"
    time_build cold 48 0 48 "$@"
    time_build hot 0 48 48 "$@"
    cp "$1.biface" "$work/opaque"
    private_edit "$1" 2
    time_build edited 1 47 49 "$@"
    same "$work/opaque" "$1.biface"
    private_edit "$1" 2 257
    time_build interface 48 0 49 "$@"
    r=$((r+1))
done
printf 'cache_checks=%d cache_controls=%d\n' "$checks" "$controls"
if [ "$rounds" -eq 1 ]; then exit 0; fi
median_us() {
    samples=$work/$1.ns
    set --
    while IFS= read -r point; do
        case $point in ''|0*|*[!0-9]*) exit 1 ;; esac
        set -- "$@" "$point"
    done <"$samples" || exit $?
    [ "$#" = "$rounds" ] || exit 1
    ns=$(median_ns "$@") || exit $?
    printf '%d\n' "$((ns / 1000))"
}
set --
for phase in plain cold hot edited interface; do
    us=$(median_us "$phase")
    case $phase in cold) cold=$us ;; hot) hot=$us ;; esac
    value=$(decimal3 "$us")
    set -- "$@" "$value"
done
ratio=$(ratio3 "$cold" "$hot")
printf '48 modules, median of %d: uncached %s ms, cold %s ms, hot %s ms, one body edit %s ms, one interface edit %s ms (%sx cold/hot)\n' \
    "$rounds" "$@" "$ratio"
