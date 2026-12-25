#!/bin/sh
# Run the same protocol and byte-level ABI probes in all native tiers.
set -efu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
[ -x "$bin/blade_rel" ] || ./bootstrap.sh "$bin"
d=$(mktemp -d "$bin/rich-enums.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
set -- test/blade/rich_enums.blade test/blade/rich_protocol.blade
./check.sh --built "$bin" "$@" >/dev/null
runs=0 audits=0 controls=0
fail() { printf 'rich enums (%s): %s\n' "$tier" "$*" >&2; exit 1; }
compile() {
    case $tier in
        boot) "$bin/lisp0" boot/boot.lisp "$@" -o "$d/image" ;;
        dev) "$bin/blade1" --mode=dev "$@" -o "$d/image" ;;
        release) "$bin/blade_rel" --mode=release "$@" -o "$d/image" ;;
        strict) "$bin/blade_rel" build --nonfunc "$@" -o "$d/image" ;;
    esac
}
run() {
    expected=$1 status=0
    shift
    "$d/image" "$@" >"$d/out" 2>"$d/err" || status=$?
    [ "$status" -eq "$expected" ] && [ ! -s "$d/out" ] && [ ! -s "$d/err" ] ||
        fail "expected quiet exit $expected, got $status"
    runs=$((runs+1))
}
for tier in boot dev release strict; do
    rm -f "$d/image"
    compile "$@"
    if [ "$tier" = boot ]; then
        chmod +x "$d/image"
    else
        "$bin/blade1" verify "$d/image"
        "$bin/blade_rel" verify "$d/image"
        audits=$((audits+2))
    fi
    run 0
    run 255 wrong-tag
done

probe() {
    printf '(module M (export main) (import) %s (fn main (params) u64 (bounds (stack 1024) (steps 256)) (body %s (return 0))))\n' \
        "$1" "$2" >"$d/bad"
}
reject() {
    probe "$3" "$4"
    for tier in boot dev release; do
        expected=$1 reason='Core check failed:'
        if [ "$tier" = boot ]; then expected=1 reason=$2; fi
        rm -f "$d/image"
        status=0
        compile "$d/bad" >"$d/out" 2>&1 || status=$?
        [ "$status" -eq "$expected" ] && [ ! -e "$d/image" ] && grep -Fq "$reason" "$d/out" ||
            fail "expected $expected ($reason), got $status: $3 $4"
        controls=$((controls+1))
    done
}
option='(enum E u8 (N 0) (X 1 u8))'
reject 34 'variant arity' "$option" '(let v (X))'
reject 34 'variant arity' "$option" '(let v (N 2))'
reject 21 'variant type' "$option" '(let v (X 256))'
reject 21 'variant type' "$option" '(let v (X (u16 1)))'
reject 36 'unit variant' "$option" '(let v (payload (N) N))'
reject 36 'unbound name' "$option" '(let v (payload (X 2) (X 4)))'
reject 23 'unbound name' "$option" '(let v (is (N) Unknown))'
reject 21 'variant type' '(enum E u8 (X 1 bool))' '(let v (X 1))'
reject 21 'variant type' '(enum E u8 (X 1 f32))' '(let v (X (u32 1)))'
reject 21 'variant type' '(enum E u8 (X 1 i64))' '(let v (X 9223372036854775808))'
reject 21 'variant type' '(enum E u8 (X 1 (mut-slice u8)))' '(let v (X "ro"))'
reject 21 'variant type' '(enum E u8 (X 1 (mut-slice u8)))' '(let v (X (window "ro" 0 1)))'
reject 21 'variant type' '(enum E u8 (X 1 (slice u16)))' '(let v (X "ro"))'
reject 21 'variant type' '(enum E u8 (X 1 (array u8 2)))' '(var y (array u8 3)) (let v (X y))'
reject 21 'variant type' '(struct S (layout 4 4) (a u32 0)) (struct T (layout 4 4) (a u32 0)) (enum E u8 (X 1 S))' '(let v (X (T 4)))'
reject 21 'enum mismatch' "$option (enum F u8 (Y 2 u8))" '(var v E (Y 5))'
reject 11 'ambiguous variant' "$option (enum F u8 (X 2 u8))" '(let v (X 5))'
reject 42 'enum tag out of range' '(enum E u8 (X 256 bool))' ''
reject 42 'enum tag out of range' '(enum E u16 (X 65536 bool))' ''
reject 42 'enum tag out of range' '(enum E u32 (X 4294967296 bool))' ''
reject 42 'duplicate variant' '(enum E u8 (X 1 u8) (Y 1 u16))' ''
reject 42 'duplicate variant' '(enum E u8 (X 1 u8) (X 2 u16))' ''
reject 42 'bad enum payload' '(enum E u8 (X 1 E))' ''
reject 42 'bad enum payload' '(enum E u8 (X 1 (ref u8)))' ''
reject 42 'bad enum payload' '(enum E u8 (X 1 unit))' ''
reject 42 'unbound name' '(enum E u64 (X 1 bool))' ''
reject 17 'array size' '(enum E u8 (X 1 (array u8 0)))' ''
reject 17 'array size' '(enum E u8 (X 1 (array u8 65537)))' ''

# An unchecked zero-initialized payload must not become a proved struct.
for shape in S '(array S 2)' '(slice S)' '(mut-slice S)'; do
    probe "(struct S (layout 4 4) (inv (> self.a 0)) (a u32 0)) (enum E u8 (X 0 $shape))" \
        '(var v E) (let x (payload v X))'
    for tier in --invariants --nonfunc; do
        rm -f "$d/image"
        status=0
        "$bin/blade_rel" build "$tier" "$d/bad" -o "$d/image" >"$d/out" 2>&1 || status=$?
        [ "$status" -eq 6 ] && [ ! -e "$d/image" ] && grep -Fq 'Unproved VC: struct invariant' "$d/out" ||
            fail "invariant not protected for $shape (status $status)"
        controls=$((controls+1))
    done
done
printf 'enum_runs=%d enum_audits=%d enum_controls=%d\n' "$runs" "$audits" "$controls"
