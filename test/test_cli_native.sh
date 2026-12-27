#!/bin/sh
# No arguments: cold bootstrap. Pass an existing bootstrap directory to reuse it.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/.." ;; *) cd .. ;; esac
. ./test/blade/check_common.sh
check_workspace
tmp=$d
D=${1:-$tmp/build}
if [ "$#" -eq 0 ]; then ./bootstrap.sh "$D"; fi
blade=$D/blade_rel
cmp "$D/blade1" "$D/blade2"
cmp "$blade" "$D/blade_rel0"
cmp "$blade" "$D/blade_rel2"

controls=0
reject() {
    status=$1 rc=0
    shift
    case $1 in
        gate) shift; set -- ./check.sh --built "$D" "$@" ;;
        compare) shift; set -- "$tmp/compare" "$@" ;;
        *) set -- "$blade" "$@" ;;
    esac
    "$@" >"$tmp/out" 2>"$tmp/error" || rc=$?
    if [ "$rc" != "$status" ] || [ -s "$tmp/out" ]; then
        printf 'expected rc=%d, no output; got rc=%d for %s\n' "$status" "$rc" "$*" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

# Inspect is a syntax query. It works without the imported module, omits
# bodies and contracts, and reports each file once in argument order.
query="$tmp/query source"
cat >"$query" <<'BLADE'
(module Probe (pure) (export run) (import Missing)
  (const unused u64 7)
  (fn copy (generic T) (params (x (slice T))) T
    (uses (read x)) (bounds (stack 64) (heap 0) (steps 42))
    (spec (ensures (== result (at x 0)))) (proof (by lemma))
    (body (return (at x 0))))
  (instance run copy u64))
BLADE
cat >"$tmp/expected" <<'SEXPR'
(module Probe (pure) (export run) (import Missing) (fn copy (generic T) (params (x (slice T))) T (uses (read x)) (bounds (stack 64) (heap 0) (steps 42))) (instance run copy u64))
(module Proof (export main Step) (import) (effect Step (op advance (params (x u32)) u32)) (fn task (params (v u32)) u32 (uses Step) (bounds (stack 512) (steps 1024))) (fn main (params) u64 (bounds (stack 2048) (steps 4096))))
SEXPR
"$blade" fmt "$query" >"$tmp/canonical"
"$D/blade1" inspect "$query" test/effects/contract.blade >"$tmp/dev" 2>"$tmp/quiet"
"$blade" inspect "$tmp/canonical" test/effects/contract.blade >"$tmp/out" 2>>"$tmp/quiet"
[ ! -s "$tmp/quiet" ]
cmp "$tmp/dev" "$tmp/expected"
cmp "$tmp/out" "$tmp/expected"
[ ! -e "$query.biface" ] && [ ! -e "$query.bproof" ] || exit 1
reject 1 inspect
grep -Fq 'blade --help' "$tmp/error"
reject 1 core --manifest "$query"
grep -Fq 'error[E001]:' "$tmp/error"
reject 1 inspect --cache "$query"
reject 1 inspect "$query" -o "$tmp/unrequested"
[ ! -e "$tmp/unrequested" ]
reject 2 inspect "$query" "$tmp/missing"
printf '(module Bad' >"$tmp/bad"
reject 3 inspect "$query" "$tmp/bad"
grep -Fq "$tmp/bad" "$tmp/error"
printf ';' >"$tmp/bad"
reject 3 inspect "$query" "$tmp/bad"
expect_status 2 "$blade" inspect "$query" >/dev/full 2>"$tmp/error"
grep -Fq 'stdout' "$tmp/error"

# Semantic queries need a closed program, not just names in source text.
# Alpha.pick and Beta.pick share a spelling. Calls.run uses only Alpha,
# both as a statement and in a return, and must appear exactly once.
cat >"$tmp/alpha" <<'BLADE'
(module Alpha (export pick) (import)
  (fn pick (params (x u64)) u64 (bounds (stack 64) (steps 64))
    (spec (requires (< x 10)) (ensures (== result x)))
    (body (return x))))
