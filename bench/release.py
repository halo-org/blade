"""Compare two bootstraps (each with adjacent src/ or current sources).

Example: ./bootstrap.sh build/old && cp -r src build/old; after editing,
./bootstrap.sh build/new && python3 bench/release.py build/old build/new
"""
import argparse
from pathlib import Path
from statistics import median
from subprocess import run
import sys
from tempfile import TemporaryDirectory

from self_compile import ROOT, LIB, quicksort, byte_scan, gcc, profile

sys.path.insert(0, str(ROOT / 'test'))
from test_audit_gate import forms, render


def sha256():
    # Supply the benchmark's imported scalar intrinsics. Core uses fixed
    # arity and does not have global array initializers: expand add32 and
    # pass initialized tables as explicit arguments, not per-block copies.
    def core(expr):
        if isinstance(expr, str):
            return expr
        if expr[0] == 'add32':
            result = core(expr[1])
            for arg in expr[2:]:
                result = ('+', result, core(arg))
            return result
        return tuple(core(x) for x in expr)

    module, = forms((LIB / 'sha256.blade').read_bytes())
    _, _, _, _, k, iv, compress, benchmark = module
    code = render(core(compress)).replace('(params ', '(params (K (slice u32)) ')
    code += render(core(benchmark)).replace('(params ', '(params (K (slice u32)) (initial (slice u32)) ').replace(
        '(call compress ', '(call compress K ')
    init = ' '.join(f'(put {name} {i} {value})' for _, name, _, items in (k, iv)
                    for i, value in enumerate(items[1:]))
    expected = tuple(int(w, 16) for w in (
        '281e519d f3077b55 7c6b03f5 da83c4e8 d3972192 59615dd7 c3308f89 cae8f2a6').split())
    checks = ' '.join(f'(when (!= (at state {i}) {w}) (body (return 2)))'
                      for i, w in enumerate(expected))
    return f'''(module Sha256 (export main) (import)
      (fn be32 (params (b (slice u8)) (i u64)) u32 (uses (read b))
        (bounds (stack 64) (heap 0) (steps 128))
        (body (return (| (| (<< (u32 (at b i)) 24) (<< (u32 (at b (+ i 1))) 16))
                         (| (<< (u32 (at b (+ i 2))) 8) (at b (+ i 3)))))))
      (fn ror32 (params (x u32) (s u64)) u32 (uses)
        (bounds (stack 64) (heap 0) (steps 64))
        (body (return (| (>> x s) (<< x (- 32 s))))))
      (fn not32 (params (x u32)) u32 (uses) (bounds (stack 64) (heap 0) (steps 64))
        (body (return (^ x 0xffffffff))))
      {code}
      (fn main (params) u64 (uses linux)
        (bounds (stack 8192) (heap 67108864) (steps 50000000000))
        (body (var K (array u32 64)) (var initial (array u32 8))
              (var state (array u32 8)) {init}
              (let data (mmap 67108864))
              (call benchmark K initial data state) {checks} (return 0))))'''


def measure(stages, n, tmp):
    def pair(name, commands, count, data=None):
        samples = [[], []]
        for i in range(count):
            for j in (i % 2, 1 - i % 2):
                samples[j].append(profile(commands[j], 1, data))
        before, after = map(median, samples)
        print(f'{name} n={count} before_ms={before:.3f} after_ms={after:.3f} '
              f'speedup={before/after:.3f}', flush=True)

    tools = [p / 'blade_rel' for p in stages]
    out = [tmp / s for s in ('before', 'after')]
    sources = [sorted((p/'src' if (p/'src').exists() else ROOT/'src').glob('*.blade'))
               for p in stages]
    pair('self', [[cc, '--mode=release', *src, '-o', dest]
                  for cc, src, dest in zip(tools, sources, out)], max(n, 21))
    for cc, exe in zip(tools, out):
        if cc.read_bytes() != exe.read_bytes():
            raise ValueError(f'{cc} not at fixed point; check adjacent src/')
    print('blade_rel_bytes:', *(exe.stat().st_size for exe in out), flush=True)
    for make in quicksort, byte_scan, sha256:
        name = make.__name__
        src = tmp / (name + '.blade')
        src.write_text(make())
        for cc, dest in zip(tools, out):
            run([cc, '--mode=release', src, '-o', dest], check=True)
        data = tmp / name
        with data.open('wb') as f:
            if make == byte_scan:
                gcc(tmp/'ref', name, 'prepare(); return fwrite(source,1,size,stdout)!=size;')
                run([tmp/'ref'], stdout=f, check=True)
        with data.open('rb') as f:
            pair(name, [[exe] for exe in out], n, f)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stages', nargs=2, type=Path)
    parser.add_argument('-n', type=int, default=5)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        measure(args.stages, args.n, Path(tmp))
