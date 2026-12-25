"""Profile self-hosted Core and two executable bench/blade kernels on x86-64.

Run ./bootstrap.sh, then python3 bench/self_compile.py. Raw benchmark modules
are libraries, so the no-entry probes measure lex/parse/registration only.
For execution, supply the missing drivers and scalar intrinsics in Core;
compare whole processes (including input and checksum) against gcc -O3.
"""
import argparse
from pathlib import Path
from statistics import median
from subprocess import run
from tempfile import TemporaryDirectory
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[1]
LIB = ROOT / 'bench/blade'
REF = ROOT / 'bench/ref_c'


def quicksort():
    # Keep sort_range, including the partition check. Core has no assert
    # statement or scalar dereference for the RNG, so inline the latter in main.
    src = (LIB / 'quicksort.blade').read_text()
    kernel = src[src.index('  (fn sort_range'):src.index('  (fn benchmark')]
    check = '(and (< lo i) (< i hi))'
    kernel = kernel.replace(f'(assert {check})',
                            f'(when (not {check}) (body (call exit-group 254)))')
    return '(module QuickSort (export main) (import)\n' + kernel + '''
  (fn select (params (p bool) (x u64) (y u64)) u64
    (uses) (bounds (stack 32) (heap 0) (steps 128))
    (body (when p (body (return x))) (return y)))
  (fn main (params) u64 (uses linux)
    (bounds (stack 16384) (heap 8003584) (steps 51000000000000))
    (body
      (let a (view-as u64 (mmap 8000000)))
      (var seed u64 1)
      (for i 0 1000000
        (body
          (set! seed (+ seed 0x9e3779b97f4a7c15))
          (let x (* (^ seed (>> seed 30)) 0xbf58476d1ce4e5b9))
          (let y (* (^ x (>> x 27)) 0x94d049bb133111eb))
          (put a i (^ y (>> y 31)))))
      (call sort_range a 0 1000000)
      (var h u64 0)
      (for i 0 1000000
        (body
          (when (and (> i 0) (> (at a (- i 1)) (at a i))) (body (return 2)))
          (set! h (* (^ h (at a i)) 1099511628211))))
      (return (u64 (!= h 0xd6fd6e2255493875))))))'''


def byte_scan():
    # Use the same ref_c corpus file for both executables. Widen bool before
    # shifting/ORing: Core's arithmetic preserves the left operand's width.
    src = (LIB / 'byte_scan.blade').read_text()
    kernel = src[src.index('  (fn classify'):src.index('  (fn prepare')]
    kernel = kernel.replace('(| space ', '(| (u8 space) ')
    for expr in ('group', 'punct', '(== c 34)'):
        kernel = kernel.replace(f'(<< {expr} ', f'(<< (u8 {expr}) ')
    kernel += src[src.index('  (fn benchmark'):].rstrip()[:-1]
    return '(module ByteScan (export main) (import)\n' + kernel + '''
  (fn fold (params (h u64) (b u8)) u64
    (uses) (bounds (stack 96) (heap 0) (steps 128))
    (body (return (* (^ h b) 1099511628211))))
  (fn main (params) u64 (uses linux)
    (bounds (stack 16384) (heap 134217728) (steps 51000000000000))
    (body
      (let src (mmap 67108864))
      (let out (mmap 67108864))
      (when (!= (read 0 src) 67108864) (body (return 2)))
      (return (u64 (!= (benchmark src out) 0x21d407726658f7cb))))))'''


def profile(cmd, n, stdin=None, status=0):
    samples = []
    for _ in range(n):
        if stdin:
            stdin.seek(0)
        start = perf_counter_ns()
        p = run(cmd, stdin=stdin)
        samples.append((perf_counter_ns() - start) / 1e6)
        if p.returncode != status:
            raise RuntimeError(f'{cmd}: status {p.returncode}, expected {status}')
    return median(samples)


def gcc(exe, lib, driver):
    source = f'#include "{lib}.c"\nint main(void) {{ {driver} }}'
    run(['gcc', '-O3', '-I', REF, '-x', 'c', '-', '-o', exe], input=source,
        text=True, check=True)


def measure(compiler, n, tmp):
    out = tmp / 'output'
    def compile_ms(sources, status):
        return profile([compiler, '--mode=release', *sources, '-o', out], n,
                       status=status)

    sources = sorted((ROOT / 'src').glob('*.blade'))
    print(f'samples={n} self_release_ms={compile_ms(sources, 0):.3f}')
    if compiler.read_bytes() != out.read_bytes():
        raise ValueError('release fixed point mismatch')
    out.unlink()
    for src in sorted(LIB.glob('*.blade')):
        print(f'{src.stem} no_entry_ms={compile_ms([src], 4):.3f}')
    ref = tmp / 'reference'
    data = tmp / 'input'
    data.touch()
    for make in (quicksort, byte_scan):
        name = make.__name__
        src = tmp / (name + '.blade')
        src.write_text(make())
        prep = 'prepare();'
        if name == 'byte_scan':
            gcc(ref, name, 'prepare(); return fwrite(source,1,size,stdout)!=size;')
            with data.open('wb') as f:
                run([ref], stdout=f, check=True)
            prep = 'if(fread(source,1,size,stdin)!=size) return 2;'
        gcc(ref, name, prep + ' run(); return checksum()!=workload.expected;')
        ms = compile_ms([src], 0)
        with data.open('rb') as f:
            native = profile([out], n, f)
            c = profile([ref], n, f)
        print(f'{name} compile_ms={ms:.3f} bytes={out.stat().st_size} '
              f'run_ms={native:.3f} gcc_ms={c:.3f} gcc_speed_ratio={c/native:.3f}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('compiler', nargs='?', type=Path,
                        default=ROOT / 'build/bootstrap/blade_rel')
    parser.add_argument('-n', type=int, default=5)
    args = parser.parse_args()
    with TemporaryDirectory() as d:
        measure(args.compiler.resolve(), args.n, Path(d))
