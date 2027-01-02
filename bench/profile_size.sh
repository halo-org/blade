#!/bin/sh
# Label self-compiled images only. Never execute an input ELF.
set -eu
caller=$PWD
case $0 in */*) . "${0%/*}/metrics.sh" ;; *) . ./metrics.sh ;; esac
bench_root
bin=build label_dir=build elf=
case ${1:-} in
    -h|--help) help_only profile_size "$#" ;;
    ''|--all) ;;
    -*) help_page profile_size 1 >&2 ;;
    *)
        case $1 in /*) path=$1 ;; *) path=$caller/$1 ;; esac
        if [ -d "$path" ]; then bin=$path; label_dir=$1
        elif [ -f "$path" ] && [ -r "$path" ]; then elf=$path
        else printf 'Cannot read ELF: %s\n' "$1" >&2; exit 2; fi
        shift ;;
esac
case $#:${1:-} in 0:|1:--all) ;; *) help_page profile_size 1 >&2 ;; esac
cc=$bin/blade_rel
[ -f "$cc" ] && [ -x "$cc" ] || { echo "Run ./bootstrap.sh $label_dir first" >&2; exit 1; }
check_workspace "$bin/profile.XXXXXXXX"
"$cc" --internal-release --nonfunc bench/elf_profile.blade -o "$d/profile"
"$cc" verify "$d/profile"
if [ -n "$elf" ]; then "$d/profile" "$elf" "$@"; exit 0; fi

# BLADETV1 has no names. Only label exact self-compiles, in declaration order.
for mode in dev release; do
    case $mode in dev) image=$bin/blade1 ;; release) image=$cc ;; esac
    "$cc" --internal-"$mode" compiler/*/*.blade -o "$d/self"
    cmp "$image" "$d/self" >&2
    "$d/profile" "$image" "$@" >"$d/$mode"
done
build_control "$cc" "$d/report" bench/report_driver.blade
"$d/report" labels "$label_dir" "$d/dev" "$d/release" "$@"
