#!/bin/sh
# ./test/proof_cache.sh [--check] [bootstrap-directory]
# --check exercises one cold/hot/edit cycle without host timers.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/.." ;; esac
rounds=21
if [ "${1:-}" = --check ]; then rounds=1; shift; fi
work=$(mktemp -d)
trap 'rm -rf "$work"' 0
trap 'exit 1' HUP INT TERM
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
"$blade" --mode=release src/cache.blade src/lex.blade src/parse.blade src/check.blade \
    src/mir.blade src/vcgen.blade src/kernel.blade src/solver.blade \
    "$work/digest.blade" -o "$work/digest"
vector() {
    printf '%s' "$1" | "$work/digest" >"$work/actual"
    printf '%s\n' "$2" | "$boot/hex0" >"$work/expected"
    same "$work/actual" "$work/expected"
}
vector '' e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
vector abc ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
vector abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq 248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1

# Resolve in reverse topological order. Side is independent of Leaf -> Mid -> App.
leaf=$work/leaf.blade
api=$leaf.biface
proof=$leaf.bproof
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
module "$work/mid.blade" Mid value Leaf '(number)'
module "$work/app.blade" App main Mid '(+ (value) 1)'
module "$work/side.blade" Side unused '' 0
app=$work/app.blade
mid=$work/mid.blade
side=$work/side.blade
set -- "$app" "$mid" "$leaf" "$side"
log=$work/log
out=$work/a.out
cached() {
    "$blade" --mode=dev --cache "$app" "$mid" "$leaf" "$side" -o "$out" 2>"$log"
}
expect() {
    want=$1 got=0
    shift
    "$@" || got=$?
    if [ "$got" != "$want" ]; then cat "$log" >&2; echo "expected $want, got $got" >&2; exit 1; fi
    checks=$((checks+1))
}
reject() {
    rm -f "$out"
    expect "$1" cached
    [ ! -e "$out" ]
    controls=$((controls+1))
}
counts() {
    [ "$(grep -c '^cache miss: ' "$log")" = "$1" ]
    [ "$(grep -c '^cache hit: ' "$log")" = "$2" ]
    checks=$((checks+2))
}
# Keep binary data out of shell variables, including NULs in SHA digests.
part() {
    dd if="$1" bs=1 skip="$2" count="$3" 2>/dev/null
}
prefix() {
    part "$1" 0 "$(( $(wc -c <"$1") - 32 ))"
}
trailer() {
    part "$1" "$(( $(wc -c <"$1") - 32 ))" 32
}
"$blade" --mode=dev "$@" -o "$work/plain"
[ ! -e "$api" ] && [ ! -e "$proof" ] || exit 1
cached
counts 4 0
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
cached
counts 0 4
same "$work/plain" "$out"
rm "$work"/*.biface "$work"/*.bproof
"$boot/blade0" --mode=dev --cache "$leaf" "$mid" "$side" "$app" -o "$out" 2>"$log"
counts 4 0
for f in "$work/orig/"*; do same "$f" "$work/${f##*/}"; done

# Changed bytes, truncation, missing pair, symlink and re-sealed invalid proof.
for f in "$api" "$proof"; do
    printf X | dd of="$f" bs=1 seek=12 conv=notrunc status=none
    reject 8
    cp "$work/orig/${f##*/}" "$f"
