#!/bin/sh
# Run from any directory. The only external utilities after bootstrap are
# mkdir and rm; the checker reads the stage-0 ELF, never executes it.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../..";; *) cd ../..;; esac
boot=boot/boot.lisp
listing=
if [ "${1:-}" = --list ]; then listing=--list; shift; fi
if [ "$#" -ne 0 ]; then
    if [ "$#" -ne 2 ] || [ "$1" != --boot ]; then
        printf 'usage: %s [--list] [--boot boot/boot.lisp]\n' "$0" >&2
        exit 2
    fi
    boot=$2
fi
for name in arena lex parse fmt check mir vcgen kernel solver opt x64 elf64 tval direct wasm32 main; do
    [ -f "src/$name.blade" ] || { printf 'missing compiler module: %s\n' "$name" >&2; exit 1; }
done
blade=build/blade_rel
if [ ! -x "$blade" ] || [ ! -x build/lisp0 ]; then ./bootstrap.sh build; fi
umask 077
d=build/contracts.$$
# Defer interruption until mkdir succeeds. Never remove a preexisting path.
interrupted=no
trap 'interrupted=yes' HUP INT TERM
mkdir "$d"
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
[ "$interrupted" = no ]
set -- src/*.blade
"$blade" core "$@"
"$blade" audit "$@" >"$d/view"
while IFS= read -r line; do
    case $line in
        *'(external '*|*'(ambiguous '*) echo 'open compiler imports' >&2; exit 1 ;;
    esac
done <"$d/view"
compile() {
    "$blade" --mode=release src/lex.blade src/parse.blade src/fmt.blade \
        test/blade/support.blade test/blade/contract_source.blade \
        test/blade/contract_budgets.blade test/blade/contract_stack.blade \
        "$1" -o "$2"
}
compile test/blade/check_contracts.blade "$d/check"
# Always rebuild from precisely this ordered list, even with a warm bootstrap.
build/lisp0 "$boot" "$@" -o "$d/blade0"
"$d/check" $listing "$d/blade0" "$@"

# Use the real CLI on formatted exports. Keep the code bytes identical
# between the positive control and the inflated stack/irrelevant post tests.
probe() {
    printf '(module Probe (export pass) (import) (fn pass (params (n u64)) u64 (bounds (stack %s) (steps 32)) %s (body (return n))))\n' \
        "$1" "$2" >"$d/raw"
    "$blade" fmt "$d/raw" >"$d/probe.blade"
}
reject() {
    expected=$1
    shift
    status=0
    "$@" >"$d/out" 2>"$d/error" || status=$?
    if [ "$status" -ne "$expected" ]; then
        printf 'contract control: expected exit %s, got %s\n' "$expected" "$status" >&2
        exit 1
    fi
}
valid='(spec (ensures (== result n)))'
probe 16 "$valid"
"$blade" audit "$d/probe.blade" >/dev/null
build/lisp0 "$boot" "$@" "$d/probe.blade" -o "$d/control"
"$d/check" "$d/control" "$@" "$d/probe.blade" >/dev/null
# Test the verifier independently of contract parsing. Require the intended
# rejection, not a trap, input error, or a different downstream stack peak.
compile test/blade/contract_controls.blade "$d/mutate"
for fault in heap steps frame join unaligned negative misaligned; do
    case $fault in
        heap) expected_reason='main mmap budget' ;;
        steps) expected_reason='step ceiling' ;;
        frame) expected_reason='stack mismatch' ;;
        join) expected_reason='unbalanced CFG join' ;;
        negative|misaligned) expected_reason='invalid RSP adjustment' ;;
        unaligned) expected_reason='not an instruction boundary' ;;
    esac
    reject 1 "$d/mutate" "$fault" "$d/control" "$@" "$d/probe.blade"
    IFS= read -r why <"$d/error"
    [ "$why" = "contracts: $expected_reason" ] || {
        printf 'unexpected %s diagnostic: %s\n' "$fault" "$why" >&2
        exit 1
    }
done
probe 24 "$valid"
reject 1 "$d/check" "$d/control" "$@" "$d/probe.blade"
IFS= read -r why <"$d/error"
[ "$why" = 'contracts: stack mismatch' ]
probe 16 '(spec (requires true) (ensures (> ghost 0)))'
reject 1 "$d/check" "$d/control" "$@" "$d/probe.blade"
IFS= read -r why <"$d/error"
[ "$why" = 'contracts: pass' ]
probe 16 ''
"$blade" audit "$d/probe.blade" >/dev/null
"$d/check" "$d/control" "$@" "$d/probe.blade" >/dev/null
for spec in '(spec (ensures (== result result)))' '(spec (requires false) (ensures (== result n)))' \
    '(spec (requires true) (ensures (== n n)))' \
    '(spec (requires true) (ensures (or (> result n) (not (> result n)))))'; do
    probe 16 "$spec"
    reject 4 "$blade" audit "$d/probe.blade"
done
printf 'contract_negative_controls=13\n'
