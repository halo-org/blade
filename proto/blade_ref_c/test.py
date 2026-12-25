from functools import reduce
from hashlib import sha256
import json
import math
from operator import xor
from pathlib import Path
from statistics import median
import subprocess as sp
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns


MODES = ('dev', 'release')
PROGRAMS = {
    'fib': [0, 1, 1, 2, 3, 5, 8, 13, 21, 34, 55, 89],
    'gcd': [math.gcd(i + 15, 24) for i in range(10)],
    'double': [2 * i for i in range(12)],
    'quicksort': [sum(i * x for i, x in enumerate(sorted([n, *range(1, 8)]), 1)) for n in range(4)],
    'scan': [reduce(xor, b'Blade!\n')],
    'slab': [1],
}


def run(args):
    return sp.run(args, capture_output=True, timeout=5)


def compile_one(src, out, mode, error=None):
    start = perf_counter_ns()
    r = run(['./blade', '--mode=' + mode, '--emit=elf', src, '-o', out])
    ms = (perf_counter_ns() - start) / 1e6
    if error:
        if r.returncode != 1 or json.loads(r.stderr)['error'] != error or out.exists():
            raise AssertionError((src, mode, error, r))
        diagnostic = json.loads(r.stderr)
        cex = diagnostic['counterexample']
        if not {'input', 'left', 'right'} <= cex.keys():
            raise AssertionError(diagnostic)
        if '(params (n u64))' in src.read_text():
            expected = {'spec': 7, 'bounds': 2}[error]
            if cex['input'] != expected:
                raise AssertionError((cex, expected))
    elif r.returncode or r.stderr:
        raise AssertionError((src, mode, r))
    return ms


def valid(tmp):
    totals = {mode: [] for mode in MODES}
    tuning = {}
    for name, answers in PROGRAMS.items():
        src = Path('examples') / (name + '.blade')
        for mode in MODES:
            output = tmp / (name + '.' + mode)
            totals[mode].append(compile_one(src, output, mode))
            audit = json.loads(sp.check_output(['./blade', '--mode=' + mode, '--emit=audit', src]))
            if audit['inputs'] != len(answers) or not audit['checked_certificates'] or not audit['isa_steps']:
                raise AssertionError(audit)
            if audit['elf_sha256'] != sha256(output.read_bytes()).hexdigest():
                raise AssertionError('ELF hash mismatch')
            if audit['source_sha256'] != sha256(src.read_bytes()).hexdigest():
                raise AssertionError('source hash mismatch')
            if mode == 'release':
                trust = json.loads(Path(str(output) + '.trust.json').read_text())
                audit['kind'] = 'trust-manifest'
                manifest = tmp / 'manifest'
                sp.run(['./blade', '--mode=release', '--emit=trust-manifest', src, '-o', manifest], check=True)
                if trust != audit or json.loads(manifest.read_text()) != trust:
                    raise AssertionError('non-reproducible manifest')
                if name == 'double' and not audit['t27_bytes']:
                    raise AssertionError('missing symbolic proof')
                for key, count in audit['optimizations'].items():
                    tuning[key] = tuning.get(key, 0) + count
            for n, expected in enumerate([*answers, 125]):
                r = run([output, *(['arg'] * n)])
                if (r.returncode, r.stdout, r.stderr) != (expected, b'', b''):
                    raise AssertionError((mode, name, n, expected, r))
    if not all(tuning.values()):
        raise AssertionError(tuning)
    print('valid_progs_verified_and_run=', len(PROGRAMS), 'modes=', len(MODES), 'optimizations=', tuning)


def module(body, spec='', extra='', params='', uses='', limits='(stack 4096) (heap 0) (steps 100)'):
    return f'''(module Gate (export main) (import) {extra}
      (fn main (params {params}) u64 (uses {uses}) (bounds {limits}) {spec} (body {body})))'''


