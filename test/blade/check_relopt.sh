#!/bin/sh
# From the repository root, pass the bootstrap directory if not the default.
set -eu
ulimit -c 0
boot=${1:-build/bootstrap}
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
trap 'exit 1' HUP INT TERM
simd=no
if grep -qw avx2 /proc/cpuinfo && grep -qw fma /proc/cpuinfo && grep -qw bmi2 /proc/cpuinfo; then
    simd=yes
fi

# Compiling must succeed. At runtime the offending access must still trap.
trap_case() {
    cat >"$d/bad.blade" <<END
(module Case (export main) (import)
  (fn main (params) u64 (uses linux)
    (bounds (stack 4096) (heap 8192) (steps 4096))
    (body (let s (mmap 3)) (let short (mmap 1)) $1 (return 0))))
END
    "$boot/blade_rel" --mode="$mode" "$d/bad.blade" -o "$d/bad"
    status=0
    { "$d/bad" || status=$?; } 2>/dev/null
    if [ "$status" != "$expected" ]; then
        echo "expected bounds trap, got $status: $1" >&2
        exit 1
    fi
}

for mode in dev release; do
    "$boot/blade_rel" --mode="$mode" test/blade/relopt.blade -o "$d/check"
    "$d/check"
    expected=255
    for body in '(put s (+ i 1) 0)' '(put short i 0)' '(set! i 3) (put s i 0)' \
        '(let i 3) (put s i 0)' '(let s short) (put s i 0)' '(set! s short) (put s i 0)'; do
        trap_case "(for i 0 (len s) (body $body))"
    done
    trap_case '(let n (>> (u8 (argc)) 8))'
    trap_case '(let n (/ (argc) 0))'
    if [ "$simd" = yes ]; then
        "$boot/blade_rel" --mode="$mode" test/blade/check_x64.blade -o "$d/check"
        "$d/check"
        expected=132  # X64 vector guards use UD2 (SIGILL).
        trap_case '(let h (x64-find16 short 1))'
        trap_case '(var lut (array u8 32)) (call x64-classify short s lut)'
        trap_case '(var x (array u32 8)) (let h (x64-dot32 x x))'
    fi
    echo "$mode register, inline and loop checks passed; AVX2/FMA checks: $simd"
done
