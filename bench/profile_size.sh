#!/bin/sh
# Label self-compiled images only. Never execute an input ELF.
set -eu
usage() {
    printf '%s\n' 'Usage: bench/profile_size.sh [BUILD|ELF] [--all]' \
        'Show the largest 20 Direct ELF functions, or all with --all.' \
        'BUILD (default build) labels both compilers. ELF reports numeric IDs only.' \
        'Sizes are file bytes. Code excludes the 120-byte ELF header and trailer.' \
        'IDs start at 1 in declaration order. Stack bounds are declared, not measured.'
}
bin=build label_dir=build elf=
case ${1:-} in
    -h|--help) usage; exit 0 ;;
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
check_workspace "$bin/profile.XXXXXXXX"
"$cc" build --nonfunc bench/elf_profile.blade -o "$d/profile"
"$cc" verify "$d/profile"
if [ -n "$elf" ]; then "$d/profile" "$elf" "$@"; exit 0; fi

# BLADETV1 has no names. Only label exact self-compiles, in declaration order.
for mode in dev release; do
    case $mode in dev) image=$bin/blade1 ;; release) image=$cc ;; esac
    "$cc" --internal-"$mode" src/*.blade -o "$d/self"
    cmp "$image" "$d/self" >&2
    "$d/profile" "$image" "$@" >"$d/$mode"
done
build_control "$cc" "$d/report" bench/report_driver.blade
"$d/report" labels "$label_dir" "$d/dev" "$d/release" "$@"
