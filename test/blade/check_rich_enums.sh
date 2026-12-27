#!/bin/sh
# Run the same protocol and byte-level ABI probes in all native tiers.
set -f
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
set -- test/blade/rich_enums.blade test/blade/rich_protocol.blade
./check.sh --built "$bin" "$@" >/dev/null
runs=0 audits=0 controls=0
fail() { printf 'rich enums (%s): %s\n' "$tier" "$*" >&2; exit 1; }
compile() {
    clear_output "$d/image"
    case $tier in
        boot) "$bin/lisp0" boot/boot.lisp "$@" -o "$d/image" ;;
        dev) "$bin/blade1" --mode=dev "$@" -o "$d/image" ;;
        release) "$bin/blade_rel" --mode=release "$@" -o "$d/image" ;;
        audited) "$bin/blade_rel" build "$@" -o "$d/image" ;;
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
    compile "$@"
    if [ "$tier" = boot ]; then
        chmod +x "$d/image"
    else
        verify_both 0 "$d/image"
        audits=$((audits+2))
    fi
    run 0
    run 255 wrong-tag
done

# Scalar tags should cost exactly the corresponding small literals. A local
# record and an exact dotted declaration still take precedence over tags.
plain_tags() {
    cat <<EOF
(module Use (export main) (import Tags)
  (struct Box (Add u8))
  (const Op.Named u8 7)
  (fn classify (params (x u8)) u64 (bounds (stack 128) (steps 128))
    (body (when (== x $1) (body (return 1)))
          (when (== x $2) (body (return 8)))
          (when (== x $3) (body (return 16))) (return x)))
  (fn shadow (params) u64 (bounds (stack 256) (steps 512))
    (body (let Op (Box 10)) (return (classify Op.Add))))
  (fn main (params) u64 (bounds (stack 512) (steps 2048))
    (body (var xs (array u8 6)) (put xs $2 $3)
          (let tail (window xs $2 $2))
          (when (or (!= (len tail) 3) (!= (at tail $1) 127)) (body (return 1)))
          (return (+ (classify $1) (classify $2) (classify $3) (shadow) (classify Op.Named))))))
EOF
}
plain_tags Op.Zero Op.Add Op.Max >"$d/tagged"
plain_tags 0 3 127 >"$d/literals"
cat >"$d/narrow" <<'EOF'
(module Narrow (export main) (import Tags)
  (fn main (params) u64 (bounds (stack 128) (steps 64))
    (body (let x (u8 1)) (return (+ x Wide.Small)))))
EOF
tags='(enum Op u8 (Zero 0) (Add 3) (Max 127) (Named 99))'
cat >"$d/public" <<EOF
(module Tags (export Op Wide Data) (import) $tags
  (enum Wide u32 (Small 3) (Big 259))
  (enum Data u8 (Small 3) (More 4 u16)))
EOF
echo "(module Tags (export) (import) $tags)" >"$d/private"
for tier in boot dev release audited; do
    compile "$d/literals" "$d/public"
    cp "$d/image" "$d/reference"
    compile "$d/tagged" "$d/public"
    cmp "$d/image" "$d/reference" || fail 'tagged code differs from literal code'
    if [ "$tier" = boot ]; then chmod +x "$d/image"; fi
    run 42
    expected=1
    if [ "$tier" != boot ]; then
        expect_status 28 compile "$d/narrow" "$d/public" >"$d/out" 2>&1 &&
            no_output "$d/image" || fail 'narrow operand accepted'
        controls=$((controls+1))
        expected=36
    fi
    expect_status "$expected" compile "$d/tagged" "$d/private" >"$d/out" 2>&1 &&
        no_output "$d/image" || fail 'private tag accepted'
    controls=$((controls+1))
done

# A loop selects tuned emission for the entire Release image.
tier=release
for arg in 3 Op.Add; do
    cat >"$d/loop" <<EOF
(module Arithmetic (export main) (import Tags)
  (fn main (params) u64 (bounds (stack 128) (steps 2048))
    (body (var x u8 0)
          (for i 0 14 (body (set! x (+ x $arg))))
          (when (== (& x $arg) $arg) (body (return 1)))
          (return x))))
EOF
    compile "$d/loop" "$d/public"
    if [ "$arg" = 3 ]; then cp "$d/image" "$d/reference"; fi
done
cmp "$d/image" "$d/reference" || fail 'loop tag differs from immediate operand'
run 42

