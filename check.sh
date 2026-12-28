#!/bin/sh
# Usage: ./check.sh [--built DIR] [--full] [--external NAME]... [FILE|DIRECTORY]...
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) root=$(cd "${0%/*}" && pwd) ;; *) root=$PWD ;; esac
. "$root/test/blade/check_common.sh"
check_workspace
build= flag= mode=core external=' '
for item do
    shift
    case $flag:$item in
        --built:*) build=${item:?missing bootstrap directory} ;;
        --external:*)
            case ${item:?missing module name} in *[[:space:]]*) exit 1;; esac
            external="$external$item " ;;
        :--built|:--external) flag=$item; continue ;;
        :--full) mode=full ;;
        :-*) echo "unknown option: $item" >&2; exit 1 ;;
        *) set -- "$@" "$item" ;;
    esac
    flag=
done
case $flag in
    --built) echo 'missing bootstrap directory' >&2; exit 2 ;;
    --external) echo 'missing module name' >&2; exit 2 ;;
esac
case $d in /*) ;; *) d=$PWD/$d ;; esac
if [ -z "$build" ]; then
    build=$d
    "$root/bootstrap.sh" "$build"
else
    # Establish the supplied fixed points before executing any supplied compiler.
    cmp "$build/blade1" "$build/blade2" >&2
    cmp "$build/blade_rel" "$build/blade_rel0" >&2
    cmp "$build/blade_rel" "$build/blade_rel2" >&2
    case $build in /*) ;; *) build=$PWD/$build ;; esac
fi
(cd "$root" && build_entry "$build" "$d/entry")
"$d/entry" check "$build" "$root" "$mode" "$external" "$@"