BLADE
cat >"$tmp/beta" <<'BLADE'
(module Beta (export pick other) (import)
  (fn pick (params (x u64)) u64 (bounds (stack 64) (steps 64))
    (spec (ensures (== result x))) (body (return x)))
  (fn other (params) u64 (bounds (stack 128) (steps 256))
    (spec (ensures (== result 0))) (body (return (pick 0)))))
BLADE
cat >"$tmp/calls" <<'BLADE'
(module Calls (export run) (import Alpha)
  (fn run (params) u64 (bounds (stack 128) (steps 256))
    (spec (ensures (== result 1)))
    (body (call pick 0) (return (pick 1)))))
BLADE
cat >"$tmp/generic" <<'BLADE'
(module Generic (export run id) (import)
  (fn copy (generic T) (params (x T)) T
    (bounds (stack 64) (steps 32))
    (spec (ensures (== result x))) (body (return x)))
  (instance id copy u64)
  (fn run (params) u64 (bounds (stack 256) (steps 256))
    (spec (ensures (== result 0))) (body (return (id 0)))))
BLADE
cat >"$tmp/loop" <<'BLADE'
(module Cycle (export) (import)
  (fn a (params (x u64)) u64 (bounds (stack 512) (steps 512)) (body (return (b x))))
  (fn b (params (x u64)) u64 (bounds (stack 512) (steps 512)) (body (return (a x)))))
BLADE
cat >"$tmp/dupes" <<'BLADE'
(module Dupe (export a) (import) (const a u64 1) (const a u64 2))
BLADE
cat >"$tmp/choice" <<'BLADE'
(module Choice (export) (import)
  (fn choose (params (a bool)) u64 (bounds (stack 64) (steps 32))
    (body (if a (body (return 1)) (body (return 0))))))
BLADE
check_query() {
    expected=$1
    shift
    printf '%s\n' "$expected" >"$tmp/expected"
    for cc in "$D/blade1" "$blade"; do
        "$cc" "$@" >"$tmp/out" 2>"$tmp/quiet"
        [ ! -s "$tmp/quiet" ]
        cmp "$tmp/expected" "$tmp/out"
    done
}
check_query '(describe Alpha.pick export (fn pick (params (x u64)) u64 (bounds (stack 64) (steps 64)) (spec (requires (< x 10)) (ensures (== result x)))))' \
    inspect --describe Alpha.pick "$tmp/alpha"
check_query '(callers Alpha.pick Calls.run)' inspect --callers Alpha.pick "$tmp/alpha" "$tmp/calls" "$tmp/beta"
check_query '(callers Beta.pick Beta.other)' inspect --callers Beta.pick "$tmp/alpha" "$tmp/calls" "$tmp/beta"
check_query '(callers Calls.run)' inspect --callers Calls.run "$tmp/calls" "$tmp/alpha"
check_query '(callers Generic.id Generic.run)' inspect --callers Generic.id "$tmp/generic"
check_query '(describe Generic.id export (fn id (params (x u64)) u64 (bounds (stack 64) (steps 32)) (spec (ensures (== result x)))))' \
    inspect --describe Generic.id "$tmp/generic"
check_query '(effects Cycle.a (uses))' inspect --effects Cycle.a "$tmp/loop"
check_query '(callers Cycle.a Cycle.b)' inspect --callers Cycle.a "$tmp/loop"
check_query '(effects NestedExit.main (uses) (reachable NestedExit.wrap (uses Outer)) (reachable NestedExit.step (uses Inner)))' \
    inspect --effects NestedExit.main test/effects/nested.blade
check_query '(effects App.app (uses Console Clock Log) (reachable App.emit (uses Console)))' \
    inspect --effects App.app --std test/effects/app.blade test/effects/services.blade
check_query '(why-unproved App.app (not-verified open-effect) (ensures no-replayable-proof (<= result 255)))' \
    inspect --why-unproved App.app test/effects/app.blade test/effects/services.blade
check_query '(why-unproved Alpha.pick (bounds no-replayable-proof (stack 64)) (bounds no-replayable-proof (steps 64)) (requires no-caller-evidence (< x 10)))' \
    inspect --why-unproved Alpha.pick "$tmp/alpha"
check_query '(why-unproved Alpha.pick (bounds no-replayable-proof (stack 64)) (bounds no-replayable-proof (steps 64)))' \
    inspect --why-unproved Alpha.pick "$tmp/alpha" "$tmp/calls"
