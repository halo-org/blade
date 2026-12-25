#!/bin/sh
# After ./bootstrap.sh build. No arguments: label both compiler reports.
set -eu
export LC_ALL=C CDPATH=
case ${1:-} in
    -h|--help)
        printf '%s\n' 'Usage: bench/profile_size.sh [FILE [--all]]' \
            'Show the largest 20 Direct ELF functions, or all with --all.' \
            'Sizes are file bytes. Code excludes the 120-byte ELF header and trailer.' \
            'IDs start at 1 in declaration order. Stack bounds are declared, not measured.'
        exit 0 ;;
esac
case $0 in */*) root=$(cd "${0%/*}/.." && pwd) ;; *) root=$(cd .. && pwd) ;; esac
cc=$root/build/blade_rel
[ -x "$cc" ] || { echo 'Run ./bootstrap.sh build first' >&2; exit 1; }
d=$(mktemp -d "$root/build/profile.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
"$cc" build --nonfunc "$root/bench/elf_profile.blade" -o "$d/profile"
"$cc" verify "$d/profile"
if [ "$#" -gt 0 ]; then
    "$d/profile" "$@"
    exit 0
fi

# BLADETV1 has no names. Only label images reproduced from the ordered
# canonical compiler modules, never arbitrary input files.
cd "$root"
for file in src/*.blade; do
    grep -e '^(module ' -e '^  (fn ' "$file"
done >"$d/decls"
while read -r tag name rest; do
    case $tag in
        '(module') module=$name ;;
        '(fn') set -- "$@" "$module.$name" ;;
    esac
done <"$d/decls"
label() {
    shift "$((id-1))"
    printf '%s\n' "$1"
}
for mode in dev release; do
    image=build/blade1
    if [ "$mode" = release ]; then image=build/blade_rel; fi
    "$cc" --mode="$mode" src/*.blade -o "$d/rebuilt"
    cmp "$image" "$d/rebuilt"
    "$d/profile" "$image" >"$d/report"
    {
        read -r summary
        case $summary in *" fn_count=$# "*) ;; *) echo 'Source count mismatch' >&2; exit 1 ;; esac
        read -r columns
        printf '%s %s\n%s function\n' "$image" "$summary" "$columns"
        while read -r rank id start size stack; do
            printf '%4d %3d %6d %4d %14d ' "$rank" "$id" "$start" "$size" "$stack"
            label "$@"
        done
    } <"$d/report"
done
