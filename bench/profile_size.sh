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

# BLADETV1 has no names. Only label exact self-compiles, in declaration order.
for mode in dev release; do
    case $mode in dev) image=$bin/blade1 ;; release) image=$cc ;; esac
    "$cc" --internal-"$mode" src/*.blade -o "$tmp/self"
    cmp "$image" "$tmp/self" >&2
    "$tmp/profile" "$image" "$@" >"$tmp/$mode"
done
build_control "$cc" "$tmp/report" bench/report_driver.blade
"$tmp/report" labels "$label_dir" "$tmp/dev" "$tmp/release" "$@"
