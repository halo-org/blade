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
# Keep every key and checksum valid, change only the kernel rule in record one.
prefix "$proof" >"$work/prefix"
printf '\377' | dd of="$work/prefix" bs=1 seek=80 conv=notrunc status=none
{ cat "$work/prefix"; "$work/digest" <"$work/prefix"; } >"$proof"
reject 6
cp "$work/orig/leaf.blade.bproof" "$proof"
{ prefix "$proof"; printf 'trailing'; } >"$work/prefix"
{ cat "$work/prefix"; "$work/digest" <"$work/prefix"; } >"$proof"
reject 8
cp "$work/orig/leaf.blade.bproof" "$proof"
leaf_body 0 '(/ 3 0)'
reject 6
same "$proof" "$work/orig/leaf.blade.bproof"
# An edit to the value of the leaf leaves its public interface intact.
leaf_body 0 42
cached
counts 1 3
grep -Fxq "cache miss: $leaf" "$log"
expect 43 "$out"
same "$api" "$work/orig/leaf.blade.biface"
# Changing the expression shape can also change the certificate stream
# required by a caller. Accept a verified rebuild or fail closed on the
# stale certificate. Even then a clean cache must compile the new body.
leaf_body 0 '(+ 40 2)'
rm -f "$out"
status=0
cached || status=$?
if [ "$status" -ne 0 ]; then
    [ "$status" -eq 6 ]
    grep -Fq 'Unproved VC: certificate replay' "$log"
    [ ! -e "$out" ]
    rm "$work"/*.biface "$work"/*.bproof
    cached
    counts 4 0
fi
expect 43 "$out"
same "$api" "$work/orig/leaf.blade.biface"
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

# Paired wall times: a cold cached build, hot rebuild and single-leaf edit.
# Creation/deletion of fixture inputs and all validations are outside the timer.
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
time_build() {
    phase=$1 misses=$2 hits=$3 result=$4
    shift 4
    if [ "$rounds" -gt 1 ]; then start=$(date +%s%N); fi
    "$blade" --mode=release --cache "$@" -o "$out" 2>"$log"
    if [ "$rounds" -gt 1 ]; then
        end=$(date +%s%N)
        echo $(((end-start)/1000)) >>"$work/$phase.us"
    fi
    counts "$misses" "$hits"
    expect "$result" "$out"
}
r=0
while [ "$r" -lt "$rounds" ]; do
    rm -f "$work/bench/"*.biface "$work/bench/"*.bproof
    module "$1" M0 g0 '' 1
    time_build cold 48 0 48 "$@"
    time_build hot 0 48 48 "$@"
    module "$1" M0 g0 '' 2
    time_build edited 1 47 49 "$@"
    r=$((r+1))
done
printf 'cache_checks=%d cache_controls=%d\n' "$checks" "$controls"
if [ "$rounds" -eq 1 ]; then exit 0; fi
median() { sort -n "$work/$1.us" | sed -n '11p'; }
awk -v cold="$(median cold)" -v hot="$(median hot)" -v edit="$(median edited)" \
    'BEGIN {printf "48 modules, median of 21: cold %.3f ms, hot %.3f ms, one edit %.3f ms (%.3fx vs cold)\n", cold/1000, hot/1000, edit/1000, cold/edit}'
