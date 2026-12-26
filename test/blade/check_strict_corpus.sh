#!/bin/sh
# One seven-byte telemetry record: '@', four unsigned samples, their sum
# modulo 256 and LF. One read classifies one record. Exit 0 for normal,
# 1 for malformed, 2 for a last-three mean of at least 75, 3 for short input.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
. test/blade/check_common.sh
boot=${1:-build}
src=test/blade/strict_corpus
tmp=$(mktemp -d "$boot/strict.XXXXXXXX")
trap 'rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM
controls=0
images=0
runs=0

# Supply clients before providers so the proof uses verified postconditions
# regardless of declaration order. A mutation replaces just one input file.
bundle() {
    for name in main monitor history frame layout; do
        if [ "$name" = "$edited" ]; then
            set -- "$@" "$tmp/mutant.blade"
        else
            set -- "$@" "$src/$name.blade"
        fi
    done
    if [ "$1" != audit ]; then
        rm -f "$tmp/app"
        set -- "$@" -o "$tmp/app"
    fi
    "$tool" "$@"
}

packet() {
    printf '%b' "$2" >"$tmp/data"
    rc=0
    "$tmp/app" <"$tmp/data" || rc=$?
    if [ "$rc" -ne "$1" ]; then
        printf '%s %s: expected %s, got %s for %s\n' "$tool" "$tier" "$1" "$rc" "$2" >&2
        exit 1
    fi
    runs=$((runs + 1))
}

mutate() {
    edited=$1
    hits=0
    while IFS= read -r line; do
        case $line in
            *"$2"*)
                line=${line%%"$2"*}$3${line#*"$2"}
                hits=$((hits + 1)) ;;
        esac
        printf '%s\n' "$line"
    done <"$src/$1.blade" >"$tmp/mutant.blade"
    [ "$hits" -eq 1 ] || { echo "expected one $1 mutation: $2" >&2; exit 1; }
}

reject() {
    want=$1 reason=$2; shift 2
    rm -f "$tmp/app"
    rc=0
    bundle "$@" >"$tmp/error" 2>&1 || rc=$?
    if [ "$rc" -ne "$want" ] || [ -e "$tmp/app" ] ||
       { [ -n "$reason" ] && ! grep -Fq "$reason" "$tmp/error"; }; then
        cat "$tmp/error" >&2
        printf '%s %s %s: expected %s %s, got %s\n' "$tool" "$*" "$edited" "$want" "$reason" "$rc" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

bad_vc() {
    mutate "$1" "$2" "$3"
    reject 6 "Unproved VC: $4:" audit --strict
}

for file in "$src"/*.blade; do
    "$boot/blade_rel" fmt "$file" >"$tmp/canonical"
    cmp "$file" "$tmp/canonical"
done
for tool in "$boot/blade1" "$boot/blade_rel"; do
    edited=
    bundle audit --strict >"$tmp/report"
    if [ -f "$tmp/first" ]; then
        cmp "$tmp/report" "$tmp/first"
    else
        cp "$tmp/report" "$tmp/first"
    fi
    expect_output 8 grep -c '^export fn ' "$tmp/report"
    expect_output 10 grep -Fc 'requires [proved]' "$tmp/report"
    expect_output 10 grep -Fc 'ensures [proved]' "$tmp/report"
    expect_output 3 grep -Fc 'invariant [proved]' "$tmp/report"
    # Source audit does not prove struct preservation or resource bounds.
    # The sole private invariant is mandatory in both build checks below.
    grep -Fxq 'private struct History.Window' "$tmp/report"
    grep -Fxq '  inv [unproved] (< self.next 3)' "$tmp/report"
    grep -Fxq 'proved_clauses=23 unproved_clauses=1 unproved_export_clauses=0 unproved_bounds=18' "$tmp/report"
    for tier in --mode=dev build; do
        bundle "$tier" --invariants
        cp "$tmp/app" "$tmp/preserved"
        bundle "$tier" --nonfunc
        cmp "$tmp/preserved" "$tmp/app"
        "$boot/blade1" verify "$tmp/app"
        "$boot/blade_rel" verify "$tmp/app"
        images=$((images + 1))
        packet 0 '@xDDDD\n'
        packet 0 '@HIJK&\n'
        packet 2 '@HJKL)\n'
        packet 2 '@#mmmj\n'
        packet 0 '@\0000\0000\0000\0000\0000\n'
        packet 2 '@\0377\0377\0377\0377\0374\n'
        packet 1 '!xDDDD\n'
        packet 1 '@xDDDC\n'
        packet 1 '@xDDDD!'
        packet 3 '@xDDD'
    done

    # Break an obligation on every exported function. A failed proof must
    # not be confused with a missing proof, which still produces a report.
    bad_vc main '(return 3)' '(return 4)' 'ensures main'
    bad_vc monitor '(<= result 2)' '(<= result 1)' 'ensures classify'
    bad_vc history '(<= result 255)' '(<= result 254)' 'ensures recent-mean'
    bad_vc frame '(<= result 255)' '(<= result 254)' 'ensures sample'
    bad_vc frame '(<= result 1020)' '(<= result 1019)' 'ensures payload-total'
    bad_vc frame '(<= result 1)' '(== result 1)' 'ensures valid-frame'
    bad_vc layout '(== result (+ slot 1))' '(== result slot)' 'ensures sample-index'
    bad_vc layout '(- size 1)' 'size' 'ensures last-index'
    bad_vc main '(classify packet 75)' '(classify packet 256)' 'requires main'
    bad_vc frame '(== (len packet) 7) (<= total 1020)' \
        '(== (len packet) 7) (<= total 1019)' 'requires classify'
    bad_vc frame '(at packet 5)' '(at packet 7)' 'slice index valid-frame'
    bad_vc history '(<= i 4)' '(> i 0)' 'invariant entry recent-mean'
    bad_vc frame '(<= i 4)' '(< i 4)' 'invariant step payload-total'
    bad_vc history '(decreases (- 4 i))' '(decreases i)' 'decreases recent-mean'
    reject 51 'unproved decreases:' build --nonfunc
    mutate main '(<= result 3)' '(accepted result)'
    reject 6 'ensures [unproved] (accepted result)' audit --strict
    mutate frame '(last-index packet)' '6'
    reject 6 'requires [unproved] (> (len packet) 0)' audit --strict
    mutate history '(Window 0' '(Window 3'
    reject 6 'Unproved VC: struct invariant insert:' --mode=dev --invariants
    reject 6 'Unproved VC: struct invariant insert:' build --nonfunc
    mutate history '(< self.next 3)' '(< self.next 2)'
    reject 6 'Unproved VC: struct invariant insert:' build --invariants
    mutate main '(var packet' '(call mmap 1) (var packet'
    reject 52 'heap budget: main' build --nonfunc
    mutate main '(steps 4096)' '(steps 1024)'
    reject 53 'steps budget: main' build --nonfunc
    mutate main '(stack 1024)' '(stack 8)'
    bundle --mode=dev --nonfunc
    rc=0
    "$tool" verify "$tmp/app" || rc=$?
    [ "$rc" -eq 8 ]
    controls=$((controls + 1))
    reject 8 '' build --nonfunc
done
printf 'strict_exports=20 strict_loops=3 unproved_export_clauses=0 strict_images=%d strict_runs=%d strict_controls=%d\n' \
    "$images" "$runs" "$controls"
