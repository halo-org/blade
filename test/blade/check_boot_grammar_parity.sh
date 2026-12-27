#!/bin/sh
# Cold x86-64 bootstrap and differential fixtures. Only POSIX sh, mkdir,
# rm, chmod, cmp, mktemp, cp, cat, grep and wc need to be on PATH.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
check_workspace
suite=test/blade/parity
checks=0 controls=0
built=
if [ "${1:-}" = --built ]; then built=${2:?missing bootstrap directory}; shift 2; fi
vector_runner=
if [ "${1:-}" = --runner ]; then vector_runner=$2; shift 2; fi
matrix=
if [ "${1:-}" = --matrix ]; then matrix=$2; shift 2; fi
case $#:${1-} in
    0:|1:cold|1:seed|1:lisp|1:boot|1:grammar|1:bootstrap) ;;
    *) printf "usage: %s [--built DIR] [cold|seed|lisp|boot|grammar|bootstrap]\n" "$0" >&2; exit 2;;
esac
fail() { printf 'parity: %s\n' "$*" >&2; exit 1; }
# Always check status separately from the output, even for rejected cases.
status() {
    want_status=$1; shift; actual_status=0
    "$@" >"$d/out" 2>"$d/err" || actual_status=$?
    if [ "$actual_status" != "$want_status" ]; then
        cat "$d/err" >&2
        fail "expected $want_status, got $actual_status: $*"
    fi
}
pass() {
    status "$@"
    [ ! -s "$d/err" ] || { cat "$d/err" >&2; fail "stderr: $*"; }
    checks=$((checks+1))
}
quiet() { pass "$@"; [ ! -s "$d/out" ] || fail "stdout: $*"; }
reject() { status "$@"; controls=$((controls+1)); }
rejected() {
    reject "$@"
    [ ! -s "$d/out" ] && [ ! -s "$d/err" ] || fail "unexpected diagnostic: $*"
}
bytes() {
    octets=$(printf '\\0%03o' "$@") || exit $?
    printf '%b' "$octets"
}
hex() (
    set -f; set --
    while IFS= read -r line || [ -n "$line" ]; do
        for word in ${line%%#*}; do
            case $word in *[!0-9A-Fa-f]*) fail "not hex: $word";; esac
            while [ -n "$word" ]; do
                [ "${#word}" -ge 2 ] || fail 'odd byte'
                rest=${word#??}; set -- "$@" "0x${word%"$rest"}"; word=$rest
            done
        done
    done
    [ "$#" -eq 0 ] || bytes "$@"
)
hex_text() {
    hex <<EOF
$1
EOF
}
# The full driver has already built both tiers from the same seed. Work
# on private copies so none of the mutation tests can affect that build.
if [ -n "$built" ]; then
    for file in hex0 asm0 lisp0 blade0 blade1 blade2 blade_rel blade_rel2; do
        [ -x "$built/$file" ] || fail "missing executable: $built/$file"
        cp "$built/$file" "$d/$file"
    done
else
    hex <seed/hex0.hex >"$d/hex0"
    chmod +x "$d/hex0"
fi
pass 0 "$d/hex0" <seed/hex0.hex; cmp "$d/out" "$d/hex0"
for file in asm0 lisp0; do
    case $file in
        asm0) pass 0 "$d/hex0" <seed/asm0.hex;;
        lisp0) pass 0 "$d/asm0" <lisp/lisp0.asm;;
    esac
    if [ -n "$built" ]; then cmp "$d/out" "$d/$file"
    else cp "$d/out" "$d/$file"; chmod +x "$d/$file"; fi
done
vm=$d/lisp0
if [ -z "$built" ]; then
    quiet 0 "$vm" boot/boot.lisp src/*.blade -o "$d/blade0"
    chmod +x "$d/blade0"
fi
quiet 0 "$vm" boot/boot.lisp "$d/alternate stage 0" src/*.blade
cmp "$d/blade0" "$d/alternate stage 0"
for mode in dev release; do
    case $mode in dev) name=blade1; again=blade2;; release) name=blade_rel; again=blade_rel2;; esac
    if [ -z "$built" ]; then
        quiet 0 "$d/blade0" "--mode=$mode" src/*.blade -o "$d/$name"
        quiet 0 "$d/$name" "--mode=$mode" src/*.blade -o "$d/$again"
    fi
    cmp "$d/$name" "$d/$again"
    quiet 0 "$d/$name" verify "$d/$again"
done
blade=$d/blade_rel
for host in blade1 blade2 blade_rel blade_rel2; do
    rm -f "$d/round"
    quiet 0 "$d/$host" --mode=dev src/*.blade -o "$d/round"
    cmp "$d/round" "$d/blade1"
    rm -f "$d/round"
    quiet 0 "$d/$host" --mode=release src/*.blade -o "$d/round"
    cmp "$d/round" "$blade"
done
for pair in blade0:blade1 blade0:blade_rel blade1:blade_rel; do
    expect_miss "collapsed tiers: $pair" cmp -s "$d/${pair%:*}" "$d/${pair#*:}"
done
for path in "$suite"/*.blade; do
    quiet 0 "$blade" check "$path"
    pass 0 "$blade" fmt "$path"; cmp "$path" "$d/out"
done
oracle=$d/oracle
quiet 0 "$blade" --mode=release "$suite/oracle.blade" -o "$oracle"
# The seed suite covers the 39 mnemonics, lisp_boot executes
# eight erased fixtures, and grammar_table reconstructs LL(1) tables.
# These additions cover the independent vectors and controls instead.
if [ -z "$matrix" ]; then
    matrix=$d/matrix
    "$blade" build src/std/encoding/io.blade src/std/system/fd_io.blade test/blade/support.blade \
        test/runner/process.blade test/runner/boot_files.blade test/runner/workspace.blade \
        test/runner/fixtures.blade test/runner/tree.blade test/runner/syntax.blade test/runner/parity/*.blade -o "$matrix"
fi
if [ -z "$vector_runner" ]; then vector_runner=$matrix; fi
native_section() {
    "$matrix" "parity-$1" "$d/$1-run" >"$d/totals"
    read -r positive negative <"$d/totals"
    checks=$((checks+positive))
    controls=$((controls+negative))
}
for section in seed lisp boot grammar bootstrap; do
    if [ "$#" = 0 ] || [ "$1" = "$section" ]; then
        case $section in
            seed|lisp|bootstrap) native_section "$section" ;;
            *) . "$suite/$section.sh" ;;
        esac
    fi
done
printf 'parity_checks=%d parity_controls=%d fixed_points=2\n' "$checks" "$controls"