check_query '(why-unproved Partial.choose (bounds no-replayable-proof (stack 64)) (bounds no-replayable-proof (steps 128)) (requires partial-evidence (<= x 9)) (ensures partial-evidence (== result 9)) (ensures no-replayable-proof (accepted x)))' \
    inspect --why-unproved Partial.choose test/blade/audit_partial.blade
check_query '(why-unproved Partial.Buffer (inv preservation-not-checked (<= self.used 32)))' \
    inspect --why-unproved Partial.Buffer test/blade/audit_partial.blade
for option in --describe --callers --effects --why-unproved; do
    reject 1 inspect "$option" Alpha.pick
    reject 4 inspect "$option" Alpha.unknown "$tmp/alpha"
    grep -Fq 'Alpha.unknown' "$tmp/error"
    reject 4 inspect "$option" Calls.run "$tmp/calls"
    reject 3 inspect "$option" Alpha.pick "$tmp/alpha" "$tmp/alpha"
    reject 3 inspect "$option" Alpha.pick "$tmp/alpha" "$tmp/dupes"
    reject 3 inspect "$option" Alpha.pick "$tmp/alpha" "$tmp/bad"
done
reject 1 inspect --describe Alpha.pick --manifest "$tmp/alpha" --all-rows
reject 1 inspect --callers Alpha.pick "$tmp/alpha" -o "$tmp/unrequested"
[ ! -e "$tmp/unrequested" ]
expect_status 2 "$blade" inspect --effects Alpha.pick "$tmp/alpha" >/dev/full 2>"$tmp/error"
grep -Fq 'stdout' "$tmp/error"

# Sites exclude the contracts and count across files. --index must still
# validate later files before writing the single formatted mutant.
for option in '' --list; do
    check_query '(mutation 1 (file 1) (at 4 12) return)
(mutation 2 (file 2) (at 4 22) constant)
(mutation 3 (file 2) (at 4 26) return)
(mutation 4 (file 2) (at 4 39) constant)' mutate $option "$tmp/alpha" "$tmp/calls"
done
check_query '(mutation 1 (file 1) (at 3 12) swap (swap 115 132 133 150))
(mutation 2 (file 1) (at 3 31) constant (replace 129 130 "0"))
(mutation 3 (file 1) (at 3 49) constant (replace 147 148 "1"))' mutate --all "$tmp/choice"
cat >"$tmp/changed" <<'BLADE'
(module Calls (export run) (import Alpha)
  (fn run (params) u64 (bounds (stack 128) (steps 256))
    (spec (ensures (== result 1)))
    (body (call pick 0) (return 0))))
BLADE
"$blade" fmt "$tmp/changed" >"$tmp/expected"
for cc in "$D/blade1" "$blade"; do
    "$cc" mutate --index 3 "$tmp/alpha" "$tmp/calls" >"$tmp/out"
    cmp "$tmp/expected" "$tmp/out"
done
reject 1 mutate
reject 1 mutate --all
reject 1 mutate --index
reject 1 mutate --list --all "$tmp/alpha"
for index in 0 -1 1a 2 18446744073709551617; do
    reject 1 mutate --index "$index" "$tmp/alpha"
done
reject 3 mutate --list "$tmp/alpha" "$tmp/bad"
reject 3 mutate --index 1 "$tmp/alpha" "$tmp/bad"
reject 2 mutate --all "$tmp/alpha" "$tmp/missing"
printf '%s\n' '(module Bad (export) (import) (meta ct 7))' >"$tmp/bad-meta"
reject 4 mutate --index 1 "$tmp/alpha" "$tmp/bad-meta"
reject 4 inspect --callers Alpha.pick "$tmp/alpha" "$tmp/bad-meta"
expect_status 2 "$blade" mutate "$tmp/alpha" >/dev/full 2>"$tmp/error"
grep -Fq 'stdout' "$tmp/error"

# The legacy certificate path cannot erase a handler.
"$blade" build --nonfunc --invariants test/effects/abort.blade -o "$tmp/abort"
"$D/blade1" verify "$tmp/abort"
"$tmp/abort"
reject 4 dev test/effects/abort.blade "$tmp/unsupported" "$tmp/cert"
[ ! -e "$tmp/unsupported" ]
[ ! -e "$tmp/cert" ]

