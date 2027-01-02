# Resolve relative tool directories before changing to the repository root.
# An empty PATH component denotes the caller's working directory too.
check_root() {
    export LC_ALL=C CDPATH=
    pending_path=$PATH: tool_path=
    while [ -n "$pending_path" ]; do
        component=${pending_path%%:*}; pending_path=${pending_path#*:}
        case $component in /*) ;; *) component=$PWD/$component ;; esac
        tool_path=${tool_path:+$tool_path:}$component
    done
    export PATH="$tool_path"
    levels=${1:-../..}
    case $0 in */*) cd "${0%/*}/$levels" ;; *) cd "$levels" ;; esac || exit $?
}

# A signal between mktemp and trap installation must not orphan a directory.
# Keep the parent interruptible, but finish capturing the name before exit.
check_workspace() {
    interrupted=0
    trap 'interrupted=1' HUP INT TERM
    d=$(trap '' HUP INT TERM; umask 077; mktemp -d "$@") || exit $?
    trap 'trap "" HUP INT TERM; wait; rm -rf "$d" || exit 1' 0
    trap 'exit 1' HUP INT TERM
    [ "$interrupted" -eq 0 ] || exit 1
}

# Pass the build directory as a single argument, including embedded spaces.
build_entry() (
    set +f
    "$1/blade_rel" --internal-release compiler/syntax/lex.blade compiler/syntax/parse.blade std/encoding/io.blade \
        std/system/fd_io.blade test/blade/support.blade test/runner/process.blade \
        test/runner/fixtures.blade test/runner/tree.blade test/runner/boot_files.blade \
        test/runner/workspace.blade test/runner/library.blade test/runner/entry/*.blade -o "$2"
)

run_entry() {
    build_entry "$bin" "$d/entry"
    "$d/entry" "$1" "$d/run" "$bin"
}

run_integration() {
    check_workspace
    "$1" --internal-release "$root"/std/encoding/io.blade "$root"/std/system/fd_io.blade \
        "$root"/test/blade/support.blade "$root"/test/runner/process.blade \
        "$root"/test/runner/integration/*.blade -o "$d/driver"
    "$1" verify "$d/driver"
    "$d/driver" "$root" "$d" "$@"
}
