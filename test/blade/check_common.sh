# Source from native checks. Unlike unit_common.sh, these helpers do not
# change the working directory or pick a compiler until explicitly called.

# These suites require a fresh bootstrap unless passed a build directory.
private_build() {
    set -eu
    export LC_ALL=C CDPATH=
    case $0 in */*) cd "${0%/*}/../.." ;; esac
    d=$(mktemp -d)
    trap 'rm -rf "$d"' 0
    trap 'exit 1' HUP INT TERM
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