"$blade" audit --strict test/effects/contract.blade >"$tmp/ops"
grep -Fq 'Proof.Step.advance handlers=1 calls=1 normal_exits=1' "$tmp/ops"

# A failed target build must not replace an existing checked artifact.
for target in arm64 wasm32; do
    "$blade" build "--target=$target" test/effects/portable.blade -o "$tmp/good"
    cp "$tmp/good" "$tmp/published"
    reject 4 build "--target=$target" test/effects/abort.blade -o "$tmp/published"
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

# Audit a single module with its required pure imports. Applications use
# the same closed source sets as their integration tests.
inspect() {
    case $file in
        src/std/system/host_linux.blade|src/std/system/host_mem.blade)
            ./test/blade/check_host.sh --cli "$blade" audit "$file" "$tmp/row"; return ;;
        src/std/encoding/cbor.blade|src/std/encoding/json.blade) set -- src/std/encoding/utf8.blade ;;
        src/std/encoding/config.blade) set -- src/std/encoding/io.blade src/std/encoding/utf8.blade ;;
        test/integration/html_template/gen_core.blade) set -- src/std/encoding/sexpr.blade src/std/encoding/html.blade ;;
        test/integration/html_template/page.blade) set -- src/std/encoding/html.blade ;;
        test/integration/sans_io/replay.blade) set -- test/integration/sans_io/rpc.blade ;;
    esac
    "$blade" audit "$file" "$@"
}
project() { "./test/blade/check_$row.sh" --cli "$1" "$2" "$file" "$tmp/row"; }

"$blade" --mode=release src/lex.blade src/parse.blade src/fmt.blade src/std/encoding/bytes.blade \
    test/blade/support.blade test/blade/contract_source.blade test/blade/roundtrip.blade -o "$tmp/compare"
# The two inputs have the same byte length. Each alone is an incomplete audit.
printf 'module X\n' >"$tmp/head"
printf '\ntrust X\n' >"$tmp/tail"
reject 1 compare "$tmp/head" "$tmp/tail" "$tmp/head"
reject 2 compare "$tmp/head" "$tmp/head" "$tmp/tail"
reject 3 compare "$tmp/head" "$tmp/head" "$tmp/head" "$tmp/head"
reject 3 compare "$tmp/head" "$tmp/head" "$tmp/head" "$tmp/tail"

