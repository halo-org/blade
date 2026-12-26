#!/bin/sh
# After ./bootstrap.sh build. Emit and inspect the guest, never execute it on the host.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; *) cd ../.. ;; esac
D=${1:-build}
cc=$D/blade_rel
core=examples/unikernel/image.blade
adapter=examples/unikernel/metal.blade
fixture=test/blade/image_fixture.blade
image=$D/metal.elf
cmp "$D/blade1" "$D/blade2"
cmp "$D/blade_rel" "$D/blade_rel2"
"$cc" check "$core" "$adapter"
d=$(mktemp -d "$D/metal.XXXXXXXX")
trap 'rm -rf "$d"' 0
bad=$d/bad
for file in "$core" "$adapter" "$fixture"; do
    "$cc" fmt "$file" >"$bad"
    cmp "$bad" "$file"
done
"$cc" audit --sans-io MetalImage "$core" "$adapter" >"$D/metal.audit"
grep -Fxq 'trust MetalImage' "$D/metal.audit"
closure='sans-io MetalImage'
for name in emit headers tables boot32 port code64 build-image word \
            valid-headers valid-pages valid-tables inspect-image; do
    closure="$closure MetalImage.$name"
done
grep -Fxq "$closure" "$D/metal.audit"
for name in Multiboot2 LongMode CR3 GDT IDT COM1 VGA Host; do
    grep -Fq "(axiom $name " "$D/metal.audit"
    grep -q "^trust Metal .*Metal[.]$name" "$D/metal.audit"
done
# Check costs in both modes and audit the two host builds that use
# the verifier's instruction set. Compare raw Release output as well.
set -- --nonfunc --sans-io MetalImage "$core" "$adapter"
"$D/blade1" --mode=dev "$@" -o "$D/metal-dev"
"$cc" --mode=release "$@" -o "$D/metal"
"$cc" build "$@" -o "$d/audited"
"$cc" build "$core" "$adapter" -o "$d/plain"
cmp "$d/plain" "$d/audited"
for verifier in "$D/blade1" "$D/blade_rel"; do
    "$verifier" verify "$D/metal-dev"
    "$verifier" verify "$d/audited"
done
"$D/metal" >"$image"
[ "$(wc -c <"$image")" -eq 24576 ]
for host in "$D/metal-dev" "$d/audited"; do
    "$host" >"$bad"
    cmp "$bad" "$image"
    "$host" "$image"
done
"$D/metal" "$image"

# Lower one actual declaration, not the output ELF. A stack shortfall is
# diagnosed by TVal; steps and cumulative allocation by --nonfunc.
undercut() (
    selected=0
    while IFS= read -r line; do
        case $line in
            "  (fn $1 "*) selected=1 ;;
            *"($2 "*)
                if [ "$selected" = 1 ]; then
                    tail=${line#*"($2 "}
                    value=${tail%%)*}
                    line="${line%%"($2 "*}($2 $((value - $3))${tail#"$value"}"
                    selected=2
                fi ;;
        esac
        printf '%s\n' "$line"
    done
    [ "$selected" = 2 ]
)
undercut emit stack 8 <"$core" >"$d/small.blade"
"$D/blade1" --mode=dev --nonfunc --sans-io MetalImage "$d/small.blade" "$adapter" -o "$d/small"
status=0
"$cc" verify "$d/small" || status=$?
[ "$status" = 8 ]
for budget in heap steps; do
    undercut main "$budget" 1 <"$adapter" >"$d/small.blade"
    expected=52
    if [ "$budget" = steps ]; then expected=53; fi
    status=0
    "$cc" --mode=release --nonfunc --sans-io MetalImage "$core" "$d/small.blade" \
        -o "$d/rejected" 2>"$d/log" || status=$?
    [ "$status" = "$expected" ] && [ ! -f "$d/rejected" ] || exit 1
    grep -q "^$budget budget: main" "$d/log"
done

# The core may not regain raw memory access, even in a private helper.
while IFS= read -r line; do
    printf '%s\n' "$line"
    case $line in
        '  (import)')
            printf '%s\n' '  (fn alias (params (b (slice u8))) u64' \
                '    (uses (read b)) (bounds (stack 88) (steps 41))' \
                '    (body (return (at (view-as u64 b) 0))))' ;;
    esac
done <"$core" >"$d/impure.blade"
status=0
"$cc" audit --sans-io MetalImage "$d/impure.blade" "$adapter" >"$d/out" 2>"$d/log" || status=$?
[ "$status" = 56 ]
grep -Fxq 'sans-io: MetalImage.alias: view-as' "$d/log"

