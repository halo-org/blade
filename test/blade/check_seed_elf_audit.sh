#!/bin/sh
# Run after ./bootstrap.sh build. Even an empty PATH suffices here.
set -efu
export CDPATH= LC_ALL=C
case $0 in */*) cd "${0%/*}/../.." ;; *) cd ../.. ;; esac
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
# Invalidate previous products without requiring rm on PATH.
for tier in dev release; do
    case $tier in dev) cc=$d/blade1 ;; release) cc=$d/blade_rel ;; esac
    image=$d/seed-elf-$tier
    if [ -e "$image" ]; then : >"$image"; fi
    "$cc" "--mode=$tier" "$src" -o "$image"
    [ -s "$image" ] && [ -x "$image" ] || exit 1
done
dev=$(audit "$d/seed-elf-dev")
release=$(audit "$d/seed-elf-release")
[ -n "$dev" ] && [ "$dev" = "$release" ] || {
    printf '%s\n' 'seed ELF audit: dev and release output differ or are empty' >&2
    exit 1
}
# Require exactly one positive count per field in the auditor's order.
set -- hex0_stack asm0_stack lisp0_guard lisp0_stack_ceiling seed_elf_states seed_elf_checks seed_elf_controls
while IFS= read -r line; do
    [ "$#" -gt 0 ] || exit 1
    value=${line#*=}
    case $value in ''|0*|*[!0-9]*) exit 1 ;; esac
    [ "$line" = "$1=$value" ]
    shift
done <<EOF
$release
EOF
[ "$#" -eq 0 ]
printf '%s\n' "$release"
