#!/bin/sh
# No arguments: cold bootstrap. Pass an existing bootstrap directory to reuse it.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/.." ;; *) cd .. ;; esac
tmp=
trap 'rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM
tmp=$(mktemp -d)
D=${1:-$tmp/build}
if [ "$#" -eq 0 ]; then ./bootstrap.sh "$D"; fi
blade=$D/blade_rel
cmp "$D/blade1" "$D/blade2"
cmp "$blade" "$D/blade_rel2"

controls=0
reject() {
    status=$1 rc=0
    shift
    if [ "$1" = gate ]; then
        shift; set -- ./check.sh --built "$D" "$@"
    else
        set -- "$blade" "$@"
    fi
    "$@" >"$tmp/out" 2>"$tmp/error" || rc=$?
    if [ "$rc" != "$status" ] || [ -s "$tmp/out" ]; then
        printf 'expected rc=%d, no output; got rc=%d for %s\n' "$status" "$rc" "$*" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

# The legacy certificate path cannot erase a handler.
"$blade" build --nonfunc --invariants test/blade/effects_abort.blade -o "$tmp/abort"
"$D/blade1" verify "$tmp/abort"
"$tmp/abort"
reject 4 dev test/blade/effects_abort.blade "$tmp/unsupported" "$tmp/cert"
[ ! -e "$tmp/unsupported" ]
[ ! -e "$tmp/cert" ]

"$blade" audit --strict test/blade/effects_contract.blade >"$tmp/ops"
grep -Fq 'Proof.Step.advance handlers=1 calls=1 normal_exits=1' "$tmp/ops"

# A failed target build must not replace an existing checked artifact.
for target in arm64 wasm32; do
    "$blade" build "--target=$target" test/blade/effects_portable.blade -o "$tmp/good"
    cp "$tmp/good" "$tmp/published"
    reject 4 build "--target=$target" test/blade/effects_abort.blade -o "$tmp/published"
    grep -Fq 'effects require a single freestanding module' "$tmp/error"
    cmp "$tmp/good" "$tmp/published"
done

# Collect regular sources in C-locale order, without following directory
# symlinks or relying on globstar. Keep whitespace inside each path.
sources() {
    for path in "$1"/*; do
        if [ -d "$path" ]; then
            if [ ! -L "$path" ]; then sources "$path"; fi
        elif [ -f "$path" ]; then
            case $path in *.blade) printf '%s\n' "$path";; esac
        fi
    done
}
for tree in src bench/blade grammar/examples examples test; do sources "$tree"; done >"$tmp/paths"
: >"$tmp/core"
set --
fixtures=0 vectors=0
# Some fixtures deliberately lack export contracts. All sources must
# still round-trip byte for byte through both native compiler stages.
while IFS= read -r file; do
    "$blade" fmt "$file" >"$tmp/fmt"
    cmp "$file" "$tmp/fmt"
    "$D/blade1" fmt "$file" >"$tmp/dev"
    cmp "$tmp/dev" "$tmp/fmt"
    case $file in
        test/*) fixtures=$((fixtures+1)) ;;
        *)
            set -- "$@" "$file"
            case $file in
                examples/status_app/*) ./test/blade/check_status_app.sh --cli "$blade" audit "$file" "$tmp/status" >"$tmp/view" ;;
                examples/effects_demo/*) ./test/blade/check_effects_demo.sh --cli "$blade" audit "$file" "$tmp/colors" >"$tmp/view" ;;
                src/std/entry/*|src/std/host_linux.blade|src/std/host_mem.blade|examples/b2sum.blade|examples/fizzbuzz.blade|examples/hexdump.blade|examples/nl.blade|examples/sha256sum.blade|examples/wc.blade|examples/portable/host.blade) ./test/blade/check_host.sh --cli "$blade" audit "$file" "$tmp/host" >"$tmp/view" ;;
                src/std/cbor.blade|src/std/json.blade)
                    "$blade" audit "$file" src/std/utf8.blade >"$tmp/view" ;;
                src/std/config.blade)
                    "$blade" audit "$file" src/std/io.blade src/std/utf8.blade >"$tmp/view" ;;
                examples/html_template/gen_core.blade)
                    "$blade" audit "$file" src/std/sexpr.blade src/std/html.blade >"$tmp/view" ;;
                examples/html_template/page.blade)
                    "$blade" audit "$file" src/std/html.blade >"$tmp/view" ;;
                examples/sans_io/replay.blade)
                    "$blade" audit "$file" examples/sans_io/rpc.blade >"$tmp/view" ;;
                *) "$blade" audit "$file" >"$tmp/view" ;;
            esac
            grep -q '^module ' "$tmp/view"
            grep -q '^trust ' "$tmp/view" ;;
    esac
    case $file in
        test/blade/loop_check.blade|bench/blade/simd_dot.blade|bench/blade/lib/load8.blade|bench/blade/lib/splat8.blade|grammar/examples/sha256.blade)
            reject 4 check "$file"
            reject 4 core "$file"
            vectors=$((vectors+1)) ;;
        *) printf '%s\n' "$file" >>"$tmp/core" ;;
    esac
done <"$tmp/paths"
[ "$#" -ge 58 ]; [ "$fixtures" -ge 39 ]; [ "$vectors" -eq 5 ]
batch() {
    sub=$1; shift
    # Pure modules require resolved imports. Keep the library and the
    # replay program together, apart from unrelated entry points.
    if [ "$sub" = check ]; then "$blade" check src/std/*.blade examples/sans_io/*.blade examples/unikernel/image.blade \
        examples/html_template/gen_core.blade examples/html_template/page.blade; fi
    while IFS= read -r file; do
        case $sub:$file in
            check:examples/status_app/*) ./test/blade/check_status_app.sh --cli "$blade" check "$file" "$tmp/status"; continue ;;
            check:examples/effects_demo/*) ./test/blade/check_effects_demo.sh --cli "$blade" check "$file" "$tmp/colors"; continue ;;
            check:src/std/entry/*|check:test/blade/std_host*.blade|check:examples/b2sum.blade|check:examples/fizzbuzz.blade|check:examples/hexdump.blade|check:examples/nl.blade|check:examples/sha256sum.blade|check:examples/wc.blade|check:examples/portable/host.blade) ./test/blade/check_host.sh --cli "$blade" check "$file" "$tmp/host"; continue ;;
            check:src/std/*|check:examples/sans_io/*|check:examples/unikernel/image.blade|\
                check:examples/html_template/gen_core.blade|check:examples/html_template/page.blade) continue ;;
            check:test/blade/effects_wire.blade)
                "$blade" check "$file" test/blade/effects_app.blade test/blade/effects_services.blade
                continue ;;
            check:test/blade/effects_probe.blade)
                "$blade" check "$file" test/blade/effects_io.blade test/blade/effects_services.blade
                continue ;;
            check:test/blade/effects_app.blade|check:test/blade/effects_io.blade)
                "$blade" check "$file" test/blade/effects_services.blade
                continue ;;
            check:test/blade/effects_*.blade) "$blade" check "$file"; continue ;;
        esac
        set -- "$@" "$file"
        if [ "$#" = 60 ]; then "$blade" "$sub" "$@"; set --; fi
    done <"$tmp/core"
    if [ "$#" -gt 0 ]; then "$blade" "$sub" "$@"; fi
}
batch check
batch core
# Audit closed source groups separately so total tracked files can exceed 64.
audit_all() {
    tool=$1; out=$2; shift 2
    : >"$out"
    for prefix in 'src/compiler' 'library' 'examples' 'bench/*' 'grammar/*'; do
        : >"$tmp/group"
        for f do
            case $prefix:$f in
                'src/compiler':src/std/*) ;;
                'src/compiler':src/*) printf '%s\n' "$f" >>"$tmp/group" ;;
                examples:examples/status_app/*) ./test/blade/check_status_app.sh --cli "$tool" audit "$f" "$tmp/status" >>"$out" ;;
                examples:examples/effects_demo/*) ./test/blade/check_effects_demo.sh --cli "$tool" audit "$f" "$tmp/colors" >>"$out" ;;
                library:src/std/entry/*|examples:examples/b2sum.blade|examples:examples/fizzbuzz.blade|examples:examples/hexdump.blade|examples:examples/nl.blade|examples:examples/sha256sum.blade|examples:examples/wc.blade|examples:examples/portable/host.blade) ./test/blade/check_host.sh --cli "$tool" audit "$f" "$tmp/host" >>"$out" ;;
                'library':src/std/*|'library':examples/sans_io/*|'library':examples/unikernel/image.blade|\
                'library':examples/html_template/gen_core.blade|'library':examples/html_template/page.blade) printf '%s\n' "$f" >>"$tmp/group" ;;
                'examples':examples/sans_io/*|'examples':examples/unikernel/image.blade|\
                'examples':examples/html_template/gen_core.blade|'examples':examples/html_template/page.blade) ;;
                examples:examples/*|'bench/*':bench/*|'grammar/*':grammar/*) printf '%s\n' "$f" >>"$tmp/group" ;;
            esac
        done
        if [ -s "$tmp/group" ]; then
            (
                set --
                while IFS= read -r gf; do set -- "$@" "$gf"; done <"$tmp/group"
                "$tool" audit "$@"
            ) >>"$out"
        fi
    done
}
audit_all "$blade" "$tmp/all" "$@"
audit_all "$D/blade1" "$tmp/dev" "$@"
cmp "$tmp/all" "$tmp/dev"
for tag in module trust; do
    lines=$(grep -c "^$tag " "$tmp/all")
    [ "$lines" = "$#" ]
done
if grep -Eq '[(](body|proof|field) |[(]tag [A-Za-z_][A-Za-z0-9_]* [A-Za-z_][A-Za-z0-9_]*[)]|[(](meta ct false|heap 0|requires true|uses)[)]' "$tmp/all"; then
    echo 'unprojected audit form' >&2
    exit 1
else
    [ "$?" -eq 1 ]
fi
# Dotted field names, enum tags and compact headers need not depend
# on a library carrying a particular specification.
cat >"$tmp/names" <<'BLADE'
(module Names (export run) (import)
  (fn run (params (a Arena)) Result (bounds (stack 32) (steps 16))
    (spec (ensures (if-ok (field a used) (tag Result Ok))))
    (body (return a))))
BLADE
"$blade" audit "$tmp/names" >"$tmp/names-view"
grep -Fq '(if-ok a.used Result.Ok)' "$tmp/names-view"
grep -Eq '^trust Main .*Arena[.]mmap' "$tmp/all"
count=$(($# + fixtures))
printf 'native_files=%d core_files=%d full_s1_only=%d audit_files=%d\n' \
    "$count" "$((count - vectors))" "$vectors" "$#"
printf 'compact (lines words bytes): '; wc -lwc <"$tmp/all"

# Closed developer sets reject unknown imports and noncanonical bytes.
./check.sh --built "$D" >"$tmp/public" 2>"$tmp/summary"
grep -Eq '^proved_clauses=[1-9][0-9]* unproved_clauses=0 unproved_export_clauses=0 ' "$tmp/summary"
grep -Eq '^trust Main .*Arena[.]mmap' "$tmp/public"
./check.sh --built "$D" --full --external std --external vec grammar/examples >"$tmp/view"
grep -Fq 'trust Elf64 Elf64.put8' "$tmp/view"
reject 1 gate --full --external std grammar/examples
reject 1 gate src/lex.blade src/lex.blade
# Exercise recursive discovery with whitespace, a symlink loop and an
# empty subtree. The canonical bytes must not depend on path spelling.
mkdir -p "$tmp/source set/nested dir"
reject 1 gate "$tmp/source set"
cp grammar/examples/kernel.blade "$tmp/source set/nested dir/one file.blade"
ln -s .. "$tmp/source set/nested dir/cycle"
./check.sh --built "$D" "$tmp/source set" >"$tmp/recursive"
"$blade" audit grammar/examples/kernel.blade >"$tmp/single"
cmp "$tmp/single" "$tmp/recursive"

# Actual Direct preflight, including cross-module calls. Status and strict
# report the same clauses, but only strict rejects unproved public claims.
reject 1 audit --status
reject 1 audit --strict
report() {
    expected=$1
    shift
    "$D/blade1" audit --status "$@" >"$tmp/dev"
    "$blade" audit --status "$@" >"$tmp/status"
    cmp "$tmp/dev" "$tmp/status"
    rc=0
    "$blade" audit --strict "$@" >"$tmp/strict" || rc=$?
    [ "$rc" = "$expected" ]
    cmp "$tmp/status" "$tmp/strict"
    if [ "$expected" != 0 ]; then controls=$((controls + 1)); fi
}
line() { grep -Fxq "$1" "$tmp/status"; }
checked=test/multimodule/checked.blade
report 0 test/blade/audit_proved.blade "$checked"
line '  ensures [proved] (== result 9)'
line '  ensures [proved] (<= result (len a))'
line '  invariant [proved] (<= i n)'
line '  requires [proved] (and (> x 0) (< x 42))'
line '  requires [proved] (< i (len s))'
line '  bounds [unproved] (stack 64)'
line '  bounds [unproved] (heap 0)'
line '  bounds [unproved] (steps 64)'
line 'proved_clauses=10 unproved_clauses=0 unproved_export_clauses=0 unproved_bounds=12'
# Refining parameters at definition time is not proof at a call site.
report 6 "$checked"
line '  requires [unproved] (and (> x 0) (< x 42))'
line '  requires [unproved] (< i (len s))'
line 'proved_clauses=4 unproved_clauses=2 unproved_export_clauses=2 unproved_bounds=6'
# A proved byte count advances the caller's cursor to the last valid
# offset. Moving that last write by one byte must fail both audits.
offsets=test/blade/audit_offsets.blade
report 0 "$offsets"
line '  requires [proved] (<= offset 12)'
line '  ensures [proved] (<= (+ offset result) (len out))'
line '  invariant [proved] (== pos (* j 4))'
line 'proved_clauses=8 unproved_clauses=0 unproved_export_clauses=0 unproved_bounds=4'
for mode in dev release; do
    "$blade" --mode="$mode" --nonfunc "$offsets" -o "$tmp/store"
    rc=0
    "$tmp/store" || rc=$?
    [ "$rc" -eq 16 ]
done
cat >"$tmp/past" <<'BLADE'
(module BadOffset (export) (import AuditBlocks)
  (fn past (params) u64 (bounds (stack 512) (steps 1024))
    (body (var bytes (array u8 16)) (return (store bytes 13 0)))))
BLADE
reject 6 audit --status "$offsets" "$tmp/past"
reject 6 audit --strict "$offsets" "$tmp/past"
grep -Fq 'Unproved VC: requires past:' "$tmp/error"
# A closed-loop bound is not evidence of the functional specification.
report 0 src/std/chacha20.blade
line '  invariant [proved] (<= (+ 13 i) (len input))'
line '  invariant [proved] (<= (+ 16 (* 4 i)) 32)'
# Reinsert unverified claims as negative fixtures, never source contracts.
cat >"$tmp/queue" <<'BLADE'
(module Queue (export init) (import)
  (fn init (params (r (mut-slice u64))) unit (uses (write r))
    (bounds (stack 48) (steps 32))
    (spec (requires (== (len r) 66)) (ensures (ring_valid r)))
    (body (put r 0 0) (return unit))))
BLADE
cat >"$tmp/client" <<'BLADE'
(module Client (export) (import Queue)
  (fn make (params) unit (bounds (stack 1024) (steps 64))
    (body (var r (array u64 66)) (call init r) (return unit))))
BLADE
report 6 "$tmp/queue"
line '  requires [unproved] (== (len r) 66)'
report 6 "$tmp/queue" "$tmp/client"
line '  requires [proved] (== (len r) 66)'
line '  ensures [unproved] (ring_valid r)'
report 0 src/std/ring.blade
report 6 src/std/linux.blade src/std/ct.blade src/std/sha256.blade src/std/slab.blade     src/std/ring.blade src/std/sort.blade test/blade/std_test.blade
line '  requires [unproved] (linux-process)'
# Mixed clauses, one missed call or return, and an abstract loop.
report 6 test/blade/audit_partial.blade
line '  inv [unproved] (<= self.used 32)'
line '  ensures [unproved] (sorted a)'
line '  ensures [unproved] (permutation (old a) a)'
line '  requires [unproved] (valid-writer w)'
line '  ensures [proved] (== result 9)'
line '  ensures [unproved] (and (<= result 9) (published w))'
line '  requires [unproved] (<= x 9)'
line '  ensures [unproved] (== result 9)'
line '  invariant [proved] (<= i n)'
line 'proved_clauses=3 unproved_clauses=9 unproved_export_clauses=9 unproved_bounds=8'
report 0 src/cache.blade
line '  requires [proved] (== (len out) 32)'
reject 6 audit --honest "$tmp/queue" "$tmp/client"
# A symbolic endpoint is captured once. The source invariant still names
# the live local, so writes and escapes rule out the cursor proof.
cursor() {
    cat >"$tmp/cursor" <<BLADE
(module Counter (export) (import)
  (fn probe (params (n u64) (other u64)) u64 (bounds (stack 512) (steps 100000))
    (body $4
      (for i 0 n (invariant $2) (body $3))
      (return 0))))
BLADE
    report 0 "$tmp/cursor"
    line "  invariant [$1] $2"
    if [ "$1" = unproved ]; then controls=$((controls + 1)); fi
}
cursor proved '(<= i n)' '(when (< i other) (body (set! other i)))' ''
for action in '(set! n 0)' '(set! i n)' '(let p (ref i))' '(let p (ref n))' \
    '(when (< i other) (body (set! n i)))' '(let i other)' '(let n other)'; do
    cursor unproved '(<= i n)' "$action" ''
done
cursor unproved '(<= i n)' '(let x i)' '(let p (ref n))'
cursor unproved '(< i n)' '(let x i)' ''
cursor unproved '(<= i other)' '(let x i)' ''
cursor unproved '(and (<= i n) (opaque i))' '(let x i)' ''

# A later escape may reach the same loop on the next outer iteration.
cat >"$tmp/nested" <<'BLADE'
(module Nested (export) (import)
  (fn probe (params (n u64) (other u64)) u64 (bounds (stack 512) (steps 100000))
    (body
      (var p (ref u64) (ref other))
      (for k 0 42 (body
        (for i 0 n (invariant (<= i n)) (body (let x p)))
        (set! p (ref n))))
      (return 0))))
BLADE
report 0 "$tmp/nested"
line '  invariant [unproved] (<= i n)'
controls=$((controls + 1))

# Even with an opaque sibling, both bounds must hold at every return.
# Reject an overflowing ground expression rather than using its wrap.
width() {
    cat >"$tmp/width" <<BLADE
(module Range (export probe) (import)
  (fn probe (params (n u64)) u64 (bounds (stack 512) (steps 100000))
    (spec (ensures (>= result 1) (<= result 20) (opaque result)))
    (body
      (for width 1 20 (invariant (<= width 20))
        (body (when (< n width) (body (return $1)))))
      (return $2))))
BLADE
}
width width 20
report 6 "$tmp/width"
line '  invariant [proved] (<= width 20)'
line '  ensures [proved] (>= result 1)'
line '  ensures [proved] (<= result 20)'
line '  ensures [unproved] (opaque result)'
for value in n '(+ width n)'; do
    width "$value" 20
    report 6 "$tmp/width"
    line '  ensures [unproved] (>= result 1)'
    line '  ensures [unproved] (<= result 20)'
done
width width 21
reject 6 audit --status "$tmp/width"
reject 6 audit --strict "$tmp/width"
grep -Fq 'Unproved VC: ensures probe:' "$tmp/error"
width '(+ 0xffffffffffffffff 1)' 20
reject 6 audit --status "$tmp/width"
reject 6 audit --strict "$tmp/width"
grep -Fq 'Unproved VC: arithmetic ' "$tmp/error"
# Struct invariants alone affect strict, but private claims do not.
probe="$tmp/contract"
printf '%s\n' '(module State (export S) (import) (struct S (layout 8 8) (inv (<= self.n 8)) (n u64 0)))' >"$probe"
report 6 "$probe"
line 'proved_clauses=0 unproved_clauses=1 unproved_export_clauses=1 unproved_bounds=0'
printf '%s\n' '(module Private (export) (import) (fn hidden (params) u64 (bounds (stack 32) (steps 16)) (spec (ensures (opaque result))) (body (return 1))))' >"$probe"
report 0 "$probe"
line 'private fn Private.hidden'
line '  ensures [unproved] (opaque result)'
# A failed VC remains fatal even when the clause has a supported form.
printf '%s\n' '(module Wrong (export main) (import) (fn main (params) u64 (bounds (stack 32) (steps 16)) (spec (ensures (== result 9))) (body (return 8))))' >"$probe"
"$blade" audit "$probe" >"$tmp/plain"
reject 6 audit --status "$probe"
reject 6 audit --strict "$probe"

# Private axioms, cyclic imports and references from a proof-only slot.
a=$tmp/a.blade
b=$tmp/b.blade
c=$tmp/c.blade
printf '%s\n' '(module Device (export) (import App) (axiom io (reliable channel)))' >"$a"
printf '%s\n' '(module Mid (export) (import Device) (axiom ok (depends Device.io)))' >"$b"
head='(module App (export run) (import Mid) (fn run (params (x u64)) u64 (meta ct false) (uses) (bounds (stack 32) (heap 0) (steps 8))'
tail='(body (return x))))'
spec='(spec (requires true) (ensures (== result x)))'
printf '%s %s (proof (by trust Device.io)) %s\n' "$head" "$spec" "$tail" >"$c"
"$blade" check "$a" "$b" "$c"
"$blade" audit "$c" "$a" "$b" >"$tmp/view"
grep -Fxq 'trust App Mid.ok Device.io' "$tmp/view"
grep -Fxq '(fn run (params (x u64)) u64 (bounds (stack 32) (steps 8)) (spec (ensures (== result x))))' "$tmp/view"
"$blade" fmt "$c" >"$tmp/fmt"
"$blade" fmt "$tmp/fmt" >"$tmp/again"
cmp "$tmp/fmt" "$tmp/again"
# Even syntactically valid whitespace changes are not canonical.
formatted=$(cat "$tmp/fmt")
printf '%s' "$formatted" >"$tmp/changed"
reject 1 gate --external Mid "$tmp/changed"
printf '%s\n ' "$formatted" >"$tmp/changed"
reject 1 gate --external Mid "$tmp/changed"
while IFS= read -r line; do printf '%s\r\n' "$line"; done <"$tmp/fmt" >"$tmp/changed"
reject 1 gate --external Mid "$tmp/changed"
for prefix in '; prose' '// prose' '/* prose */'; do
    printf '%s\n%s\n' "$prefix" "$formatted" >"$tmp/bad"
    reject 3 fmt "$tmp/bad"
done
# Omitting defaults must preserve the audit and must not skip post checks.
compact='(module App (export run) (import Mid) (fn run (params (x u64)) u64 (bounds (stack 32) (steps 8))'
printf '%s (spec (ensures (== result x))) (proof (by trust Device.io)) %s\n' "$compact" "$tail" >"$c"
"$blade" audit "$c" "$a" "$b" >"$tmp/compact"
cmp "$tmp/view" "$tmp/compact"
printf '%s (spec (ensures true)) %s\n' "$compact" "$tail" >"$c"
reject 4 audit "$a" "$b" "$c"
printf '%s\n' '(module Bad (export S) (import) (struct S (layout 8 8) (inv (< self.missing 3)) (x u64 0)))' >"$c"
reject 4 audit "$c"
# An omitted precondition means true, not permission to assume the post.
compact='(module C (export main) (import) (fn main (params) u64 (bounds (stack 64) (steps 64))'
printf '%s %s\n' "$compact" '(spec (ensures (== result 2))) (body (return 1))))' >"$c"
reject 6 --mode=release "$c" -o "$tmp/impossible"
[ ! -e "$tmp/impossible" ]
# Move the module close after an otherwise well-formed, canonical late axiom.
printf '%s\n' "${formatted%?}" >"$tmp/late"
printf '\n  (axiom hidden true))\n' >>"$tmp/late"
reject 3 check "$tmp/late"
reject 3 audit "$a" "$tmp/late"
reject 3 fmt "$tmp/late"
reject 1 fmt "$a" "$b"
reject 1 check
reject 3 check "$tmp/missing"
printf '%s\n' '(module Oops (export) (import) (type X u8)) ; comment' >"$tmp/bad"
reject 3 check "$a" "$tmp/bad"
reject 3 fmt "$tmp/bad"
reject 3 audit "$a" "$tmp/bad"
for post in true false '(== result result)' '(== (field x a) (field x a))' \
            '(or ok (not ok))' '(implies false (> result x))' '(<= 2 3)' \
            '(and true true)' '(not false)' '(or ok true)' '(== 1 0x1)'; do
    printf '%s (spec (requires true) (ensures %s)) %s\n' "$head" "$post" "$tail" >"$c"
    reject 4 audit "$a" "$b" "$c"
done
printf '%s %s
' "$head" "$tail" >"$c"
"$blade" audit "$a" "$b" "$c" >"$tmp/view"
for clause in '(spec (ensures (== 1 1)))' "$spec (proof (by axiom.ghost))" '(spec (requires false) (ensures (== result x)))' \
              "$spec (proof (by trust ghost))" "$spec (proof (by admit))"; do
    printf '%s %s %s\n' "$head" "$clause" "$tail" >"$c"
    reject 4 audit "$a" "$b" "$c"
done
printf '%s\n' '(module Bad (export missing) (import) (type A u64))' >"$c"
reject 4 audit "$c"
printf '%s\n' '(module Bad (export) (import) (axiom a (depends typo)))' >"$c"
reject 4 audit "$c"
printf '%s\n' '(module Bad (export) (import) (axiom a true) (axiom a true))' >"$c"
reject 4 audit "$c"
printf '%s (spec (requires true) (ensures (matches result "%03000d"))) %s\n' "$head" 1 "$tail" >"$c"
reject 4 audit "$c"
printf '%s\n' '(module Private (export) (import) (fn helper (params) u64 (uses) (bounds (stack 8) (heap 0) (steps 8)) (body (return 9))))' >"$c"
"$blade" audit "$c" >"$tmp/view"
printf 'module Private\ntrust Private\n' >"$tmp/private.expected"
cmp "$tmp/view" "$tmp/private.expected"
# No implicit exemption for a tiny body or an explicit waiver.
printf '%s %s\n' "${head%%ct false*}audit-waiver \"reason\"${head#*ct false}" "$tail" >"$c"
reject 4 audit "$c"
printf '%s %s %s\n' "${head%%(uses)*}(uses (trust ghost))${head#*(uses)}" "$spec" "$tail" >"$c"
reject 4 audit "$c"
large=
i=0; while [ "$i" -lt 80 ]; do large="$large (> result x)"; i=$((i+1)); done
printf '%s (spec (requires true) (ensures%s)) %s\n' "$head" "$large" "$tail" >"$c"
reject 4 audit "$c"
# One canonical comparison per file and one status/output test per rejection.
printf 'cli checks=%d controls=%d\n' "$count" "$controls"
