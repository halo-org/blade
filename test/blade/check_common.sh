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
    case $0 in */*) cd "${0%/*}/../.." ;; *) cd ../.. ;; esac || exit $?
}

# A signal between mktemp and trap installation must not orphan a directory.
# Keep the parent interruptible, but finish capturing the name before exit.
check_workspace() {
    interrupted=0
    trap 'interrupted=1' HUP INT TERM
    d=$(trap '' HUP INT TERM; umask 077; mktemp -d "$@") || exit $?
    trap 'trap "" HUP INT TERM; rm -rf "$d" || exit 1' 0
    trap 'exit 1' HUP INT TERM
    [ "$interrupted" -eq 0 ] || exit 1
}

# Check the requested exit code independently in both verifier images.
verify_both() (
    for verifier in "$bin/blade1" "$bin/blade_rel"; do
        rc=0
        "$verifier" verify "$2" || rc=$?
        if [ "$rc" -ne "$1" ]; then
            echo "$verifier verify $2: expected $1, got $rc" >&2
            if [ "$rc" -eq 0 ]; then exit 1; fi
            exit "$rc"
        fi
    done
)

# Keep NUL bytes out of shell variables. Check the encoder separately from
# the write so a failed substitution cannot look like a valid empty prefix.
write_words() {
    for word do
        octets=$(printf '\\0%03o' "$((word & 255))" "$(((word >> 8) & 255))" \
            "$(((word >> 16) & 255))" "$(((word >> 24) & 255))") || exit $?
        printf '%b' "$octets" || exit $?
    done
}

# A dangling symlink still counts as a published output.
no_output() { [ ! -e "$1" ] && [ ! -L "$1" ]; }

# Check cleanup even inside a function called on the left of ||, where
# errexit is disabled. Never mistake a cleanup error for a compiler exit.
clear_output() {
    if ! no_output "$1"; then
        rm -f "$1" || exit $?
        no_output "$1" || exit 1
    fi
}

# Usage: fresh_build OUTPUT COMPILER [ARGS...]. A successful but empty
# build must not pass cmp or let a negative verifier test reuse old bytes.
fresh_build() {
    fresh_image=$1; shift
    clear_output "$fresh_image"
    "$@" -o "$fresh_image" || return $?
    [ -f "$fresh_image" ] && [ -s "$fresh_image" ] && [ ! -L "$fresh_image" ] || {
        printf 'missing build output: %s\n' "$fresh_image" >&2
        exit 1
    }
}

# Pass the build directory as a single argument, including embedded spaces.
build_entry() (
    set +f
    "$1/blade_rel" build src/lex.blade src/parse.blade src/std/encoding/io.blade \
        src/std/system/fd_io.blade test/blade/support.blade test/runner/process.blade \
        test/runner/fixtures.blade test/runner/tree.blade test/runner/boot_files.blade \
        test/runner/workspace.blade test/runner/library.blade test/runner/entry/*.blade -o "$2"
)

run_entry() {
    build_entry "$bin" "$d/entry"
    "$d/entry" "$1" "$d/run" "$bin"
}
