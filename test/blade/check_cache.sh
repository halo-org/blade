#!/bin/sh
# A fresh bootstrap needs mkdir, chmod, cmp and rm. A warm one only needs
# mkdir, cmp and rm: a native Blade helper edits the binary fixtures.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
blade=build/blade_rel
[ -x "$blade" ] && [ -x build/hex0 ] || ./bootstrap.sh build
umask 077
d=build/cache.$$
interrupted=0
trap 'interrupted=1' HUP INT TERM
(trap '' HUP INT TERM; mkdir "$d")
trap 'trap "" HUP INT TERM; rm -rf "$d" || exit 1' 0
trap 'exit 1' HUP INT TERM
[ "$interrupted" = 0 ]
checks=0 controls=0

# All inputs here are private, small, regular files. For seal, change one
# bit and then recompute the checksum: the kernel still has to replay it.
while IFS= read -r line; do printf '%s\n' "$line"; done >"$d/edit.blade" <<'BLADE'
(module Edit
  (export main)
  (import Cache NativeTest)
  (fn main (params) u64
    (uses linux)
    (bounds (stack 16384) (steps 34359750000))
    (body
      (let op (argv 1))
      (var data (array u8 8192))
      (let size (read 0 data))
      (when (or (< size 0) (>= size 8192)) (body (return 1)))
      (var n u64 (u64 size))
      (when (same op "digest")
        (body
          (var h (array u8 32))
          (call sha256 (window data 0 n) h)
          (return (u64 (!= (write 1 h) 32)))))
      (when (< n 104) (body (return 2)))
      (when (same op "short") (body (set! n (- n 1))))
      (when (same op "digest-bit")
        (body (put data (- n 1) (^ (at data (- n 1)) 1))))
      (when (== (argc) 3)
        (body
          (let arg (argv 2))
          (var p u64 0)
          (for i 0 (len arg)
            (body (set! p (+ (* p 10) (- (at arg i) 48)))))
          (when (>= p (- n 32)) (body (return 3)))
          (put data p (^ (at data p) 1))))
      (when (same op "seal")
        (body (call sha256 (window data 0 (- n 32)) (window data (- n 32) 32))))
      (return (u64 (!= (write 1 (window data 0 n)) n))))))
BLADE
edit=$d/edit
fresh_build "$edit" "$blade" --mode=release src/cache.blade src/lex.blade src/parse.blade src/check.blade \
    src/mir.blade src/vcgen.blade src/kernel.blade src/solver.blade \
    test/blade/support.blade "$d/edit.blade"
vector() {
    printf %s "$1" >"$d/input"
    build/hex0 >"$d/expected" <<END
$2
END
    "$edit" digest <"$d/input" >"$d/actual"
    cmp "$d/expected" "$d/actual"
    checks=$((checks + 1))
}
vector '' e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
vector abc ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
vector abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq 248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1

# Full input blocks and a partial final block exercise the rolling schedule.
block=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef
vector "$block" a8ae6e6ee929abea3afcfc5258c8ccd6f85273e0d4626d26c7279f3250f77c8e
vector "$block${block}0123456789abcdef" 1fc1b51f3c500f5d67f8c3552975f29c33a0b5ed41d91ddef45f763c11973811

# App -> Mid -> Leaf in reverse topological order, plus unrelated Side.
app=$d/app mid=$d/mid leaf=$d/leaf side=$d/side log=$d/log
api=$mid.biface proof=$mid.bproof
module() {
    printf '(module %s (export %s) (import %s) (fn %s (params) u64 (bounds (stack 256) (steps 256)) (body (return %s))))\n' \
        "$2" "$3" "$4" "$3" "$5" >"$1"
}
change() {
    printf '(module Leaf (export number) (import) (axiom limit (floor %s)) (fn number (params) u64 (uses (trust limit)) (bounds (stack 256) (steps 256)) (body %s)))\n' \
        "$1" "$2" >"$leaf"
}
module "$app" App main Mid '(+ (value) 1)'
module "$mid" Mid value Leaf '(number)'
module "$side" Side unused '' 0
change 0 '(return 41)'

