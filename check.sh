#!/bin/bash
# Usage: ./check.sh [--built DIR] [--full] [--external NAME]... [FILE|DIRECTORY]...
# Audit a closed set. External imports require explicit opt-in.
set -euo pipefail
export LC_ALL=C CDPATH=
case $0 in */*) root=$(cd -- "${0%/*}" && pwd) ;; *) root=$PWD ;; esac
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
shopt -s globstar nullglob
files=()
external=' '
core=yes
build=
while (($#)); do
    case $1 in
        --built) shift; build=${1:?missing bootstrap directory} ;;
        --full) core=no ;;
        --external)
            shift
            [[ ${1:?missing module name} != *[[:space:]]* ]] || exit 1
            external+="$1 " ;;
        -*) echo "unknown option: $1" >&2; exit 1 ;;
        *) if [[ -d $1 ]]; then
               paths=("$1"/**/*.blade)
               if (( ! ${#paths[@]} )); then echo "no Blade files in $1" >&2; exit 1; fi
               files+=("${paths[@]}")
           else files+=("$1"); fi ;;
    esac
    shift
done
if (( ! ${#files[@]} )); then files=("$root"/src/**/*.blade); fi
if [[ -z $build ]]; then
    build=$tmp
    "$root/bootstrap.sh" "$build"
else
    cmp "$build/blade1" "$build/blade2" >&2
    cmp "$build/blade_rel" "$build/blade_rel2" >&2
fi
blade=$build/blade_rel
if [[ $core == yes ]]; then
    "$blade" check "${files[@]}"
    "$blade" core "${files[@]}"
fi
for file in "${files[@]}"; do
    "$blade" fmt "$file" >"$tmp/fmt"
    cmp "$file" "$tmp/fmt" >&2 || { echo "not canonical: $file" >&2; exit 1; }
done
"$blade" audit "${files[@]}" >"$tmp/view"
# Require identical compact headers, invariants and trust in both modes.
"$build/blade1" audit "${files[@]}" >"$tmp/dev-view"
cmp "$tmp/view" "$tmp/dev-view" >&2
seen=' '
missing='[(]external ([^)]+)[)]'
while read -r tag name rest; do
    case $tag in
        module)
            if [[ $seen == *" $name "* ]]; then echo "duplicate module: $name" >&2; exit 1; fi
            seen+="$name " ;;
        trust)
            while [[ $rest =~ $missing ]]; do
                dep=${BASH_REMATCH[1]}
                if [[ $external != *" $dep "* ]]; then echo "missing import: $dep" >&2; exit 1; fi
                rest=${rest#*\)}
            done ;;
    esac
done <"$tmp/view"
printf '%s\n' "$(<"$tmp/view")"
