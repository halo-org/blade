#!/bin/sh
# A reproducible snapshot, not a timer. Use scoreboard.sh for wall times.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) . "${0%/*}/metrics.sh" ;; *) . ./metrics.sh ;; esac
bench_root
check=no
case ${1:-} in
    --check) check=yes; shift ;;
    -h|--help)
        printf '%s\n' 'Usage: bench/check_report.sh [--check] [BUILD]' \
            'Print deterministic space-separated key=value rows. BUILD defaults to build.' \
            'Audit the compiler and standard library except app entry modules.' \
            'Profile byte-identical Dev and Release self-compiles. IDs start at 1.' \
            'Function bytes include inline data. Stack bounds are declarations.' \
            'Coverage is proved/total. Loop invariants count only in loops.' \
            '--check validates the report and prints only test counts.'
        exit 0 ;;
    -*) echo 'Try bench/check_report.sh --help' >&2; exit 1 ;;
esac
[ "$#" -le 1 ] || exit 1
bin=${1:-build}
case $bin in -*) exit 1 ;; esac
cc=$bin/blade_rel
if [ ! -x "$cc" ]; then ./bootstrap.sh "$bin"; fi
workspace "$bin" report
verify() {
    "$bin/blade1" verify "$1"
    "$cc" verify "$1"
}
"$cc" build --nonfunc src/std/encoding/io.blade src/std/system/fd_io.blade bench/report.blade -o "$tmp/report"
"$cc" build --nonfunc bench/elf_profile.blade -o "$tmp/profile"
verify "$tmp/report"
verify "$tmp/profile"