# Exercise an unaligned image between two sentinels without the Linux host.
cat >"$d/probe.blade" <<'EOF'
(module ImageProbe (export main) (import MetalImage)
  (fn main (params) u64 (bounds (stack 26240) (steps 1500000))
    (body
      (var buf (array u8 24578))
      (put buf 0 18)
      (put buf 24577 52)
      (call build-image (window buf 1 Size))
      (assert (== (at buf 0) 18))
      (assert (== (at buf 24577) 52))
      (assert (inspect-image (window buf 1 Size)))
      (assert (not (inspect-image (window buf 1 24575))))
      (assert (not (inspect-image (window buf 1 24577))))
      (put buf 0x405 1)
      (assert (not (inspect-image (window buf 1 Size))))
      (return 0))))
EOF
"$cc" build --nonfunc --sans-io ImageProbe "$core" "$d/probe.blade" -o "$d/probe"
"$d/probe"

"$D/blade1" --mode=dev --nonfunc "$fixture" -o "$D/image-fixture"
"$cc" --mode=release --nonfunc "$fixture" -o "$d/fixture-rel"
"$D/image-fixture" <"$image"
"$d/fixture-rel" <"$image"
count=0
reject() {
    for host in "$D/metal" "$D/metal-dev" "$d/audited"; do
        status=0
        "$host" "$bad" >"$d/out" || status=$?
        if [ "$status" != "$1" ] || [ -s "$d/out" ]; then
            printf '%s: expected rejection %s, got %d for %s\n' "$host" "$1" "$status" "$2" >&2
            exit 1
        fi
    done
    count=$((count + 1))
}
change() {
    "$D/image-fixture" "$(($1))" "$((0x$2))" <"$image" >"$bad"
    reject 4 "$1"
}
"$D/image-fixture" 24575 <"$image" >"$bad"; reject 3 short
"$D/image-fixture" 24577 <"$image" >"$bad"; reject 3 long
# ELF ident, machine, entry, program count, segment flags and sizes.
for pos in 0 4 18 24 56 68 88 104 112 124 128 144 152 160 168; do change "$pos" ff; done
# Multiboot2 magic, architecture, length, checksum, entry tag and end tag.
for pos in 192 196 200 204 208 212 216 220 224 228; do change "$pos" ff; done
# CR3 load, EFER, CR0, far transfer, IDTR fetch, VGA, UART and trap target.
for pos in 0x11c 0x12c 0x138 0x141 0x20c 0x213 0x219 0x21e 0x229 0x26c 0x276 0x320 0x322 0x400; do change "$pos" ff; done
# Invalid root, extra PML4 entry, wrong PDPT, huge PD leaf and stray alias.
change 0x1000 00; change 0x1008 03; change 0x2001 40; change 0x3000 83; change 0x4000 01
# Cached VGA, writable code, executable table/stack, mapped stack guard.
change 0x45c0 03; change 0x4800 03; change 0x480f 00; change 0x4857 00; change 0x4830 03
# GDT, GDTR, IDTR, gate selector and the last IDT reserved byte.
change 0x80d 00; change 0x818 00; change 0x820 00; change 0x5002 00; change 0x5fff 01
# Zero padding between the header and text, and after IDTR.
for pos in 232 255 0x82a 0xfff; do change "$pos" 01; done
# Recompute the checksum after raising the architecture field to one.
# A checksum alone is insufficient to establish the required i386 entry.
"$D/image-fixture" 196 1 <"$image" >"$d/arch"
"$D/image-fixture" 204 1 <"$d/arch" >"$bad"
reject 4 architecture
[ "$count" -eq 61 ]

# Check the independent guest probes too. Each altered operand must
# trip a Blade assertion even when Metal is not involved in inspection.
for pos in 204 0x20c 0x21e 0x276 0x320 0x4830; do
    "$D/image-fixture" "$((pos))" 255 <"$image" >"$bad"
    status=0
    "$D/image-fixture" <"$bad" || status=$?
    [ "$status" = 255 ] || exit 1
done
printf 'image_bytes=24576 paging_entries=2048 idt_gates=256 axioms=8 rejected=%d host_audits=4 guest_controls=6 budget_controls=3 image_controls=7 checks=%d\n' \
    "$count" "$((2048 + 256 + 8 + count + 4 + 6 + 3 + 7))"
