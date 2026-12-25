#!/bin/sh
# Usage: ./check.sh [--built DIR] [--full] [--external NAME]... [FILE|DIRECTORY]...
# Audit a closed set. External imports require explicit opt-in.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) root=$(cd "${0%/*}" && pwd) ;; *) root=$PWD ;; esac
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM
external=' '
core=yes
build=
# Keep one path per line. Don't descend through directory symlinks.
record() {
    case $1 in *'
'*) echo 'newline in source path' >&2; exit 1;; esac
    printf '%s\n' "$1" >>"$tmp/files"
    count=$((count+1))
}
walk() {
    for path in "$1"/*; do
        if [ -d "$path" ]; then
            if [ ! -L "$path" ]; then walk "$path"; fi
        elif [ -f "$path" ]; then
            case $path in *.blade) record "$path";; esac
        fi
    done
}
count=0
while [ "$#" -gt 0 ]; do
    case $1 in
        --built) shift; build=${1:?missing bootstrap directory} ;;
        --full) core=no ;;
        --external)
            shift
            case ${1:?missing module name} in *[[:space:]]*) exit 1;; esac
            external="$external$1 " ;;
        -*) echo "unknown option: $1" >&2; exit 1 ;;
        *) if [ -d "$1" ]; then
               start=$count
               walk "$1"
               if [ "$start" = "$count" ]; then echo "no Blade files in $1" >&2; exit 1; fi
           else record "$1"; fi ;;
    esac
    shift
done
if [ "$count" = 0 ]; then walk "$root/src"; fi
while IFS= read -r file; do set -- "$@" "$file"; done <"$tmp/files"
if [ -z "$build" ]; then
    build=$tmp
    "$root/bootstrap.sh" "$build"
else
    cmp "$build/blade1" "$build/blade2" >&2
    cmp "$build/blade_rel" "$build/blade_rel2" >&2
fi
blade=$build/blade_rel
if [ "$core" = yes ]; then
    "$blade" check "$@"
    "$blade" core "$@"
fi
for file do
    "$blade" fmt "$file" >"$tmp/fmt"
    cmp "$file" "$tmp/fmt" >&2 || { echo "not canonical: $file" >&2; exit 1; }
done
"$blade" audit "$@" >"$tmp/view"
# Require identical compact headers, invariants and trust in both modes.
"$build/blade1" audit "$@" >"$tmp/dev-view"
cmp "$tmp/view" "$tmp/dev-view" >&2
seen=' '
while read -r tag name rest; do
    case $tag in
        module)
            case $seen in *" $name "*) echo "duplicate module: $name" >&2; exit 1;; esac
            seen="$seen$name " ;;
        trust)
            while :; do
                case $rest in *'(external '*) rest=${rest#*'(external '};; *) break;; esac
                dep=${rest%%')'*}
                case $external in
                    *" $dep "*) ;;
                    *) echo "missing import: $dep" >&2; exit 1;;
                esac
                rest=${rest#*')'}
            done ;;
    esac
done <"$tmp/view"
# Keep stdout byte-identical to the public trust view.
"$blade" audit --status "$@" >"$tmp/status"
"$build/blade1" audit --status "$@" >"$tmp/dev-status"
cmp "$tmp/status" "$tmp/dev-status" >&2
grep '^proved_clauses=' "$tmp/status" >&2
cat "$tmp/view"
