#!/bin/sh
# After ./bootstrap.sh build. Emit and inspect the guest, never execute it on the host.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; *) cd ../.. ;; esac
D=${1:-build}
source=examples/unikernel/metal.blade
image=$D/metal.elf
cmp "$D/blade1" "$D/blade2"
cmp "$D/blade_rel" "$D/blade_rel2"
"$D/blade_rel" check "$source"
bad=$(mktemp)
trap 'rm -f "$bad"' 0
"$D/blade_rel" fmt "$source" >"$bad"; cmp "$bad" "$source"
"$D/blade_rel" audit "$source" >"$D/metal.audit"
for name in Multiboot2 LongMode CR3 GDT IDT COM1 VGA Host; do
    grep -Fq "(axiom $name " "$D/metal.audit"
    grep -q "^trust Metal .*Metal[.]$name" "$D/metal.audit"
done
"$D/blade1" --mode=dev "$source" -o "$D/metal-dev"
"$D/blade_rel" --mode=release "$source" -o "$D/metal"
"$D/metal" >"$image"
"$D/metal-dev" >"$bad"; cmp "$bad" "$image"
[ "$(wc -c <"$image")" -eq 24576 ]
"$D/metal" "$image"
"$D/metal-dev" "$image"

"$D/blade1" --mode=dev test/blade/image_fixture.blade -o "$D/image-fixture"
count=0
reject() {
    status=0
    "$D/metal" "$bad" || status=$?
    if [ "$status" != "$1" ]; then
        printf 'expected rejection %s, got %d for %s\n' "$1" "$status" "$2" >&2
        exit 1
    fi
    count=$((count + 1))
}
change() {
    "$D/image-fixture" "$(($1))" "$((0x$2))" <"$image" >"$bad"
    reject 4 "$1"
}
"$D/image-fixture" 24575 <"$image" >"$bad"; reject 3 short
"$D/image-fixture" 24577 <"$image" >"$bad"; reject 3 long
# ELF ident, machine, entry, program count, segment flags and sizes.
for pos in 0 4 18 24 56 68 104 124 152 160; do change "$pos" ff; done
# Multiboot2 magic, architecture, length, checksum, entry tag and end tag.
for pos in 192 196 200 204 208 216 228; do change "$pos" ff; done
# CR3 load, EFER, CR0, far transfer, IDTR fetch, VGA, UART and trap target.
for pos in 0x11c 0x12c 0x138 0x141 0x213 0x219 0x229 0x26c 0x400; do change "$pos" ff; done
# Invalid root, extra PML4 entry, wrong PDPT, huge PD leaf and stray alias.
change 0x1000 00; change 0x1008 03; change 0x2001 40; change 0x3000 83; change 0x4000 01
# Cached VGA, writable code, executable table/stack, mapped stack guard.
change 0x45c0 03; change 0x4800 03; change 0x480f 00; change 0x4857 00; change 0x4830 03
# GDT, GDTR, IDTR, gate selector and the last IDT reserved byte.
change 0x80d 00; change 0x818 00; change 0x820 00; change 0x5002 00; change 0x5fff 01
printf 'image_bytes=24576 paging_entries=2048 idt_gates=256 axioms=8 rejected=%d checks=%d\n' \
    "$count" "$((2048 + 256 + 8 + count))"