for tree in src bench/blade grammar/examples examples test; do sources "$tree"; done >"$tmp/paths"
fixtures=0 vectors=0 files=0 manifests=0
while IFS= read -r file; do
    "$blade" fmt "$file" >"$tmp/fmt"
    "$D/blade1" fmt "$file" >"$tmp/dev"
    row= group=
    case $file in
        examples/status_app/*) row=status_app ;;
        test/integration/effects_demo/*) row=effects_demo ;;
        test/blade/std_host*.blade) row=host; group=fixtures ;;
        src/std/entry/*|examples/fizzbuzz.blade|examples/wc.blade|\
            test/integration/cli/*|test/integration/portable/host.blade) row=host ;;
        src/std/*|test/integration/sans_io/*|examples/unikernel/image.blade|\
            test/integration/html_template/gen_core.blade|test/integration/html_template/page.blade) group=library ;;
        test/integration/*) group=examples ;;
        test/*) group=fixtures ;;
        src/*) group=compiler ;;
        examples/*|bench/*|grammar/*) group=${file%%/*} ;;
    esac
    set -- "$file" "$tmp/fmt" "$tmp/dev"
    case $group in
        fixtures) fixtures=$((fixtures+1)) ;; # Some fixtures lack export contracts.
        *)
            files=$((files+1))
            if [ -n "$row" ]; then
                project "$blade" audit >"$tmp/view"
                cat "$tmp/view" >>"$tmp/all"
                project "$D/blade1" audit >>"$tmp/all.dev"
            else
                inspect >"$tmp/view"
                printf '%s\n' "$file" >>"$tmp/$group"
            fi
            set -- "$@" "$tmp/view" ;;
    esac
    "$tmp/compare" "$@" || {
        cmp "$file" "$tmp/fmt"
        cmp "$file" "$tmp/dev"
        echo "$file: round-trip failed (expected audit module before trust)" >&2
        exit 1
    }
    case $file in
        test/conditional/platforms.blade|test/property/bytering_variants.blade)
            reject 4 core "$file"
            reject 4 check "$file"
            "$blade" check --manifest "$file" --all-targets
            manifests=$((manifests+1))
            continue ;;
        test/blade/loop_check.blade|bench/blade/simd_dot.blade|bench/blade/lib/load8.blade|bench/blade/lib/splat8.blade|grammar/examples/sha256.blade)
            reject 4 check "$file"
            reject 4 core "$file"
            vectors=$((vectors+1)); continue ;;
    esac
    printf '%s\n' "$file" >>"$tmp/core"
    if [ -n "$row" ]; then project "$blade" check; continue; fi
    if [ "$group" = library ]; then continue; fi
    case $file in
        test/mutation/wc_oracle.blade)
            change '(export app)' '(export app count-input)' <examples/wc.blade >"$tmp/wc.blade"
            "$blade" check "$file" "$tmp/wc.blade" src/std/system/host.blade ;;
        test/property/wc.blade)
            change '(export app)' '(export Counts count app)' <examples/wc.blade >"$tmp/wc.blade"
            "$blade" check --std "$file" "$tmp/wc.blade" ;;
        test/blade/frontend_pure.blade)
            "$blade" check "$file" src/lex.blade src/parse.blade src/fmt.blade src/mutate.blade src/inspect.blade ;;
        test/property/*.blade) "$blade" check --std "$file" ;;
        test/effects/wire.blade) "$blade" check "$file" test/effects/app.blade test/effects/services.blade ;;
        test/effects/probe.blade) "$blade" check "$file" test/effects/io.blade test/effects/services.blade ;;
        test/effects/app.blade|test/effects/io.blade) "$blade" check "$file" test/effects/services.blade ;;
        test/effects/*.blade) "$blade" check "$file" ;;
        *) printf '%s\n' "$file" >>"$tmp/check" ;;
    esac
done <"$tmp/paths"
[ "$files" -ge 58 ]; [ "$fixtures" -ge 39 ]; [ "$vectors" -eq 5 ]
for sub in check core; do
    set --
    while IFS= read -r file; do
        set -- "$@" "$file"
        if [ "$#" = 60 ]; then "$blade" "$sub" "$@"; set --; fi
    done <"$tmp/$sub"
    if [ "$#" -gt 0 ]; then "$blade" "$sub" "$@"; fi
done
# Audit closed source groups separately so total tracked files can exceed 64.
for group in compiler library examples bench grammar; do
    set --
    while IFS= read -r file; do set -- "$@" "$file"; done <"$tmp/$group"
    if [ "$group" = library ]; then "$blade" check "$@"; fi
    "$blade" audit "$@" >>"$tmp/all"
    "$D/blade1" audit "$@" >>"$tmp/all.dev"
done
cmp "$tmp/all" "$tmp/all.dev"
for tag in module trust; do expect_output "$files" grep -c "^$tag " "$tmp/all"; done
expect_miss 'unprojected audit form' grep -Eq '[(](body|proof|field) |[(]tag [A-Za-z_][A-Za-z0-9_]* [A-Za-z_][A-Za-z0-9_]*[)]|[(](meta ct false|heap 0|requires true|uses)[)]' "$tmp/all"
grep -Fq 'Result.Ok' "$tmp/all"
grep -Fq 'a.used' "$tmp/all"
grep -Eq '^trust Main .*Arena[.]mmap' "$tmp/all"
count=$((files + fixtures))
printf 'native_files=%d core_files=%d full_s1_only=%d audit_files=%d\n' \
    "$count" "$((count - vectors - manifests))" "$vectors" "$files"
printf 'compact (lines words bytes): '; wc -lwc <"$tmp/all"

# Closed developer sets reject unknown imports and noncanonical bytes.
./check.sh --built "$D" >"$tmp/public" 2>"$tmp/summary"
grep -Eq '^proved_clauses=[0-9]+ unproved_clauses=[0-9]+ ' "$tmp/summary"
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

# For well-typed programs status and strict report the same clauses.
# Only strict requires all exported claims to have proof.
reject 1 audit --status
reject 1 audit --strict
status_report() {
    "$D/blade1" audit --status "$@" >"$tmp/dev" 2>"$tmp/quiet"
    "$blade" audit --status "$@" >"$tmp/status" 2>>"$tmp/quiet"
    [ ! -s "$tmp/quiet" ]
    cmp "$tmp/dev" "$tmp/status"
}
report() {
    expected=$1
    shift
    status_report "$@"
    expect_status "$expected" "$D/blade1" audit --strict "$@" >"$tmp/dev" 2>"$tmp/dev.err"
    expect_status "$expected" "$blade" audit --strict "$@" >"$tmp/strict" 2>"$tmp/reason"
    cmp "$tmp/dev" "$tmp/strict"
    cmp "$tmp/status" "$tmp/strict"
    cmp "$tmp/dev.err" "$tmp/reason"
    if [ "$expected" = 0 ]; then
        [ ! -s "$tmp/reason" ]
    else
        [ "$(grep -Fc 'error[E006]: unproved exported ' "$tmp/reason")" -eq 1 ]
        controls=$((controls + 1))
    fi
}
strict_error() {
    reject "$1" audit --strict "$2"
    grep -Fq "$3" "$tmp/error"
    expect_status "$1" "$D/blade1" audit --strict "$2" >"$tmp/dev" 2>"$tmp/dev.err"
    [ ! -s "$tmp/dev" ]
    cmp "$tmp/dev.err" "$tmp/error"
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
grep -Fxq "error[E006]: unproved exported 'requires' clause" "$tmp/reason"
grep -Fq "$checked:9:23" "$tmp/reason"
grep -Fq 'no caller evidence' "$tmp/reason"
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
    expect_status 16 "$tmp/store"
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
report 6 src/std/crypto/chacha20.blade
line '  invariant [proved] (<= (+ 13 i) (len input))'
line '  invariant [proved] (<= (+ 16 (* 4 i)) 32)'
line '  ensures [unproved] (== out (rfc8439.block key counter nonce))'
# The standard library harness supplies an exact 560-word tree pool.
report 6 src/std/collections/btree.blade
line '  requires [unproved] (== (len pool) 560)'
report 6 src/std/collections/btree.blade test/blade/std_btree.blade
line '  requires [proved] (== (len pool) 560)'
report 6 src/std/system/linux.blade src/std/core/ct.blade src/std/crypto/sha256.blade src/std/collections/slab.blade \
    src/std/collections/ring.blade src/std/collections/sort.blade test/blade/std_test.blade
line '  ensures [unproved] (ring_valid r)'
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
# Status accepts missing providers. Strict needs them, but not an entry
# point or an acyclic import graph for directly supplied files.
status_report src/cache.blade
strict_error 4 src/cache.blade "imported module 'Lex' was not provided"
expect_miss 'manifest error for ordinary files' grep -Fq 'Manifest check failed' "$tmp/error"
line '  ensures [unproved] (== out (sha256.digest input))'
cat >"$tmp/left" <<'BLADE'
(module Left (export answer) (import Right)
  (fn answer (params) u64 (bounds (stack 128) (steps 64))
    (spec (ensures (== result 1))) (body (return (one)))))
BLADE
cat >"$tmp/right" <<'BLADE'
(module Right (export one) (import Left)
  (fn one (params) u64 (bounds (stack 64) (steps 16))
    (spec (ensures (== result 1))) (body (return 1))))
BLADE
report 0 "$tmp/left" "$tmp/right"

# Evidence for a bound cannot substitute for checking the expression.
typed() {
    cat >"$tmp/types" <<BLADE
(module ProofTypes (export prefix main) (import)
  (fn prefix (params (s (slice u8))) (slice u8)
    (uses (read s)) (bounds (stack 128) (steps 512))
    (spec (ensures (<= (len result) (len s))))
    (body (return (window s 0 $1))))
  (fn main (params) u64 (bounds (stack 64) (steps 64))
    (spec (ensures (<= result 1))) (body (return $2))))
BLADE
}
typed '(len s)' 1
report 0 "$tmp/types"
line '  ensures [proved] (<= (len result) (len s))'
line '  ensures [proved] (<= result 1)'
typed missing 1
strict_error 12 "$tmp/types" "unresolved name 'missing'"
typed '(len s)' true
strict_error 21 "$tmp/types" "type mismatch: expected 'u64', found 'bool'"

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
  (fn probe (params (n u64) (other u64)) u64 (uses (read n other)) (bounds (stack 512) (steps 100000))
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
grep -Fq "$tmp/width:3:50" "$tmp/reason"
grep -Fq 'no replayable proof' "$tmp/reason"
line '  invariant [proved] (<= width 20)'
line '  ensures [proved] (>= result 1)'
line '  ensures [proved] (<= result 20)'
line '  ensures [unproved] (opaque result)'
for value in n '(+ width n)'; do
    width "$value" 20
    report 6 "$tmp/width"
    grep -Fq "$tmp/width:3:21" "$tmp/reason"
    grep -Fq 'proved at some sites but not all' "$tmp/reason"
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
# A bare unit evaluates to zero, even beside a declaration with that
# name. Prove neither the value of a local nor that of a global instead.
unit_case() {
    for spec in '' "(spec (ensures (== result $4)))"; do
        cat >"$tmp/unit" <<BLADE
(module Unit (export probe main) (import) $1
  (fn probe (params ($2 u64)) u64 (bounds (stack 128) (steps 256))
    $spec (body $3 (let x (u64 unit)) (return x)))
  (fn main (params) u64 (bounds (stack 512) (steps 512))
    (spec (ensures (<= result 0xffffffffffffffff))) (body (probe 42))))
BLADE
        if [ -z "$spec" ]; then
            fresh_build "$tmp/unit-app" "$blade" build --nonfunc "$tmp/unit"
            "$tmp/unit-app"
        else
            reject 6 build --nonfunc "$tmp/unit" -o "$tmp/unsupported"
            reject 6 audit --status "$tmp/unit"
            reject 6 audit --strict "$tmp/unit"
            grep -Fq 'Unproved VC: ensures probe: ==' "$tmp/error"
        fi
    done
}
unit_case '' n '(let unit n)' n
unit_case '' unit '' unit
unit_case '(const unit u64 42)' n '' 42

# Struct invariants alone affect strict, but private claims do not.
probe="$tmp/contract"
printf '%s\n' '(module State (export S) (import) (struct S (layout 8 8) (inv (<= self.n 8)) (n u64 0)))' >"$probe"
report 6 "$probe"
grep -Fq 'build --invariants' "$tmp/reason"
line '  inv [unproved] (private)'
expect_miss 'hidden invariant field' grep -Fq 'self.n' "$tmp/reason" "$tmp/status"
check_query '(why-unproved State.S (inv preservation-not-checked (private)))' \
    inspect --why-unproved State.S "$probe"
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

# Erased proof commands are unsupported, even when the postcondition holds.
proof_step() {
    cat >"$probe" <<BLADE
(module Claimed (export main) (import)
  (fn main (params) u64 (bounds (stack 128) (steps 512))
    (spec (ensures (== result 7)))
    (proof (by simp) ($1))
    (body (assert true) (return 7))))
BLADE
}
proof_step 'decreases 0'
report 0 "$probe"
line '  ensures [proved] (== result 7)'
for step in 'show false' 'assert false' 'show true'; do
    proof_step "$step"
    "$blade" audit "$probe" >"$tmp/plain"
    "$blade" build --cache "$probe" -o "$tmp/erased" 2>"$tmp/cache-log"
    expect_status 7 "$tmp/erased"
    for mode in --status --strict; do
        reject 6 audit "$mode" "$probe"
        grep -Fxq "error[E006]: unsupported proof command '${step% *}'" "$tmp/error"
        grep -Fq "$probe:4:23" "$tmp/error"
    done
    reject 6 build --nonfunc --cache "$probe" -o "$tmp/unsupported"
    grep -Fq 'unsupported proof command' "$tmp/error"
    [ ! -e "$tmp/unsupported" ]
done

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
for clause in '' "$spec (proof (by axiom.ghost))" '(spec (requires false) (ensures (== result x)))' \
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
