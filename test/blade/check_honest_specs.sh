#!/bin/sh
# Temporary opt-in for closed proof and machine-resource checks. Do not
# infer success from diagnostics alone or allow stale images to pass.
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
checks=0
program() {
    printf '(module M (export main) (import) %s)\n' "$1" >"$d/input"
}
refuse() {
    expected=$1
    shift
    rc=0
    "$cc" "$@" >"$d/log" 2>"$d/err" || rc=$?
    if [ "$rc" != "$expected" ] || [ -s "$d/log" ] ||
       ! grep -Fq "error[E$(printf '%03d' "$expected")]:" "$d/err"; then
        cat "$d/err" >&2
        fail "expected $expected, got $rc: $*"
    fi
    checks=$((checks+1))
}
bad_build() {
    rm -f "$d/rejected"
    refuse "$1" "$mode" --honest "$d/input" -o "$d/rejected"
    [ ! -e "$d/rejected" ] || fail 'published a rejected build'
}
bad_claim() {
    program "$2"
    bad_build "$1"
    refuse "$1" audit --honest "$d/input"
    refuse "$1" audit --status --honest "$d/input"
}

for cc in "$bin/blade1" "$blade"; do
    mode=build
    # Compact views may elide defaults, but never print an empty header.
    program '(fn main (params) u64 (bounds (heap 0)) (body (return 0)))'
    "$cc" audit --honest "$d/input" >"$d/report"
    grep -Fxq '(fn main (params) u64)' "$d/report"
    checks=$((checks+1))

    # The leaf has an exact native stack peak of 16 bytes. Equality of
    # the entire image checks the inferred cap, not just acceptance.
    program '(fn main (params) u64 (body (return 0)))'
    "$cc" build --honest "$d/input" -o "$d/inferred"
    program '(fn main (params) u64 (bounds (stack 16)) (body (return 0)))'
    "$cc" build --honest "$d/input" -o "$d/exact"
    cmp "$d/inferred" "$d/exact"
    verify_both 0 "$d/inferred"
    checks=$((checks+3))

    program '(fn pass (params (n u64)) u64 (spec (requires (<= n 9))) (body (return n)))
      (fn main (params) u64 (bounds (steps 64)) (spec (ensures (<= result 9)))
        (body (call pass 8) (return 9)))'
    "$cc" audit --status --honest "$d/input" >"$d/report"
    grep -Fxq 'proved_clauses=2 unproved_clauses=0 unproved_export_clauses=0 unproved_bounds=1' "$d/report"
    "$cc" build --honest "$d/input" -o "$d/good"
    status 9 "$d/good"
    checks=$((checks+2))

    # One successful call cannot cover a second, unproved call. A
    # dominating assertion must be both strong enough and early enough.
    leaf='(fn leaf (params (x (slice u8))) u64 (uses (read x))
      (spec (requires (<= (len x) 8))) (body (return 0)))'
    caller='(fn caller (params (x (slice u8))) u64 (uses (read x)) (body'
    tail='(return (leaf x)))) (fn main (params) u64 (body (return (leaf "123"))))'
    program "$leaf $caller (assert (<= (len x) 8)) $tail"
    "$cc" build --honest "$d/input" -o "$d/good"
    verify_both 0 "$d/good"
    checks=$((checks+2))
    bad_claim 6 "$leaf $caller (assert (<= (len x) 9)) $tail"
    bad_claim 6 "$leaf $caller (call leaf x) (assert (<= (len x) 8)) $tail"
    bad_claim 6 "$leaf $caller (when (== (len x) 8) (body (assert (<= (len x) 8)))) $tail"

    type='(struct S (layout 8 8) (inv (<= self.n 8)) (n u64 0))'
    program "$type (fn main (params) u64 (body (let s (S 7)) (return s.n)))"
    "$cc" audit --status --honest "$d/input" >"$d/report"
    grep -Fxq '  inv [proved] (<= self.n 8)' "$d/report"
    "$cc" build --honest "$d/input" -o "$d/good"
    status 7 "$d/good"
    checks=$((checks+2))
    bad_claim 6 "$type (fn main (params) u64 (body (let s (S 9)) (return s.n)))"
    main='(fn main (params) u64 (body (return 0)))'
    bad_claim 6 "$type $main"
    bad_claim 6 "(fn unseen (params (x u64)) u64 (spec (requires (< x 3))) (body (return x))) $main"
    bad_claim 6 "(fn private (params) u64 (spec (ensures (opaque result))) (body (return 7))) $main"
    bad_claim 6 "(effect E (op read-one (params) u64 (spec (ensures (opaque result))))) $main"
    bad_claim 6 '(fn main (params) u64 (spec (ensures (opaque result))) (body (return 0)))'
    bad_claim 6 '(fn main (params) u64 (spec (ensures (== result 1))) (body (return 0)))'
    bad_claim 6 '(fn main (params) u64 (body (for i 0 2 (invariant (opaque i)) (body)) (return 0)))'
    bad_claim 4 '(fn main (params) u64 (spec (ensures (== result result))) (body (return 0)))'
    bad_claim 3 '(fn main (params) u64 (spec) (body (return 0)))'
    bad_claim 3 '(fn main (params) u64 (bounds) (body (return 0)))'

    program '(fn main (params) u64 (bounds (stack 0)) (body (return 0)))'
    bad_build 8
    program '(fn main (params) u64 (bounds (steps 0)) (body (return 0)))'
    bad_build 53
    program '(fn leaf (params) u64 (uses linux) (bounds (heap 4))
        (body (let m (mmap 4)) (return (len m))))
      (fn main (params) u64 (uses linux) (body (return (leaf))))'
    bad_build 52
    program '(fn main (params) u64 (uses linux) (bounds (heap 7))
      (body (for i 0 2 (body (let p (mmap 4)))) (return 0)))'
    bad_build 52

    # A committed cap still applies when another field is inferred.
    for mode in build --mode=dev --mode=release --mode=trace; do
        program '(fn leaf (params) u64 (body (return 2)))
          (fn main (params) u64 (bounds (stack 1)) (body (return (leaf))))'
        bad_build 8
        program '(fn main (params) u64 (uses linux) (body (let m (mmap 4096)) (return (len m))))'
        bad_build 52
        program '(fn main (params) u64 (uses linux) (bounds (heap 4095))
          (body (let m (mmap 4096)) (return (len m))))'
        bad_build 52
        program '(fn main (params) u64 (bounds (steps 2)) (body (return 0)))'
        bad_build 53
        program '(fn leaf (params) u64 (body (while false (body)) (return 0)))
          (fn main (params) u64 (bounds (steps 64)) (body (return (leaf))))'
        bad_build 51
        program '(fn main (params) u64 (body (while false (body)) (return 0)))'
        "$cc" "$mode" --honest "$d/input" -o "$d/free"
        verify_both 0 "$d/free"
        checks=$((checks+2))
    done
    program '(fn main (params) u64 (uses linux) (bounds (heap 4096))
      (body (let m (mmap 4096)) (return (len m))))'
    "$cc" build --honest "$d/input" -o "$d/good"
    verify_both 0 "$d/good"
    checks=$((checks+2))
