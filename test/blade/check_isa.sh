#!/bin/sh
# Generate native code with Blade, then let Linux execute the self-checking ELF.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
[ -x build/blade_rel ] || ./bootstrap.sh build
check_workspace build/isa.XXXXXXXX
build/blade_rel --mode=release src/lex.blade src/parse.blade src/check.blade src/mir.blade \
    src/opt.blade src/x64.blade src/elf64.blade \
    test/blade/isa_check.blade -o "$d/generate"
checks=$("$d/generate" "$d/native")
# 11744 ALU cases x 2 plus 256 mul high words; 240 memory cases x 4;
# 256 branches, 256 nested calls and a final check of the execution count.
if [ "$checks" != 25217 ]; then
    echo "Unexpected ISA check count: $checks" >&2
    exit 1
fi
status=0
"$d/native" || status=$?
if [ "$status" -ne 0 ]; then
    echo "Native ISA check failed: status $status (see groups in isa_check.blade)" >&2
    exit 1
fi
# Flip one expected bit in each group separately to check all failure paths.
for group in 1 2 3 4 5 6 7 8; do
    rm -f "$d/control"
    expect_output "$checks" "$d/generate" "$d/control" "$group"
    status=0
    "$d/control" || status=$?
    if [ "$status" != "$group" ]; then
        echo "Expected ISA failure $group; got status $status" >&2
        exit 1
    fi
done
if [ "${1:-}" = --check ]; then
    printf 'isa checks=%s negative_controls=8\n' "$checks"
    exit 0
fi
# Include process startup, exclude compilation, generation and controls.
. ./bench/metrics.sh
build_timer build/blade_rel "$d/timer"
runs=100
start=$("$d/timer")
i=0; while [ "$i" -lt "$runs" ]; do "$d/native"; i=$((i+1)); done
stop=$("$d/timer")
[ "$stop" -gt "$start" ]
bytes=$(wc -c <"$d/native")
[ "$bytes" -gt 0 ]
printf 'isa checks=%s negative_controls=8 native_bytes=%s runs=%s mean_ns=%s\n' \
    "$checks" "$bytes" "$runs" "$(((stop-start)/runs))"
