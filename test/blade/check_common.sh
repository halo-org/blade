# Source from native checks. Unlike unit_common.sh, these helpers do not
# change the working directory or pick a compiler until explicitly called.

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

# These suites require a fresh bootstrap unless passed a build directory.
private_build() {
    set -eu
    check_root
    check_workspace
    bin=${1:-$d/build}
    if [ "$#" -eq 0 ]; then ./bootstrap.sh "$bin"; fi
    cc=$bin/blade_rel
}

# Filter canonical source on stdin. Change exactly one named cost, leaving
# the rest of the bounds (including any heap clause) and body untouched.
lower_bound() (
    active=no changed=0
    while IFS= read -r line; do
        case $line in
            "  (fn $1"|"  (fn $1 "*) active=yes ;;
            '  (fn '*) active=no ;;
            '    (bounds '*)
                if [ "$active" = yes ]; then
                    tail=${line#*"($2 "}
                    value=${tail%%")"*}
                    [ "$value" -gt 0 ] || exit 1
                    line=${line%"$tail"}$((value - 1))${tail#"$value"}
                    changed=$((changed + 1))
                    active=no
                fi ;;
        esac
        printf '%s\n' "$line"
    done
    [ "$changed" -eq 1 ] || { echo "expected one $2 bound for $1" >&2; exit 1; }
)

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

# An invalid native image is diagnostic input for Dev verify, never a
# Release artifact. Check both first publication and replacement of an
# existing executable. Use the same explicit inputs on both attempts.
reject_release() (
    compiler=$1 dest=$2
    shift 2
    clear_output "$dest"
    for alias in build --mode=release; do
        for state in absent existing; do
            if [ "$state" = existing ]; then
                cp "$compiler" "$dest" || exit $?
            fi
            status=0
            "$compiler" "$alias" "$@" -o "$dest" 2>"$dest.err" || status=$?
            if [ "$status" != 8 ] || ! grep -Fq 'error[E008]: ELF verification failed' "$dest.err"; then
                cat "$dest.err" >&2
                echo "expected Release audit rejection, got $status: $*" >&2
                exit 1
            fi
            if [ "$state" = existing ]; then
                cmp "$compiler" "$dest" || exit $?
                clear_output "$dest"
            else
                no_output "$dest" || exit 1
            fi
        done
    done
    cat "$dest.err" >&2
)

# Only status 1 means different files (cmp) or no match (grep).
# Neither an unreadable input nor a missing tool satisfies a control.
expect_miss() (
    reason=$1
    shift
    rc=0
    "$@" || rc=$?
    case $rc in
        1) ;;
        0) printf '%s\n' "$reason" >&2; exit 1 ;;
        *) printf 'unexpected status %d: %s\n' "$rc" "$*" >&2; exit "$rc" ;;
    esac
)

# A substitution inside [ ... ] would lose the producer's exit status.
expect_output() (
    want=$1
    shift
    got=$("$@") || exit $?
    [ "$got" = "$want" ] || {
        printf 'expected %s, got %s: %s\n' "$want" "$got" "$*" >&2
        exit 1
    }
)

check_ct_metadata() (
    functions=$(grep -c '^  (fn ' "$1") || exit $?
    expect_output "$functions" grep -Fxc '    (meta ct true)' "$1"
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

# CLI sweeps need a closed program, but report only the requested module.
# The caller puts its file first and supplies cc, action, file and view.
cli_module() {
    if [ "$action" = check ]; then exec "$cc" check "$@"; fi
    "$cc" audit "$@" >"$view" || exit $?
    read -r head module <"$file" || exit 1
    while IFS= read -r line; do
        case $line in "pure $module"|"pure $module "*) ;; 'pure '*) continue ;; esac
        printf '%s\n' "$line" || exit $?
        case $line in "trust $module") exit 0 ;; 'trust '*) exit 1 ;; esac
    done <"$view"
    exit 1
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

# Write binary mutations without a pipeline that masks a failed printf.
patch_bytes() {
    printf '%b' "$3" >"$d/patch" || exit $?
    [ -s "$d/patch" ] || exit 1
    dd if="$d/patch" of="$1" bs=1 seek="$2" conv=notrunc 2>/dev/null || exit $?
}

expect_status() {
    check_want=$1 check_got=0; shift
    "$@" || check_got=$?
    if [ "$check_got" -ne "$check_want" ]; then
        printf 'expected exit %d, got %d: %s\n' "$check_want" "$check_got" "$*" >&2
        return 1
    fi
}

# Generic type and function controls use the same bad input and output names.
reject_generic() {
    expect_status "$@" >"$d/out" 2>"$d/err" && no_output "$d/rejected" || {
        cat "$d/bad" "$d/out" "$d/err" >&2
        exit 1
    }
}