done

# Compile every standard module with real caller contexts. The CT checker
# must infer public counters from CT callers; an unused export alone is
# not such evidence. Include future non-CT modules in the ordinary group.
closure() {
    for mode in build --mode=dev; do
        rm -f "$d/closed"
        "$blade" "$mode" --honest "$@" -o "$d/closed"
        verify_both 0 "$d/closed"
        checks=$((checks+2))
    done
}
set -- src/std/ct.blade src/std/sha256.blade src/std/hmac.blade src/std/hkdf.blade \
    src/std/blake2s.blade src/std/sha512.blade src/std/chacha20.blade src/std/x25519.blade \
    src/std/ed25519.blade src/std/aead_stream.blade src/std/noise.blade src/std/token.blade \
    src/std/encoding.blade
closure "$@" test/blade/ct_verify_crypto.blade
closure src/std/ct.blade src/std/sha256.blade src/std/hmac.blade src/std/sha512.blade \
    src/std/kdf.blade test/blade/ct_verify_kdf.blade
ct=" $* src/std/kdf.blade "
set --
for file in src/std/*.blade; do
    case $ct in *" $file "*) ;; *) set -- "$@" "$file" ;; esac
done
closure "$@" test/blade/nonfunc/entry.blade
printf 'honest_checks=%s\n' "$checks"