self_profile "$bin/blade1" dev "$bin/blade1"
self_profile "$cc" release "$cc"
"$cc" audit --status src/*.blade >"$tmp/compiler"
set --
for file in src/std/*/*.blade; do
    case $file in src/std/entry/*) continue ;; esac
    set -- "$@" "$file"
done
"$cc" audit --status "$@" >"$tmp/std"
# Keep all clause rows, but emit one combined summary for the full tree.
p=0 u=0 e=0 b=0
for f in compiler std; do
    grep -v -e '^proved_clauses=' -e '^pure ' "$tmp/$f"
    grep '^proved_clauses=' "$tmp/$f" >"$tmp/summary"
    {
        IFS='= ' read -r k1 proved k2 unproved k3 public k4 bounds
        if IFS= read -r extra || [ -n "$extra" ]; then exit 1; fi
    } <"$tmp/summary"
    [ "$k1 $k2 $k3 $k4" = 'proved_clauses unproved_clauses unproved_export_clauses unproved_bounds' ]
    for n in "$proved" "$unproved" "$public" "$bounds"; do uint "$n"; done
    p=$((p + proved)) u=$((u + unproved)) e=$((e + public)) b=$((b + bounds))
done >"$tmp/src"
printf 'proved_clauses=%d unproved_clauses=%d unproved_export_clauses=%d unproved_bounds=%d\n' \
    "$p" "$u" "$e" "$b" >>"$tmp/src"
cat "$tmp/compiler" "$tmp/src" "$tmp/dev" "$tmp/release" >"$tmp/input"
set -- "$bin/hex0" "$bin/asm0" "$bin/lisp0" "$bin/blade0" "$bin/blade1" "$bin/blade_rel"
if [ "$check" = no ]; then
    "$tmp/report" "$@" <"$tmp/input"
    exit 0
fi

./check.sh --built "$bin" src/std/encoding/io.blade src/std/system/fd_io.blade bench/report.blade >/dev/null
./check.sh --built "$bin" bench/elf_profile.blade >/dev/null
"$bin/blade1" --mode=dev --nonfunc src/std/encoding/io.blade src/std/system/fd_io.blade bench/report.blade -o "$tmp/dev-report"
verify "$tmp/dev-report"
"$tmp/dev-report" "$@" <"$tmp/input" >"$tmp/actual"
"$tmp/report" "$@" <"$tmp/input" >"$tmp/replay"
cmp "$tmp/actual" "$tmp/replay"

# Recount independently of the Blade parser and the compiler summary.
coverage() (
    req_ok=0 req=0 ens_ok=0 ens=0 inv_ok=0 inv=0 loop_ok=0 loops=0 priv_ok=0 priv=0
    while read -r kind status rest; do
        case $kind in
            export|private) owner=$kind; continue ;;
            open) owner=export; continue ;;
            requires|ensures|invariant|inv) ;;
            *) continue ;;
        esac
        ok=0
        if [ "$status" = '[proved]' ]; then ok=1; fi
        case $kind:$owner in
            invariant:*) loop_ok=$((loop_ok + ok)); loops=$((loops + 1)) ;;
            *:private) priv_ok=$((priv_ok + ok)); priv=$((priv + 1)) ;;
            requires:export) req_ok=$((req_ok + ok)); req=$((req + 1)) ;;
            ensures:export) ens_ok=$((ens_ok + ok)); ens=$((ens + 1)) ;;
            inv:export) inv_ok=$((inv_ok + ok)); inv=$((inv + 1)) ;;
        esac
    done <"$1"
    printf 'export_ensures=%d/%d export_requires=%d/%d export_inv=%d/%d loops=%d/%d private=%d/%d ' \
        "$ens_ok" "$ens" "$req_ok" "$req" "$inv_ok" "$inv" "$loop_ok" "$loops" "$priv_ok" "$priv"
)

expected() {
    hex=$(file_bytes "$1")
    asm=$(file_bytes "$2")
    lisp=$(file_bytes "$3")
    boot=$(file_bytes "$4")
    dev=$(file_bytes "$5")
    rel=$(file_bytes "$6")
    printf 'hex0_bytes=%d asm0_bytes=%d seed_bytes=%d lisp0_bytes=%d blade0_bytes=%d blade1_bytes=%d blade_rel_bytes=%d\n' \
        "$hex" "$asm" "$((hex + asm))" "$lisp" "$boot" "$dev" "$rel"
    for scope in compiler src; do
        printf 'audit=%s ' "$scope"
        coverage "$tmp/$scope"
        grep '^proved_clauses=' "$tmp/$scope"
    done
    names=$(compiler_names)
    set -f
    set -- $names
    for mode in dev release; do
        {
            read -r summary
            printf 'profile=%s %s\n' "$mode" "$summary"
            read -r columns
            for i in 1 2 3 4 5; do
                read -r rank id start size stack
                [ "$rank" -eq "$i" ]
                fn=$(label "$@")
                printf 'tier=%s rank=%d id=%d function=%s bytes=%d\n' \
                    "$mode" "$rank" "$id" "$fn" "$size"
            done
        } <"$tmp/$mode"
    done
}
expected "$@" >"$tmp/expected"
cmp "$tmp/expected" "$tmp/actual"

# No plausible prefix on bad data. Exercise both early and late failures.
controls=0
reject() {
    want=$1; shift
    rc=0
    "$tmp/report" "$@" >"$tmp/bad" || rc=$?
    [ "$rc" -eq "$want" ] && [ ! -s "$tmp/bad" ] || exit 1
    controls=$((controls + 1))
}
reject 1 </dev/null
reject 2 "$tmp/missing" "$2" "$3" "$4" "$5" "$6" <"$tmp/input"
reject 2 /dev/null "$2" "$3" "$4" "$5" "$6" <"$tmp/input"
reject 3 "$@" </dev/null
reject 3 "$1" "$2" "$3" "$4" "$1" "$6" <"$tmp/input"
cat "$tmp/compiler" "$tmp/src" "$tmp/dev" >"$tmp/cut"
reject 3 "$@" <"$tmp/cut"
cat "$tmp/input" "$tmp/dev" >"$tmp/extra"
reject 3 "$@" <"$tmp/extra"
# Templates carry no evidence. A purported verified template is malformed.
{
    cat "$tmp/compiler"
    printf '%s\n' 'template Bad.fn (verified)'
    cat "$tmp/src" "$tmp/dev" "$tmp/release"
} >"$tmp/template"
reject 3 "$@" <"$tmp/template"
# Open effects report public contracts, but never evidence or bounds.
for claim in 'requires [proved] (== x 1)' 'ensures [proved] (== result 1)'; do
    {
        cat "$tmp/compiler"
        printf 'export fn Good.fn\nopen Bad.fn (not verified)\n  %s\n' "$claim"
        echo 'proved_clauses=1 unproved_clauses=0 unproved_export_clauses=0 unproved_bounds=0'
        cat "$tmp/dev" "$tmp/release"
    } >"$tmp/invalid"
    reject 3 "$@" <"$tmp/invalid"
done
# Consistent numeric totals cannot turn a budget into a proof or attach
# a record invariant to a function.
for claim in 'bounds [proved] (stack 8)' 'inv [proved] (== x x)'; do
    {
        cat "$tmp/compiler"
        printf 'export fn Bad.fn\n  %s\n' "$claim"
        echo 'proved_clauses=1 unproved_clauses=0 unproved_export_clauses=0 unproved_bounds=0'
        cat "$tmp/dev" "$tmp/release"
    } >"$tmp/invalid"
    reject 3 "$@" <"$tmp/invalid"
done
# Missing bounds and duplicate ranks must not change the report silently.
grep -Fv '  bounds [unproved] (steps ' "$tmp/compiler" >"$tmp/weak"
cat "$tmp/src" "$tmp/dev" "$tmp/release" >>"$tmp/weak"
reject 3 "$@" <"$tmp/weak"
while IFS= read -r line; do
    case $line in '2 '*) line="1 ${line#* }" ;; esac
    printf '%s\n' "$line"
done <"$tmp/release" >>"$tmp/cut"
reject 3 "$@" <"$tmp/cut"
# A malformed numeric field at the very end must fail before any output.
cat "$tmp/compiler" "$tmp/src" "$tmp/dev" >"$tmp/overflow"
while IFS= read -r line; do
    case $line in '20 '*) line="${line% *} 18446744073709551616" ;; esac
    printf '%s\n' "$line"
done <"$tmp/release" >>"$tmp/overflow"
reject 3 "$@" <"$tmp/overflow"
rc=0
"$tmp/report" "$@" <"$tmp/input" >/dev/full || rc=$?
[ "$rc" -eq 4 ]
controls=$((controls + 1))
rows=$(wc -l <"$tmp/actual")
[ "$rows" -eq 15 ]
printf 'report_rows=%d report_controls=%d\n' "$rows" "$controls"
