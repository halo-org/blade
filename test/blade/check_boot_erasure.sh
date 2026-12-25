#!/bin/sh
# Compare images within each backend. Across backends, compare exact stdout
# and exit status against independent answers, including embedded NULs.
set -efu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
[ -x "$bin/blade_rel" ] || ./bootstrap.sh "$bin"
umask 077
d=$(mktemp -d "$bin/erasure.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
fixture=test/blade/boot_erasure_parity.blade
vm=$bin/lisp0
project=test/blade/lisp0_check.lisp
images=0 runs=0 controls=0
fail() { printf 'boot erasure (%s): %s\n' "$tier" "$*" >&2; exit 1; }
compile() {
    case $tier in
        boot) "$vm" boot/boot.lisp "$1" -o "$2"; chmod +x "$2" ;;
        dev) "$bin/blade1" --mode=dev "$1" -o "$2" ;;
        release) "$bin/blade_rel" --mode=release "$1" -o "$2" ;;
    esac
}
same() {
    cmp "$1" "$2" || fail "image changed: $3"
    images=$((images+1))
}
run() {
    expected=$1 want=$2 status=0
    shift 2
    "$@" >"$d/actual" 2>"$d/err" || status=$?
    [ "$status" -eq "$expected" ] || fail "$*: status $status, expected $expected"
    [ ! -s "$d/err" ] || fail "$*: unexpected stderr"
    cmp "$want" "$d/actual" || fail "$*: stdout mismatch"
    runs=$((runs+1))
}
: >"$d/empty"
for suffix in 7 251; do
    printf '(proof) (assert false)\n\377\000\001\003\006\012\017' >"$d/want$suffix"
done
printf '\007' >>"$d/want7"
printf '\373' >>"$d/want251"
exercise() {
    run 42 "$d/want7" "$1"
    run 43 "$d/want251" "$1" extra
}

# The projection removes whole S1 subtrees, never text inside strings.
# Assert and by here are proof steps. Body statements are tested below.
"$bin/blade_rel" fmt "$fixture" >"$d/formatted"
cmp "$fixture" "$d/formatted"
"$bin/blade_rel" audit "$fixture" >"$d/audit"
grep -Fq 'trust BootParity BootParity.stdout BootParity.input' "$d/audit"
heads='proof spec meta inv invariant decreases assert by'
for head in $heads; do
    "$vm" "$project" omit "$head" "$fixture" >"$d/$head.blade"
done
"$vm" "$project" erase "$fixture" >"$d/all.blade"

# Exercise the explicit boot spelling (tag Enum Variant value) and
# (Variant value) in Direct. Both must carry the entire u64 payload.
payload() {
    cat <<EOF
(module Defaults (export main) (import)
  (enum Choice u8 (Skip 3) (Take 251 u64))
  (fn identity (params (x u64)) u64 $1
    (bounds (stack 64) $2 (steps 32))
    (spec $3 (ensures (== result x))) (body (return x)))
  (fn choose (params (x u64)) Choice
    (bounds (stack 256) (steps 128))
    (body (when (== x 1) (body (return $skip))) (return $take)))
  (fn main (params) u64 (uses linux) (bounds (stack 1024) (steps 512))
    (body (let v (choose (argc)))
      (when (is v Skip) (body (return 17)))
      (let n (identity (payload v Take)))
      (return (+ (>> n 56) (& n 255))))))
EOF
}
body_case() {
    printf '(module Guard (export main) (import) (fn main (params) u64 (uses linux) (bounds (stack 256) (steps 64)) (body %s (return %s))))\n' "$1" "$2"
}
body_case '' 23 >"$d/plain"
body_case '' 24 >"$d/code"
body_case '(assert (== (argc) 1))' 23 >"$d/guard"
body_case '(by simp)' 23 >"$d/evidence"
for tier in boot dev release; do
    compile "$fixture" "$d/annotated"
    exercise "$d/annotated"
    for head in $heads all; do
        compile "$d/$head.blade" "$d/stripped"
        same "$d/annotated" "$d/stripped" "$head"
        exercise "$d/stripped"
    done

    skip='(Skip)' take='(Take 0x2a00000000000003)'
    if [ "$tier" = boot ]; then
        skip='(tag Choice Skip)' take='(tag Choice Take 0x2a00000000000003)'
    fi
    payload '' '' '' >"$d/compact"
    payload '(uses)' '(heap 0)' '(requires true)' >"$d/explicit"
    for defaults in compact explicit; do
        compile "$d/$defaults" "$d/$defaults.elf"
        run 17 "$d/empty" "$d/$defaults.elf"
        run 45 "$d/empty" "$d/$defaults.elf" extra
    done
    same "$d/compact.elf" "$d/explicit.elf" defaults

    # A runtime edit must survive. Boot ignores body evidence, whereas
    # Direct emits assert guards and rejects unsupported body-level by.
    for name in plain code guard; do compile "$d/$name" "$d/$name.elf"; done
    if cmp -s "$d/plain.elf" "$d/code.elf"; then fail 'runtime edit erased'; fi
    controls=$((controls+1))
    run 23 "$d/empty" "$d/plain.elf"
    run 24 "$d/empty" "$d/code.elf"
    run 23 "$d/empty" "$d/guard.elf"
    rm -f "$d/by.elf"
    if [ "$tier" = boot ]; then
        compile "$d/evidence" "$d/by.elf"
        same "$d/plain.elf" "$d/guard.elf" assert
        same "$d/plain.elf" "$d/by.elf" by
        run 23 "$d/empty" "$d/guard.elf" extra
        run 23 "$d/empty" "$d/by.elf"
    else
        run 255 "$d/empty" "$d/guard.elf" extra
        status=0
        compile "$d/evidence" "$d/by.elf" 2>"$d/err" || status=$?
        [ "$status" -eq 40 ] && [ ! -e "$d/by.elf" ] || fail "body by returned $status"
        grep -Fq 'Core check failed: by' "$d/err"
        controls=$((controls+1))
    fi
done
printf 'erased_images=%d erasure_runs=%d erasure_controls=%d\n' "$images" "$runs" "$controls"
