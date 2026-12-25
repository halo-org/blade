#!/bin/sh
set -eu
resolver=$1
timing=$2
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
mkdir src cache detached other

# Each layer imports its two predecessors. The hot path follows both
# branches at two diamonds; every module has a cold public entry point.
cat > src/M00.blade <<'EOF'
module M00
trust linux_abi
type State 12 4
field State public count 4
field State private hidden 8
fn private helper unary 1 1 0 8
offset M00 State hidden
end
fn public run unary 2 1 0 8
call M00 helper
end
fn public bump const32 2 3 1 0
mul 3
addk
end
EOF
cat > dead <<'EOF'
fn public dead unary 6 1 0 305419901
add 305419896
add 1
add 1
add 1
add 1
add 1
end
EOF
cat dead >> src/M00.blade
prev=M00
older=M00
c=8 work=2 old_c=8 old_work=2
i=1
while [ "$i" -le 19 ]; do
    name=$(printf 'M%02d' "$i")
    {
        echo "module $name"
        echo "use $prev"
        if [ "$i" -gt 1 ]; then echo "use $older"; fi
        if [ "$i" -eq 19 ]; then echo 'use M00'; fi
        echo "trust abi_$name"
    } > "src/$name.blade"
    factor=1
    new_c=$((c+i))
    new_work=$((work+2))
    {
        echo "call $prev run"
        echo "add $i"
        if [ "$i" -eq 1 ]; then
            echo 'offset M00 State count'
            new_c=$((new_c+4))
            new_work=$((new_work+1))
        fi
        if [ "$i" -eq 3 ] || [ "$i" -eq 9 ]; then
            echo "call $older run"
            new_c=$((new_c+old_c))
            new_work=$((new_work+old_work+1))
        fi
        if [ "$i" -eq 19 ]; then
            for k in 7 7 13; do
                echo "apply M00 bump $k"
                factor=$((factor*3))
                new_c=$((new_c*3+k))
                new_work=$((new_work+3))
            done
        fi
    } > body
    {
        echo "fn public run unary $new_work $factor 0 $new_c"
        cat body
        echo end
        cat dead
    } >> "src/$name.blade"
    older=$prev old_c=$c old_work=$work
    prev=$name c=$new_c work=$new_work
    i=$((i+1))
done