def negative(tmp):
    data = '(var a (array u64 2) (values 0 1)) '
    pair = '''(fn pair (params (x (array u64 2)) (y (array u64 2))) u64
              (uses (write x) (read y)) (bounds (stack 4096) (heap 0) (steps 32))
              (body (put x 0 (at y 1)) (return 1)))'''
    bugs = [
        ('syntax', '(module'),
        ('type.mismatch', module('(return true)')),
        ('type.mismatch', module('(if false (body (return true)) (body (return 0)))')),
        ('literal.overflow', module('(var x u8 256) (return 0)')),
        ('integer.overflow', module('(return 18446744073709551616)')),
        ('overflow.add', module('(var x u8 255) (set! x (+ x 1)) (return 0)')),
        ('overflow.add', module('(return (+ 0xffffffffffffffff 1))')),
        ('overflow.mul', module('(return (* 0x8000000000000000 2))')),
        ('overflow.sub', module('(return (- 0 1))')),
        ('bounds', module(data + '(return (at a 2))')),
        ('bounds', module(data + '(put a 99 1) (return 0)')),
        ('bounds', module(data + '(return (at a n))', '(spec (requires (< n 3)) (ensures true))', params='(n u64)')),
        ('spec', module('(return 7)', '(spec (requires true) (ensures (== result 8)))')),
        ('spec', module('(return n)', '(spec (requires (< n 8)) (ensures (< result 7)))', params='(n u64)')),
        ('spec', module('(assert false) (return 0)')),
        ('spec', module('(for i 0 4 (invariant (< i 4)) (body)) (return 0)')),
        ('exclusive.alias', module(data + '(return (pair a a))', extra=pair)),
        ('capability.write', module(data + '(return (pair a a))', extra=pair.replace('write x', 'read x'))),
        ('copy.owner', module(data + '(let b a) (return 0)')),
        ('immutable', module('(let x 1) (set! x 2) (return x)')),
        ('ambient.effect', module('(return 0)', uses='clock')),
        ('unknown.call.or.effect', module('(return (read))')),
        ('resource.range', module('(return 0)', limits='(stack 64) (heap 1) (steps 5)')),
        ('steps', module('(while true (body)) (return 0)')),
        ('stack', module('(return 0)', limits='(stack 1) (heap 0) (steps 10)')),
        ('exit.range', module('(return 256)')),
    ]
    times = []
    src, out = tmp / 'bad.blade', tmp / 'bad'
    for reason, text in bugs:
        src.write_text(text)
        for mode in MODES:
            times.append(compile_one(src, out, mode, reason))
    blocked = 100 * len(times) / (len(bugs) * len(MODES))
    print(f'bugs={len(bugs)} buggy_progs_blocked_pct={blocked:g} negative_median_ms={median(times):.6f}')


def bench(tmp):
    for mode in MODES:
        times = []
        for name in PROGRAMS:
            src = Path('examples') / (name + '.blade')
            times.extend(compile_one(src, tmp / 'out', mode) for _ in range(11))
        label = 'rel' if mode == 'release' else mode
        print(f'{label}_compile_verify_ms={median(times):.6f} samples={len(times)} max_ms={max(times):.6f}')
    sp.run(['gcc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-Wall', '-Werror', '-O3',
            'ratio.c', '-o', tmp / 'ratio'], check=True)
    offset = json.loads((tmp / 'fib.release.trust.json').read_text())['kernel_offset']
    result = sp.check_output([tmp / 'ratio', tmp / 'fib.release', str(offset)], text=True)
    blade, gcc = map(float, result.split())
    print(f'fib_release_ms={blade} fib_gcc_ms={gcc} rel_vs_gcc_ratio={blade/gcc:.6f}')


if __name__ == '__main__':
    with TemporaryDirectory() as tmp:
        valid(Path(tmp))
        negative(Path(tmp))
        if sys.argv[1:] == ['--bench']:
            bench(Path(tmp))
