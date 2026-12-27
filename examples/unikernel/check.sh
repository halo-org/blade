#!/bin/sh
# After ./bootstrap.sh build. Emit and inspect the guest, never execute it on the host.
set -efu
case $0 in */*) base=${0%/*} ;; *) base=. ;; esac
. "$base/../../test/blade/check_common.sh"
check_root
[ "$#" -le 1 ] || { echo "usage: $0 [BUILD]" >&2; exit 1; }
bin=${1:-build}
case $bin in -*) bin=./$bin ;; esac
cc=$bin/blade_rel
core=examples/unikernel/image.blade
adapter=examples/unikernel/metal.blade
fixture=test/blade/codegen/image_fixture.blade
image=$bin/metal.elf
cmp "$bin/blade1" "$bin/blade2"
cmp "$bin/blade_rel" "$bin/blade_rel2"
"$cc" check "$core" "$adapter"
check_workspace "$bin/metal.XXXXXXXX"
clear_output "$image"
clear_output "$bin/metal.audit"
bad=$d/bad
for file in "$core" "$adapter" "$fixture"; do
    "$cc" fmt "$file" >"$bad"
    cmp "$bad" "$file"
done
"$cc" audit "$core" "$adapter" >"$bin/metal.audit"
grep -Fx 'trust MetalImage' "$bin/metal.audit" >/dev/null
closure='pure MetalImage'
for name in emit headers tables boot32 port code64 build-image word \
            valid-headers valid-pages valid-tables inspect-image; do
    closure="$closure MetalImage.$name"
done
grep -Fx "$closure" "$bin/metal.audit" >/dev/null
trust='trust Metal'
for name in Multiboot2 LongMode CR3 GDT IDT COM1 VGA Host; do
    grep -F "(axiom $name " "$bin/metal.audit" >/dev/null
    trust="$trust Metal.$name"
done
grep -Fx "$trust" "$bin/metal.audit" >/dev/null
# Check costs in both modes and audit the two host builds that use
# the verifier's instruction set. Compare raw Release output as well.
set -- --nonfunc "$core" "$adapter"
fresh_build "$bin/metal-dev" "$bin/blade1" --internal-dev "$@"
fresh_build "$bin/metal" "$cc" --internal-release "$@"
fresh_build "$d/audited" "$cc" build "$@"
fresh_build "$d/plain" "$cc" build "$core" "$adapter"
cmp "$d/plain" "$d/audited"
verify_both 0 "$bin/metal-dev"
verify_both 0 "$d/audited"
"$bin/metal" >"$image"
size=$(wc -c <"$image") || exit $?
[ "$size" -eq 24576 ]
for host in "$bin/metal-dev" "$d/audited"; do
    "$host" >"$bad"
    cmp "$bad" "$image"
    "$host" "$image"
done
"$bin/metal" "$image"

# Lower one actual declaration, not the output ELF. A stack shortfall is
# diagnosed by TVal; steps and cumulative allocation by --nonfunc.
lower_bound emit stack <"$core" >"$d/small.blade"
fresh_build "$d/small" "$bin/blade1" --internal-dev --nonfunc "$d/small.blade" "$adapter"
expect_status 8 "$cc" verify "$d/small" 2>"$d/log"
grep -F 'declared stack bound exceeded' "$d/log" >/dev/null
cat "$d/log" >&2
for budget in heap steps; do
    lower_bound main "$budget" <"$adapter" >"$d/small.blade"
    expected=52
    if [ "$budget" = steps ]; then expected=53; fi
    expect_status "$expected" "$cc" --internal-release --nonfunc "$core" "$d/small.blade" \
        -o "$d/rejected" 2>"$d/log"
    no_output "$d/rejected" || exit 1
    grep -Fx "$budget budget: main" "$d/log" >/dev/null
done

# Also drive every stack and step one below cost in the audited build.
controls=3 mode=build
check_limits "$core" "$core" "$adapter"
check_limits "$adapter" "$core" "$adapter"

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
expect_status 56 "$cc" audit "$d/impure.blade" "$adapter" >"$d/out" 2>"$d/log"
grep -Fx 'pure: MetalImage.alias: view-as' "$d/log" >/dev/null

# Exercise an unaligned image between two sentinels without the Linux host.
cat >"$d/probe.blade" <<'EOF'
(module ImageProbe (pure) (export main) (import MetalImage)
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
fresh_build "$d/probe" "$cc" build --nonfunc "$core" "$d/probe.blade"
"$d/probe"

fresh_build "$bin/image-fixture" "$bin/blade1" --internal-dev --nonfunc "$fixture"
fresh_build "$d/fixture-rel" "$cc" --internal-release --nonfunc "$fixture"
"$bin/image-fixture" <"$image"
"$d/fixture-rel" <"$image"
count=0
reject() {
    for host in "$bin/metal" "$bin/metal-dev" "$d/audited"; do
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
    "$bin/image-fixture" "$(($1))" "$((0x$2))" <"$image" >"$bad"
    reject 4 "$1"
}
"$bin/image-fixture" 24575 <"$image" >"$bad"; reject 3 short
"$bin/image-fixture" 24577 <"$image" >"$bad"; reject 3 long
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
"$bin/image-fixture" 196 1 <"$image" >"$d/arch"
"$bin/image-fixture" 204 1 <"$d/arch" >"$bad"
reject 4 architecture
[ "$count" -eq 61 ]

# Check the independent guest probes too. Each altered operand must
# trip a Blade assertion even when Metal is not involved in inspection.
for pos in 204 0x20c 0x21e 0x276 0x320 0x4830; do
    "$bin/image-fixture" "$((pos))" 255 <"$image" >"$bad"
    expect_status 255 "$bin/image-fixture" <"$bad"
done
printf 'image_bytes=24576 paging_entries=2048 idt_gates=256 axioms=8 rejected=%d host_audits=4 guest_controls=6 budget_controls=%d image_controls=7 checks=%d\n' \
    "$count" "$controls" "$((2048 + 256 + 8 + count + 4 + 6 + controls + 7))"