"$resolver" verify cache src/*.blade
passed=0
ok() { passed=$((passed+1)); }
reject() {
    message=$1
    shift
    rc=0
    "$resolver" "$@" > log 2>&1 || rc=$?
    if [ "$rc" != 1 ] || grep -Eq 'Sanitizer|runtime error:' log; then
        cat log >&2
        echo "unexpected exit $rc: $*" >&2
        exit 1
    fi
    grep -Fq "$message" log || { cat log >&2; exit 1; }
    ok
}
if grep -Eq 'hidden|helper|trust|step|mul' cache/M00.biface; then exit 1; fi
ok
grep -q 'field State public count 4' cache/M00.biface
ok
# One standalone invocation per module. Only direct interfaces are
# provided, with no search path and no dependency proof files.
for input in src/*.blade; do
    id=$(basename "$input" .blade)
    set -- "$input"
    for dep in $(awk '$1=="use" {print $2}' "$input"); do set -- "$@" "cache/$dep.biface"; done
    "$resolver" verify detached "$@"
    cmp "cache/$id.biface" "detached/$id.biface"
    cmp "cache/$id.bproof" "detached/$id.bproof"
    ok
done

probe() {
    printf 'module Probe\nuse M00\nfn public run unary 20 1 0 8\n%s\nend\n' "$1" > probe.blade
}
probe 'offset M00 State hidden'
reject 'invisible field' verify other probe.blade src/M00.blade
reject 'invisible field' verify other probe.blade cache/M00.biface
reject 'invisible field' verify other probe.blade cache/M00.bproof
# A contract supplied alone is an assumption, never executable authority.
# A forged layout cannot survive replay against the real provider.
sed '/field State public count/a field State public hidden 8' cache/M00.biface > assumed.biface
"$resolver" verify other probe.blade assumed.biface
reject 'invisible field' release Probe out other/Probe.bproof cache/M00.bproof
probe 'call M00 helper'
reject 'invisible function' verify other probe.blade src/M00.blade
reject 'invisible function' verify other probe.blade cache/M00.biface
probe 'call M00 bump'
reject 'signature mismatch' verify other probe.blade cache/M00.biface
probe 'apply M00 run 4'
reject 'signature mismatch' verify other probe.blade cache/M00.biface
probe 'call M00 run'
reject 'missing explicit dependency' verify other probe.blade
reject 'missing proof' release Probe out probe.blade cache/M00.biface
sed '/^use /d' probe.blade > bad.blade
reject 'undeclared import' verify other bad.blade cache/M00.biface
sed 's/unary 20/unary 2/' probe.blade > bad.blade
reject 'resource bound exceeded' verify other bad.blade cache/M00.biface
sed 's/1 0 8/1 0 9/' probe.blade > bad.blade
reject 'invalid specification' verify other bad.blade cache/M00.biface
sed 's/call M00 run/call Probe run/' probe.blade > bad.blade
reject 'recursive' verify other bad.blade cache/M00.biface
sed '/module M00/a use M19' src/M00.blade > cycle.blade
reject 'module cycle' verify other cycle.blade src/M0[1-9].blade src/M1*.blade
sed 's/public count/private count/' cache/M00.biface > bad.biface
reject 'invalid visibility' verify other bad.biface
sed '/fn public run/a add 7' cache/M00.biface > bad.biface
reject 'body in interface' verify other bad.biface
sed 's/public count 4/public count 8/' cache/M00.biface > bad.biface
reject 'conflicting module' verify other bad.biface cache/M00.bproof
sed 's/private hidden 8/private hidden 4/' src/M00.blade > bad.blade
reject 'overlapping field' verify other bad.blade
sed 's/step /stepX /' cache/M00.bproof > bad.bproof
reject 'altered certificate' verify other bad.bproof
sed '1,/trust linux_abi/s/trust linux_abi/trust other/' cache/M00.bproof > bad.bproof
reject 'altered certificate' verify other bad.bproof
# A public contract change, even on a cold function, invalidates old
# dependency snapshots. Equivalent private MIR does not invalidate callers.
sed 's/dead unary 6/dead unary 7/' src/M00.blade > changed.blade
reject 'stale' verify other changed.blade cache/M01.bproof
sed 's/offset M00 State hidden/add 8/' src/M00.blade > alternate.blade
"$resolver" verify other alternate.blade cache/M01.bproof
cmp cache/M00.biface other/M00.biface
if cmp -s cache/M00.bproof other/M00.bproof; then exit 1; fi
ok
test "$passed" -eq 45
printf 'opacity_checks_passed=%s\n' "$passed"

# Check byte-for-byte proof and trust preservation, not just module counts.
for cert in cache/*.bproof; do
    printf 'module %s %s\n' "$(basename "$cert" .bproof)" "$(wc -c < "$cert")"
    cat "$cert"
done > expected.trust
for mode in full live release; do
    "$resolver" "$mode" M19 "$mode" detached/*.bproof > "$mode.map"
    cmp expected.trust "$mode.trust"
    head -1 "$mode.map"
    for input in 0 1 255 4294967295; do
        # Encode a little-endian word without host-endian shell extensions.
        for shift in 0 8 16 24; do
            printf "\\$(printf '%03o' "$(((input >> shift) & 255))")"
        done > input
        "./$mode" < input > output
        test "$(wc -c < output)" -eq 4
        test "$(od -An -tu4 output)" -eq "$(((factor*input+c) & 4294967295))"
    done
    if "./$mode" </dev/null; then exit 1; fi
done
"$resolver" release M19 source src/*.blade > source.map
"$resolver" release M19 paired cache/*.biface cache/*.bproof > paired.map
cmp release source
cmp release paired
cmp expected.trust source.trust
cmp expected.trust paired.trust
test "$(grep -c '[.]dead ' full.map)" -eq 20
if grep -q '[.]dead ' live.map release.map; then exit 1; fi
# The cold immediate 0x12345678 must disappear from executable bytes too.
contains_cold() { od -An -tx1 -v "$1" | tr -d ' \n' | grep -q '78563412'; }
contains_cold full
if contains_cold live || contains_cold release; then exit 1; fi
test "$(grep -c 'M00.bump 7$' live.map)" -eq 1
test "$(grep -c 'M00.bump 13$' live.map)" -eq 1
grep -q 'instances=1 inlined=[1-9]' release.map
test "$(wc -c < live)" -lt "$(wc -c < full)"
test "$(wc -c < release)" -lt "$(wc -c < live)"
# Repeat whole-program lowering from independently verified detached units.
"$resolver" cross M19 src/*.blade > source.stats
"$resolver" cross M19 detached/*.bproof > detached.stats
cmp source.stats detached.stats
awk -F '=|->| ' '$1=="cross_rows" && $2>$3 && $5>0 { ok=1 } END { exit !ok }' source.stats
cat source.stats
if [ "$timing" = bench ]; then "$resolver" bench M19 src/*.blade; fi