# Resolve all actuals before binding the first parameter, also named Op.
tag_proof() {
    cat >"$d/use" <<EOF
(module Use (export main) (import Tags)
  (struct Box (Add u8))
  (const Op.Named u8 7)
  (fn accept (params (Op u8) (x u8)) u8 (bounds (stack 128) (steps 256))
    (spec (requires (== x $1)) (ensures (== result x))) (body (return x)))
  (fn main (params) u64 (bounds (stack 256) (steps 512))
    (spec (ensures (== result $1))) (body $3 (return (accept 9 $2)))))
EOF
    if [ "$4" = pass ]; then
        compile "$d/use" "$d/public"
        run "$1"
        "$bin/blade_rel" audit --strict "$d/use" "$d/public" >"$d/out"
        grep -Fq 'proved_clauses=3 unproved_clauses=0' "$d/out" || fail "unproved: $2"
    else
        expect_status 6 compile "$d/use" "$d/public" >"$d/out" 2>&1 &&
            no_output "$d/image" && grep -Fq 'Unproved VC: requires main:' "$d/out" ||
            fail "expected unproved argument: $2 $3"
        controls=$((controls+1))
    fi
}
tier=audited
tag_proof 3 Op.Add '' pass
tag_proof 7 Op.Named '' pass
tag_proof 99 Op.Named '' fail
tag_proof 3 Op.Zero '' fail
tag_proof 3 Op.Add '(let Op (Box 9))' fail
tag_proof 3 Op.Add '(let Op.Add (u8 9))' fail
tag_proof 3 Wide.Small '' fail
tag_proof 3 Data.Small '' fail
tag_proof 7 '(u8 Wide.Big)' '' fail

probe() {
    printf '(module M (export main) (import) %s (fn main (params) u64 (bounds (stack 1024) (steps 256)) (body %s (return 0))))\n' \
        "$1" "$2" >"$d/bad"
}
reject() {
    probe "$3" "$4"
    for tier in boot dev release; do
        expected=$1 reason='Core check failed:'
        if [ "$tier" = boot ]; then expected=1 reason=$2; fi
        status=0
        compile "$d/bad" >"$d/out" 2>&1 || status=$?
        [ "$status" -eq "$expected" ] && no_output "$d/image" && grep -Fq "$reason" "$d/out" ||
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
        clear_output "$d/image"
        status=0
        "$bin/blade_rel" build "$tier" "$d/bad" -o "$d/image" >"$d/out" 2>&1 || status=$?
        [ "$status" -eq 6 ] && no_output "$d/image" && grep -Fq 'Unproved VC: struct invariant' "$d/out" ||
            fail "invariant not protected for $shape (status $status)"
        controls=$((controls+1))
    done
done
# Match binds typed scalar, struct, slice and fixed-array payloads across tiers.
cat >"$d/match_rich.blade" <<'EOF'
(module MatchRich
  (export main)
  (import)

  (struct Header (layout 8 4)
    (kind u32 0)
    (size u32 4))

  (enum Event u16
    (Idle 0)
    (Byte 1 u8)
    (Head 2 Header)
    (Chunk 3 (slice u8))
    (Quad 4 (array u8 4)))

  (fn score (params (e Event)) u64
    (bounds (stack 256) (steps 128))

    (body
      (match e
        (case Idle
          (body
            (return 1)))
        (case Byte b
          (body
            (return (+ (u64 b) 10))))
        (case Head h
          (body
            (return (+ (u64 h.kind) (u64 h.size)))))
        (case Chunk s
          (body
            (return (+ (len s) (u64 (at s 0))))))
        (case Quad q
          (body
            (return (+ (u64 (at q 0)) (u64 (at q 3)))))))))

  (fn main (params) u64
    (bounds (stack 512) (steps 256))

    (body
      (var total u64 0)
      (set! total (+ total (score (Idle))))
      (set! total (+ total (score (Byte 5))))
      (set! total (+ total (score (Head (Header 7 13)))))
      (set! total (+ total (score (Chunk "AB"))))
      (var arr (array u8 4))
      (put arr 0 3)
      (put arr 3 9)
      (set! total (+ total (score (Quad arr))))
      (when (== total 115)
        (body
          (return 0)))
      (return 1))))
EOF
for tier in boot dev audited release; do
    compile "$d/match_rich.blade"
    chmod +x "$d/image"
    "$d/image" || fail "rich match failed on $tier"
    runs=$((runs+1))
    if [ "$tier" = dev ] || [ "$tier" = audited ]; then
        verify_both 0 "$d/image"
        audits=$((audits+2))
    fi
done

# Narrow match payload binders must keep their declared unsigned width in proofs.
cat >"$d/bad_narrow_match.blade" <<'EOF'
(module BadNarrowMatch
  (export main)
  (import)

  (enum OptByte u8
    (None 0)
    (Some 1 u8))

  (fn bump (params) u64
    (bounds (stack 128) (steps 64))
    (spec
      (ensures (== result 256)))

    (body
      (match (Some 255)
        (case Some x
          (body
            (return (u64 (+ x 1)))))
        (case None
          (body
            (return 0))))))

  (fn main (params) u64
    (bounds (stack 256) (steps 128))

    (body
      (return (bump)))))
EOF
for flag in --mode=dev --mode=release; do
    clear_output "$d/image"
    status=0
    "$bin/blade_rel" "$flag" "$d/bad_narrow_match.blade" -o "$d/image" >"$d/out" 2>&1 || status=$?
    [ "$status" -eq 6 ] && no_output "$d/image" && grep -Fq 'Unproved VC: arithmetic' "$d/out" ||
        fail "narrow match binder overflow not rejected under $flag (status $status)"
    controls=$((controls+1))
done
printf 'enum_runs=%d enum_audits=%d enum_controls=%d\n' "$runs" "$audits" "$controls"
