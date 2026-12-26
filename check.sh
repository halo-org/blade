#!/bin/sh
# Usage: ./check.sh [--built DIR] [--full] [--external NAME]... [FILE|DIRECTORY]...
# Audit a closed set. External imports require explicit opt-in.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) root=$(cd "${0%/*}" && pwd) ;; *) root=$PWD ;; esac
tmp=
trap 'rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM
tmp=$(mktemp -d)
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
if [ -z "$build" ]; then
    case $tmp in /*) build=$tmp ;; *) build=$PWD/$tmp ;; esac
    "$root/bootstrap.sh" "$build"
else
    cmp "$build/blade1" "$build/blade2" >&2
    cmp "$build/blade_rel" "$build/blade_rel0" >&2
    cmp "$build/blade_rel" "$build/blade_rel2" >&2
fi

# Match the full size line in each document, including the combined seed.
grouped() {
    if [ "$1" -lt 1000 ]; then
        printf '%d' "$1"
    else
        grouped "$(($1 / 1000))"
        printf ',%03d' "$(($1 % 1000))"
    fi
}
blade=$build/blade_rel
seen=' '
proved=0
unproved=0
unproved_export=0
unproved_bounds=0
: >"$tmp/all-view"

# Require identical trust views and proof reports in both modes.
audit_pair() {
    "$blade" audit "$@" >"$tmp/view"
    "$build/blade1" audit "$@" >"$tmp/dev-view"
    cmp "$tmp/view" "$tmp/dev-view" >&2
}

check_group() {
    if [ "$core" = yes ]; then
        "$blade" check "$@"
        "$blade" core "$@"
    fi
    for file do
        "$blade" fmt "$file" >"$tmp/fmt"
        cmp "$file" "$tmp/fmt" >&2 || { rc=$?; echo "not canonical: $file" >&2; exit "$rc"; }
    done
    # Require closed evidence on both source groups during migration.
    if [ "$count" = 0 ]; then set -- --honest "$@"; fi
    audit_pair "$@"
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
    cat "$tmp/view" >>"$tmp/all-view"
    audit_pair --status "$@"
    summary=$(grep '^proved_clauses=' "$tmp/view")
    IFS='= ' read -r key p key u key e key b <<EOF
$summary
EOF
    for n in "$p" "$u" "$e" "$b"; do
        case $n in ''|*[!0-9]*|0?*) exit 1 ;; esac
    done
    [ "$summary" = "proved_clauses=$p unproved_clauses=$u unproved_export_clauses=$e unproved_bounds=$b" ]
    if [ "$count" = 0 ] && [ "$u:$e" != 0:0 ]; then
        echo "incomplete source proofs: $summary" >&2
        exit 1
    fi
    proved=$((proved + p))
    unproved=$((unproved + u))
    unproved_export=$((unproved_export + e))
    unproved_bounds=$((unproved_bounds + b))
}

if [ "$count" = 0 ]; then
    hex=$(wc -c <"$build/hex0")
    asm=$(wc -c <"$build/asm0")
    lisp=$(wc -c <"$build/lisp0")
    sizes="Seed bytes: hex0 $(grouped "$hex") + asm0 $(grouped "$asm")"
    sizes="$sizes = $(grouped "$((hex + asm))"). Lisp0: $(grouped "$lisp") bytes."
    for doc in "$root/README.md" "$root/docs/architecture.md"; do
        if ! recorded=$(grep '^Seed bytes:' "$doc") || [ "$recorded" != "$sizes" ]; then
            printf '%s: expected %s\n' "$doc" "$sizes" >&2
            exit 1
        fi
    done
    # Keep each closed group within the compiler's file limit.
    for dir in "$root/src" "$root/src/std"; do
        set --
        for path in "$dir"/*.blade; do
            if [ -f "$path" ]; then set -- "$@" "$path"; fi
        done
        if [ "$dir" = "$root/src" ] || [ "$#" -gt 0 ]; then check_group "$@"; fi
    done
else
    set --
    while IFS= read -r file; do set -- "$@" "$file"; done <"$tmp/files"
    check_group "$@"
fi
printf 'proved_clauses=%d unproved_clauses=%d unproved_export_clauses=%d unproved_bounds=%d\n' \
    "$proved" "$unproved" "$unproved_export" "$unproved_bounds" >&2
cat "$tmp/all-view"