compile() {
    dest=$1; shift
    fresh_build "$dest" "$blade" "$mode" "$@" "$app" "$mid" "$leaf" "$side" 2>"$log"
}
fail() {
    printf 'cache control failed: %s (%s)\n' "$*" "$mode" >&2
    while IFS= read -r line; do printf '%s\n' "$line" >&2; done <"$log"
    exit 1
}
parity() {
    want=$1; shift
    compile "$d/plain" || fail plain
    compile "$d/cached" --cache || fail cached
    cmp "$d/plain" "$d/cached"
    status=0
    "$d/cached" || status=$?
    [ "$status" = "$want" ] || fail "program returned $status, wanted $want"
    checks=$((checks + 2))
    {
        for file in "$app" "$mid" "$leaf" "$side"; do
            IFS= read -r line && [ "$line" = "cache $1: $file" ] || fail "expected $1: $file"
            shift
            checks=$((checks + 1))
        done
        if IFS= read -r line || [ -n "$line" ]; then fail "unexpected $line"; fi
    } <"$log"
}
reject() {
    status=0
    compile "$d/rejected" --cache || status=$?
    [ "$status" = "$1" ] && no_output "$d/rejected" || fail "$2 returned $status, wanted $1"
    controls=$((controls + 1))
}
mutate() {
    record=$1 expected=$2; shift 2
    "$edit" copy <"$record" >"$d/good"
    "$edit" "$@" <"$d/good" >"$record"
    reject "$expected" "$record $*"
    "$edit" copy <"$d/good" >"$record"
}

mode=--mode=dev
parity 42 miss miss miss miss
parity 42 hit hit hit hit
"$edit" copy <"$api" >"$d/dev-api"
"$edit" copy <"$proof" >"$d/dev-proof"
mode=--mode=release
parity 42 miss miss miss miss
parity 42 hit hit hit hit
# A mixed-mode pair is corrupt. A complete older pair is merely stale.
"$edit" copy <"$d/dev-proof" >"$proof"
reject 8 'mixed dev/release'
"$edit" copy <"$d/dev-api" >"$api"
parity 42 hit miss hit hit

for record in "$api" "$proof"; do
    mutate "$record" 8 flip 0
    mutate "$record" 8 digest-bit
    mutate "$record" 8 short
    "$edit" copy <"$record" >"$d/good"
    rm "$record"
    reject 8 "missing $record"
    "$edit" copy <"$d/good" >"$record"
done
# BIF1: mode, import count, first dependency digest, framed syntax tree.
for offset in 18 19 20 52; do mutate "$api" 8 flip "$offset"; done
mutate "$api" 8 seal 20
# BPROOF02: source key, interface binding, u16 word count and first rule.
for offset in 8 40 72 73 74; do mutate "$proof" 8 flip "$offset"; done
mutate "$proof" 8 seal 40
mutate "$proof" 6 seal 72
mutate "$proof" 6 seal 73
mutate "$proof" 6 seal 74
parity 42 hit hit hit hit
# A mismatching but validly sealed source key is a miss, not a hit.
"$edit" copy <"$proof" >"$d/good"
"$edit" seal 8 <"$d/good" >"$proof"
parity 42 hit miss hit hit
cmp "$proof" "$d/good"
checks=$((checks + 1))

# Neither mode change nor a change to a specialized return can reuse the
# old stream. A private, multi-statement body edit leaves callers alone.
mode=build
parity 42 miss miss miss miss
parity 42 hit hit hit hit
mode=--mode=trace
parity 42 miss miss miss miss
mode=--mode=dev
parity 42 miss miss miss miss
change 0 '(return (+ 40 2))'
parity 43 miss miss miss hit
parity 43 hit hit hit hit
change 1 '(return (+ 40 2))'
parity 43 miss miss miss hit
change 1 '(let x 42) (return x)'
parity 43 miss miss miss hit
change 1 '(let x 43) (return x)'
parity 44 hit hit miss hit
change 1 '(let x 43) (return (/ x 0))'
reject 6 'invalid leaf'
change 1 '(let x 43) (return x)'
parity 44 hit hit hit hit
printf 'cache_checks=%s cache_controls=%s\n' "$checks" "$controls"
