#!/bin/bash
# Run from the repository root. Optional argument: completed bootstrap directory.
set -euo pipefail
export LC_ALL=C
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
boot=${1:-$work/bootstrap}
if (($#==0)); then ./bootstrap.sh "$boot"; fi
blade=$boot/blade_rel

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
"$blade" --mode=release src/{cache,lex,parse,check,mir,vcgen,kernel,solver}.blade \
    "$work/digest.blade" -o "$work/digest"
hex() { od -An -v -tx1 | tr -d ' \n'; }
vector() { [[ $(printf '%s' "$1" | "$work/digest" | hex) == "$2" ]]; }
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
files=("$work"/{app,mid,leaf,side}.blade)
log=$work/log
out=$work/a.out
cached() { "$blade" --mode=dev --cache "${files[@]}" -o "$out" 2>"$log"; }
expect() {
    local want=$1 got=0
    shift
    "$@" || got=$?
    if [[ $got != "$want" ]]; then cat "$log" >&2; echo "expected $want, got $got" >&2; exit 1; fi
}
reject() {
    rm -f "$out"
    expect "$1" cached
    [[ ! -e $out ]]
}
counts() {
    [[ $(grep -c '^cache miss: ' "$log") == "$1" ]]
    [[ $(grep -c '^cache hit: ' "$log") == "$2" ]]
}
"$blade" --mode=dev "${files[@]}" -o "$work/plain"
[[ ! -e $api && ! -e $proof ]]
cached
counts 4 0
cmp "$work/plain" "$out"
expect 42 "$out"
mkdir "$work/orig"
cp "$work"/*.biface "$work"/*.bproof "$work/orig/"
for f in "${files[@]}"; do
    cmp <("$work/digest" <"$f") <(dd if="$f.bproof" bs=1 skip=8 count=32 status=none)
    cmp <(tail -c32 "$f.biface") <(dd if="$f.bproof" bs=1 skip=40 count=32 status=none)
    for record in "$f.biface" "$f.bproof"; do
        cmp <(head -c -32 "$record" | "$work/digest") <(tail -c32 "$record")
    done
done
cached
counts 0 4
cmp "$work/plain" "$out"
rm "$work"/*.biface "$work"/*.bproof
"$boot/blade0" --mode=dev --cache "$work"/{leaf,mid,side,app}.blade -o "$out" 2>"$log"
counts 4 0
for f in "$work/orig/"*; do cmp "$f" "$work/${f##*/}"; done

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
head -c -32 "$proof" >"$work/prefix"
printf '\377' | dd of="$work/prefix" bs=1 seek=80 conv=notrunc status=none
{ cat "$work/prefix"; "$work/digest" <"$work/prefix"; } >"$proof"
reject 6
cp "$work/orig/leaf.blade.bproof" "$proof"
{ head -c -32 "$proof"; printf 'trailing'; } >"$work/prefix"
{ cat "$work/prefix"; "$work/digest" <"$work/prefix"; } >"$proof"
reject 8
cp "$work/orig/leaf.blade.bproof" "$proof"
leaf_body 0 '(/ 3 0)'
reject 6
cmp "$proof" "$work/orig/leaf.blade.bproof"
leaf_body 0 '(+ 40 2)'
cached
counts 1 3
grep -Fxq "cache miss: $leaf" "$log"
expect 43 "$out"
cmp "$api" "$work/orig/leaf.blade.biface"
leaf_body 1 '(+ 40 2)'
cached
counts 3 1
grep -Fxq "cache hit: $work/side.blade" "$log"
"$blade" --mode=release --cache "${files[@]}" -o "$out" 2>"$log"
counts 4 0
"$blade" --mode=release --cache "${files[@]}" -o "$out" 2>"$log"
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
    if [[ $mode == release ]]; then reference=$boot/blade_rel; fi
    for pass in cold hot; do
        "$blade" --mode="$mode" --cache "$work/self/"*.blade -o "$out" 2>"$log"
        cmp "$reference" "$out"
    done
done

# Paired wall times: a cold cached build, hot rebuild and single-leaf edit.
# Creation/deletion of fixture inputs and all validations are outside the timer.
mkdir "$work/bench"
files=()
for ((i=0; i<48; i++)); do
    files+=("$work/bench/M$i.blade")
    (( i == 0 )) && continue
    name=f$i
    if ((i==47)); then name=main; fi
    module "${files[i]}" M$i "$name" "M$((i-1))" "(+ (f$((i-1))) (+ 1 0))"
done
time_build() {
    local start=$EPOCHREALTIME end
    "$blade" --mode=release --cache "${files[@]}" -o "$out" 2>"$log"
    end=$EPOCHREALTIME
    echo $((10#${end/./} - 10#${start/./})) >>"$work/$1.us"
    counts "$2" "$3"
    expect "$4" "$out"
}
for ((r=0; r<21; r++)); do
    rm -f "$work/bench/"*.biface "$work/bench/"*.bproof
    module "${files[0]}" M0 f0 '' 1
    time_build cold 48 0 48
    time_build hot 0 48 48
    module "${files[0]}" M0 f0 '' 2
    time_build edited 1 47 49
done
median() { sort -n "$work/$1.us" | sed -n '11p'; }
awk -v cold="$(median cold)" -v hot="$(median hot)" -v edit="$(median edited)" \
    'BEGIN {printf "48 modules, median of 21: cold %.3f ms, hot %.3f ms, one edit %.3f ms (%.3fx vs cold)\n", cold/1000, hot/1000, edit/1000, cold/edit}'
