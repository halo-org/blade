#!/bin/sh
# Cold x86-64 bootstrap and differential fixtures. Only POSIX sh, mkdir,
# rm, chmod, cmp, mktemp, cp, cat, grep and wc need to be on PATH.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../..";; esac
umask 077
d=$(mktemp -d)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
suite=test/blade/parity
checks=0 controls=0
case $#:${1-} in
    0:|1:cold|1:seed|1:lisp|1:boot|1:grammar|1:bootstrap) ;;
    *) printf "usage: %s [cold|seed|lisp|boot|grammar|bootstrap]\n" "$0" >&2; exit 2;;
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
bytes() { printf '%b' "$(printf '\\0%03o' "$@")"; }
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
# Rebuild from the raw seed rather than using the host bootstrap driver.
hex <seed/hex0.hex >"$d/hex0"
chmod +x "$d/hex0"
pass 0 "$d/hex0" <seed/hex0.hex; cmp "$d/out" "$d/hex0"
pass 0 "$d/hex0" <seed/asm0.hex; cp "$d/out" "$d/asm0"; chmod +x "$d/asm0"
pass 0 "$d/asm0" <lisp/lisp0.asm; cp "$d/out" "$d/lisp0"; chmod +x "$d/lisp0"
vm=$d/lisp0
quiet 0 "$vm" boot/boot.lisp src/*.blade -o "$d/blade0"
chmod +x "$d/blade0"
quiet 0 "$vm" boot/boot.lisp "$d/alternate stage 0" src/*.blade
cmp "$d/blade0" "$d/alternate stage 0"
for mode in dev release; do
    case $mode in dev) name=blade1; again=blade2;; release) name=blade_rel; again=blade_rel2;; esac
    quiet 0 "$d/blade0" "--mode=$mode" src/*.blade -o "$d/$name"
    quiet 0 "$d/$name" "--mode=$mode" src/*.blade -o "$d/$again"
    cmp "$d/$name" "$d/$again"
    quiet 0 "$d/$name" verify "$d/$again"
done
blade=$d/blade_rel
for host in blade1 blade2 blade_rel blade_rel2; do
    quiet 0 "$d/$host" --mode=dev src/*.blade -o "$d/round"
    cmp "$d/round" "$d/blade1"
    quiet 0 "$d/$host" --mode=release src/*.blade -o "$d/round"
    cmp "$d/round" "$blade"
done
for pair in blade0:blade1 blade0:blade_rel blade1:blade_rel; do
    if cmp -s "$d/${pair%:*}" "$d/${pair#*:}"; then fail "collapsed tiers: $pair"; fi
done
for path in "$suite"/*.blade; do
    quiet 0 "$blade" check "$path"
    pass 0 "$blade" fmt "$path"; cmp "$path" "$d/out"
done
oracle=$d/oracle
quiet 0 "$blade" --mode=release "$suite/oracle.blade" -o "$oracle"
# check_seed already covers the 39 mnemonics, check_lisp_boot executes
# eight erased fixtures, and check_grammar_table reconstructs LL(1) tables.
# These additions cover the independent vectors and controls instead.
for section in seed lisp boot grammar bootstrap; do
    if [ "$#" = 0 ] || [ "$1" = "$section" ]; then
        . "$suite/$section.sh"
    fi
done
printf 'parity_checks=%d parity_controls=%d fixed_points=2\n' "$checks" "$controls"