done
: >"$proof"
reject 8
rm "$proof"
reject 8
ln -s "$work/orig/leaf.blade.bproof" "$proof"
reject 8
rm "$proof"
cp "$work/orig/leaf.blade.bproof" "$proof"
# BPROOF02 stores this four-word certificate in six bytes. Re-encode
# the same words at full width, then corrupt a high byte of the rule.
seal_proof() {
    { cat "$work/prefix"; "$work/digest" <"$work/prefix"; } >"$proof"
}
[ "$(wc -c <"$proof")" -eq 110 ]
{
    part "$proof" 0 72
    printf '\004\200'
    for pos in 74 75 76 77; do
        part "$proof" "$pos" 1
        printf '\000\000\000\000\000\000\000'
    done
} >"$work/prefix"
seal_proof
cached
counts 0 4
same "$work/plain" "$out"
printf '\001' | dd of="$work/prefix" bs=1 seek=81 conv=notrunc status=none
seal_proof
reject 6
cp "$work/orig/leaf.blade.bproof" "$proof"
# A re-sealed short record must not read into the trailer or next module.
part "$proof" 0 76 >"$work/prefix"
seal_proof
reject 6
cp "$work/orig/leaf.blade.bproof" "$proof"
# Keep every key and checksum valid, change only the kernel rule in record one.
prefix "$proof" >"$work/prefix"
printf '\377' | dd of="$work/prefix" bs=1 seek=74 conv=notrunc status=none
seal_proof
reject 6
cp "$work/orig/leaf.blade.bproof" "$proof"
{ prefix "$proof"; printf 'trailing'; } >"$work/prefix"
seal_proof
reject 8
cp "$work/orig/leaf.blade.bproof" "$proof"
leaf_body 0 '(/ 3 0)'
reject 6
same "$proof" "$work/orig/leaf.blade.bproof"
# The caller can specialize a single-return body. Even a same-shape
# change can affect proofs about the result. The second edit also adds
# a new arithmetic obligation in Mid. Neither may replay stale proofs.
for value in 42 '(+ 40 2)'; do
    leaf_body 0 "$value"
    cached
    counts 3 1
    grep -Fxq "cache hit: $work/side.blade" "$log"
    expect 43 "$out"
    cached
    counts 0 4
done
leaf_body 1 '(+ 40 2)'
cached
counts 3 1
grep -Fxq "cache hit: $work/side.blade" "$log"
"$blade" --mode=release --cache "$@" -o "$out" 2>"$log"
counts 4 0
"$blade" --mode=release --cache "$@" -o "$out" 2>"$log"
counts 0 4
expect 43 "$out"
module "$leaf" Leaf number Mid 41
reject 8
grep -q 'Cyclic module imports' "$log"
module "$leaf" Leaf number "Side Side" 41
reject 8
module "$leaf" Leaf number Missing 41
reject 8
printf 'SHA-256 vectors, deterministic pairs, trust closure, replay and rejection passed\n'

# Cached self-compilation must preserve both of the uncached fixed points.
mkdir "$work/self"
cp src/*.blade "$work/self/"
for mode in dev release; do
    reference=$boot/blade1
    if [ "$mode" = release ]; then reference=$boot/blade_rel; fi
    for pass in cold hot; do
        "$blade" --mode="$mode" --cache "$work/self/"*.blade -o "$out" 2>"$log"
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
    "$blade" --mode=release "$profile/"*.blade -o "$work/plain"
    "$blade" --mode=release --cache "$profile/"*.blade -o "$out" 2>"$log"
    counts 6 0
    same "$work/plain" "$out"
    "$blade" --mode=release --cache "$profile/"*.blade -o "$out" 2>"$log"
    counts 0 6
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
    if [ "$rounds" -gt 1 ]; then start=$("$work/timer"); fi
    "$blade" --mode=release "$@" -o "$out" 2>"$log"
    if [ "$rounds" -gt 1 ]; then
        end=$("$work/timer")
        [ "$end" -gt "$start" ]
        echo $((end-start)) >>"$work/$phase.ns"
    fi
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
    set -- $(cat "$work/$1.ns")
    [ "$#" = "$rounds" ] || exit 1
    ns=$(median_ns "$@")
    printf '%d\n' "$((ns / 1000))"
}
plain=$(median_us plain)
cold=$(median_us cold)
hot=$(median_us hot)
edit=$(median_us edited)
api=$(median_us interface)
printf '48 modules, median of %d: uncached %s ms, cold %s ms, hot %s ms, one body edit %s ms, one interface edit %s ms (%sx cold/hot)\n' \
    "$rounds" "$(decimal3 "$plain")" "$(decimal3 "$cold")" "$(decimal3 "$hot")" \
    "$(decimal3 "$edit")" "$(decimal3 "$api")" "$(ratio3 "$cold" "$hot")"
