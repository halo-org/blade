#!/bin/sh
# A reproducible snapshot, not a timer. Use scoreboard.sh for wall times.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/.." ;; esac
check=no
case ${1:-} in
    --check) check=yes; shift ;;
    -h|--help)
        printf '%s\n' 'Usage: bench/check_report.sh [--check] [BUILD]' \
            'Print deterministic space-separated key=value rows. BUILD defaults to build.' \
            'Audit compiler (src/*.blade) and all src (including src/std/*.blade).' \
            'Profile byte-identical Dev and Release self-compiles. IDs start at 1.' \
            'Function bytes include inline data. Stack bounds are declarations.' \
            '--check validates the report and prints only test counts.'
        exit 0 ;;
    -*) echo 'Try bench/check_report.sh --help' >&2; exit 1 ;;
esac
[ "$#" -le 1 ] || exit 1
bin=${1:-build}
cc=$bin/blade_rel
if [ ! -x "$cc" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/report.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
verify() {
    "$bin/blade1" verify "$1"
    "$cc" verify "$1"
}
"$cc" build --nonfunc src/std/io.blade bench/report.blade -o "$d/report"
"$cc" build --nonfunc bench/elf_profile.blade -o "$d/profile"
verify "$d/report"
verify "$d/profile"

# The trailer contains no names. Only label a profile when declarations
# come from the same ordered source set that produced the exact image.
"$bin/blade1" --mode=dev src/*.blade -o "$d/self"
cmp "$bin/blade1" "$d/self" >&2
"$cc" --mode=release src/*.blade -o "$d/self"
cmp "$bin/blade_rel" "$d/self" >&2
"$cc" audit --status src/*.blade >"$d/compiler"
"$cc" audit --status src/std/*.blade >"$d/std"
sum_status() {
    p=0 u=0 e=0 b=0
    for f do
        summary=$(grep '^proved_clauses=' "$f")
        old_ifs=$IFS
        IFS='= '
        set -- $summary
        IFS=$old_ifs
        p=$((p + $2)) u=$((u + $4)) e=$((e + $6)) b=$((b + $8))
    done
    printf 'proved_clauses=%d unproved_clauses=%d unproved_export_clauses=%d unproved_bounds=%d
'         "$p" "$u" "$e" "$b"
}
grep -v '^proved_clauses=' "$d/compiler" >"$d/src"
# Closure membership is not a clause or a function header.
grep -v -e '^proved_clauses=' -e '^pure ' "$d/std" >>"$d/src"
sum_status "$d/compiler" "$d/std" >>"$d/src"
"$d/profile" "$bin/blade1" >"$d/dev"
"$d/profile" "$bin/blade_rel" >"$d/release"
cat "$d/compiler" "$d/src" "$d/dev" "$d/release" >"$d/input"
set -- "$bin/hex0" "$bin/asm0" "$bin/lisp0" "$bin/blade0" "$bin/blade1" "$bin/blade_rel"
if [ "$check" = no ]; then
    "$d/report" "$@" <"$d/input"
    exit 0
fi

./check.sh --built "$bin" src/std/io.blade bench/report.blade >/dev/null
"$bin/blade1" --mode=dev --nonfunc src/std/io.blade bench/report.blade -o "$d/dev-report"
verify "$d/dev-report"
"$d/dev-report" "$@" <"$d/input" >"$d/actual"
"$d/report" "$@" <"$d/input" >"$d/replay"
cmp "$d/actual" "$d/replay"

# Independent names from canonical source, not from the audit stream.
for file in src/*.blade; do
    grep -e '^(module ' -e '^  (fn ' "$file"
done >"$d/decls"
label() {
    shift "$((id - 1))"
    printf '%s\n' "$1"
}
expected() {
    hex=$(wc -c <"$1") asm=$(wc -c <"$2")
    printf 'hex0_bytes=%d asm0_bytes=%d seed_bytes=%d lisp0_bytes=%d blade0_bytes=%d blade1_bytes=%d blade_rel_bytes=%d\n' \
        "$hex" "$asm" "$((hex + asm))" "$(wc -c <"$3")" "$(wc -c <"$4")" "$(wc -c <"$5")" "$(wc -c <"$6")"
    for scope in compiler src; do
        printf 'audit=%s ' "$scope"
        grep '^proved_clauses=' "$d/$scope"
    done
    set --
    while read -r tag name rest; do
        case $tag in
            '(module') module=$name ;;
            '(fn') set -- "$@" "$module.$name" ;;
        esac
    done <"$d/decls"
    for mode in dev release; do
        {
            read -r summary
            printf 'profile=%s %s\n' "$mode" "$summary"
            read -r columns
            for i in 1 2 3 4 5; do
                read -r rank id start size stack
                [ "$rank" -eq "$i" ]
                printf 'tier=%s rank=%d id=%d function=%s bytes=%d\n' \
                    "$mode" "$rank" "$id" "$(label "$@")" "$size"
            done
        } <"$d/$mode"
    done
}
expected "$@" >"$d/expected"
cmp "$d/expected" "$d/actual"

# No plausible prefix on bad data. Exercise both early and late failures.
controls=0
reject() {
    want=$1; shift
    rc=0
    "$d/report" "$@" >"$d/bad" || rc=$?
    [ "$rc" -eq "$want" ] && [ ! -s "$d/bad" ] || exit 1
    controls=$((controls + 1))
}
reject 1 </dev/null
reject 2 "$d/missing" "$2" "$3" "$4" "$5" "$6" <"$d/input"
reject 2 /dev/null "$2" "$3" "$4" "$5" "$6" <"$d/input"
reject 3 "$@" </dev/null
reject 3 "$1" "$2" "$3" "$4" "$1" "$6" <"$d/input"
cat "$d/compiler" "$d/src" "$d/dev" >"$d/cut"
reject 3 "$@" <"$d/cut"
cat "$d/input" "$d/dev" >"$d/extra"
reject 3 "$@" <"$d/extra"
# Missing bounds and duplicate ranks must not change the report silently.
grep -Fv '  bounds [unproved] (steps ' "$d/compiler" >"$d/weak"
cat "$d/src" "$d/dev" "$d/release" >>"$d/weak"
reject 3 "$@" <"$d/weak"
while IFS= read -r line; do
    case $line in '2 '*) line="1 ${line#* }" ;; esac
    printf '%s\n' "$line"
done <"$d/release" >>"$d/cut"
reject 3 "$@" <"$d/cut"
# A malformed numeric field at the very end must fail before any output.
cat "$d/compiler" "$d/src" "$d/dev" >"$d/overflow"
while IFS= read -r line; do
    case $line in '20 '*) line="${line% *} 18446744073709551616" ;; esac
    printf '%s\n' "$line"
done <"$d/release" >>"$d/overflow"
reject 3 "$@" <"$d/overflow"
rc=0
"$d/report" "$@" <"$d/input" >/dev/full || rc=$?
[ "$rc" -eq 4 ]
controls=$((controls + 1))
printf 'report_rows=%d report_controls=%d\n' "$(wc -l <"$d/actual")" "$controls"
