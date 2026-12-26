#!/bin/sh
# Label self-compiled images only. Never execute an input ELF.
set -eu
export LC_ALL=C CDPATH=
usage() {
    printf '%s\n' 'Usage: bench/profile_size.sh [BUILD|ELF] [--all]' \
        'Show the largest 20 Direct ELF functions, or all with --all.' \
        'BUILD (default build) labels both compilers. ELF reports numeric IDs only.' \
        'Sizes are file bytes. Code excludes the 120-byte ELF header and trailer.' \
        'IDs start at 1 in declaration order. Stack bounds are declared, not measured.'
}
case ${1:-} in -h|--help) usage; exit 0 ;; esac
bin=build label_dir=build elf=
case ${1:-} in
    ''|--all) ;;
    -*) usage >&2; exit 1 ;;
    *)
        case $1 in /*) path=$1 ;; *) path=$PWD/$1 ;; esac
        if [ -d "$path" ]; then bin=$path; label_dir=$1
        else elf=$path; fi
        shift ;;
esac
case $#:${1:-} in 0:|1:--all) ;; *) usage >&2; exit 1 ;; esac
case $0 in */*) . "${0%/*}/metrics.sh" ;; *) . ./metrics.sh ;; esac
bench_root
cc=$bin/blade_rel
[ -x "$cc" ] || { echo "Run ./bootstrap.sh $label_dir first" >&2; exit 1; }
workspace "$bin" profile
"$cc" build --nonfunc bench/elf_profile.blade -o "$tmp/profile"
"$cc" verify "$tmp/profile"
if [ -n "$elf" ]; then
    "$tmp/profile" "$elf" "$@"
    exit 0
fi

self_profile "$cc" dev "$bin/blade1" "$@"
self_profile "$cc" release "$cc" "$@"
names=$(compiler_names)
# Blade identifiers contain neither whitespace nor shell glob characters.
limit=20
if [ "$#" -eq 1 ]; then limit=4096; fi
set -f
set -- $names
if [ "$#" -lt "$limit" ]; then limit=$#; fi
for mode in dev release; do
    image=$label_dir/blade1
    if [ "$mode" = release ]; then image=$label_dir/blade_rel; fi
    {
        read -r summary
        case $summary in *" fn_count=$# "*) ;; *) echo 'Source count mismatch' >&2; exit 1 ;; esac
        read -r columns
        [ "$columns" = 'rank id start size declared_stack' ]
        rows=0
        printf '%s %s\n%s function\n' "$image" "$summary" "$columns"
        while read -r rank id start size stack; do
            rows=$((rows+1))
            [ "$rank" = "$rows" ]
            printf '%4d %3d %6d %4d %14d ' "$rank" "$id" "$start" "$size" "$stack"
            label "$@"
        done
        [ "$rows" -eq "$limit" ]
    } <"$tmp/$mode"
done
