#!/bin/sh
# Run after ./bootstrap.sh build. Even an empty PATH suffices here.
set -efu
export CDPATH= LC_ALL=C
case $0 in */*) cd "${0%/*}/../.." ;; esac
d=${1:-build}
src=test/blade/seed_elf_audit.blade
if [ "$#" -gt 1 ] || [ ! -x "$d/blade1" ] || [ ! -x "$d/blade_rel" ]; then
    printf '%s\n' 'usage: check_seed_elf_audit.sh [bootstrap-directory]' >&2
    exit 1
fi

# The only inputs to the native auditor are these three byte streams.
# The reference static analysis covers hex0 and asm0 (16392 and 56 B).
# Assembling fib.asm and lisp0.asm touches 48 B, less than the static bound.
# Lisp0 itself recurses; report its guarded ceiling separately.
audit() {
    "$1" <"$d/hex0" 3<"$d/asm0" 4<"$d/lisp0"
}
"$d/blade1" --mode=dev "$src" -o "$d/seed-elf-dev"
"$d/blade_rel" --mode=release "$src" -o "$d/seed-elf-release"
dev=$(audit "$d/seed-elf-dev")
release=$(audit "$d/seed-elf-release")
[ -n "$dev" ] && [ "$dev" = "$release" ] || {
    printf '%s\n' 'seed ELF audit: dev and release output differ or are empty' >&2
    exit 1
}
printf '%s\n' "$release"
