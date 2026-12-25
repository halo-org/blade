"""Check the seed-only build, fixed points, and native compiler behavior."""

import argparse
from hashlib import sha256
import os
from pathlib import Path
import shutil
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[1]
SOURCES = sorted((ROOT / 'src').glob('*.blade'))
BOUNDS = '(bounds (stack 64) (heap 0) (steps 64))'


def run(*args, expected=0, env=None):
    start = perf_counter_ns()
    p = subprocess.run(args, cwd=ROOT, capture_output=True, timeout=60, env=env)
    elapsed = (perf_counter_ns() - start) / 1e6
    assert p.returncode == expected, (args, p.returncode, p.stdout, p.stderr)
    return elapsed


def elf(path):
    data = path.read_bytes()
    assert data[:7] == b'\x7fELF\x02\x01\x01' and os.access(path, os.X_OK), path
    assert data[16:20] == b'\x02\0\x3e\0' and len(data) >= 120
    return data


def demo(expr):
    return (f'(module Demo (export main) (import) (fn main (params) u64 (uses) '
            f'{BOUNDS} (body (return {expr}))))')


def verified_cases(tmp, compiler, mode):
    # Exercise the separate single-module MIR/translation-certificate interface.
    cases = [('42', 0, 42), ('(+ 3 6)', 0, 9), ('missing', 4, None),
             ('(/ 3 0)', 6, None), ('(+ 18446744073709551615 1)', 6, None)]
    source = tmp / 'demo.blade'
    for i, (expr, status, result) in enumerate(cases):
        source.write_text(demo(expr))
        out = tmp / f'{compiler.name}-{mode}-{i}'
        proof = out.with_suffix('.btv')
        run(compiler, mode, source, out, proof, expected=status)
        if status:
            assert not out.exists() and not proof.exists()
        else:
            image = elf(out)
            cert = proof.read_bytes()
            assert cert[:4] == b'BTV1' and cert[16:16 + len(image)] == image
            run(out, expected=result)


def module_cases(tmp, compiler, mode):
    # An unrelated program: exercise imports, aggregate arguments/results, slices,
    # indexing, syscall arguments, and changed input in both modes.
    lib = tmp / 'pair.blade'
    app = tmp / 'app.blade'
    out = tmp / 'native'
    cmd = [compiler, '--mode=' + mode]
    app.write_text(f'''(module App (export main) (import PairLib)
      (fn main (params) u64 (uses linux) {BOUNDS}
        (body (let p (make 12)) (let a (mmap 8))
          (put a 1 (field p right)) (return (+ (field p left) (at a (argc)))))))''')
    previous = None
    for n in (3, 37):
        lib.write_text(f'''(module PairLib (export Pair make) (import)
          (struct Pair (layout 16 8) (left u64 0) (right u64 8))
          (fn make (params (x u64)) Pair (uses) {BOUNDS}
            (body (return (Pair x {n})))))''')
        run(*cmd, app, lib, '-o', out)
        image = elf(out)
        assert image != previous
        previous = image
        run(out, expected=12 + n)
        run(out, *['x'] * 7, expected=255)  # guard traps before the read
        out.unlink()
    run(*cmd, app, '-o', out, expected=4)  # unresolved import
    run(*cmd, app, lib, app, '-o', out, expected=3)  # duplicate module
    run(*cmd, app, lib, '-o', app, expected=1)
    run(*cmd, lib, app, '--out', out, expected=1)
    assert not out.exists()
    for expr, status in [('(/ 1 0)', 6), ('(- 0 1)', 6), ('(>> 1 64)', 6),
                         ('(+ 18446744073709551615 1)', 6), ('(argc 2)', 34),
                         ('missing', 12), ('true', 21), ('(+ 1)', 3)]:
        app.write_text(demo(expr))
        run(*cmd, app, lib, '-o', out, expected=status)
        assert not out.exists()
    app.write_text(demo('9'))
    lib.write_text('(module Bad (export) (import) (struct Bad (layout 8 8) (x u64 4)))')
    run(*cmd, app, lib, '-o', out, expected=6)
    assert not out.exists()


def operand_cases(tmp, compiler):
    # Cross both signed-disp8 boundaries with parameters and local copies.
    ns = range(1, 19)
    params = ' '.join(f'(p{i} u64)' for i in ns)
    args = ' '.join(map(str, ns))
    copies = ' '.join(f'(var x{i} u64 p{i})' for i in ns)
    tests = [f'(== x{i} {i})' for i in ns] + [
        '(== (+ x1 127) 128)', '(== (- x5 4) 1)', '(== (* x3 42) 126)',
        '(== (& x7 5) 5)', '(== (| x5 2) 7)', '(== (^ x7 5) 2)',
        '(> x2 1)', '(>= x2 2)', '(<= x3 3)', '(!= x1 2)',
        '(== (+ x1 128) 129)', '(== (+ x1 255) 256)',
        '(== (+ x1 4294967295) 4294967296)',
        '(< a 0)', '(<= b 0)', '(== (+ c 2) 1)', '(== d 65535)',
    ]
    checks = ' '.join(f'(when (not {expr}) (body (return {i})))'
                      for i, expr in enumerate(tests, 1))
    source = tmp / 'operands.blade'
    source.write_text(f'''(module Operands (export main) (import)
      (fn test (params {params}) u64 (uses) (bounds (stack 512) (heap 0) (steps 4096))
        (body {copies} (var a i8 255) (var b i16 65535) (var c i32 4294967295)
              (var d u16 65535) {checks} (return 0)))
      (fn main (params) u64 (uses) (bounds (stack 1024) (heap 0) (steps 8192))
        (body (return (test {args})))))''')
    sizes = []
    for mode in ('dev', 'release'):
        out = tmp / f'operands-{mode}'
        run(compiler, '--mode=' + mode, source, '-o', out)
        sizes.append(len(elf(out)))
        run(out)
    assert sizes[1] < sizes[0]
    for expr in ('(/ (argc) 0)', '(>> (argc) 64)'):
        source.write_text(demo(expr))
        out.unlink(missing_ok=True)
        run(compiler, '--mode=release', source, '-o', out, expected=6)
        assert not out.exists()
    for expr in ('(/ 8 (- (argc) 1))', '(>> 1 (+ 63 (argc)))'):
        source.write_text(demo(expr))
        run(compiler, '--mode=release', source, '-o', out)
        run(out, expected=255)


def multimodule_proofs(tmp, compiler):
    cases = ROOT / 'test/multimodule'
    lib = cases / 'checked.blade'
    out = tmp / 'checked'
    failures = {'requires': 'requires', 'unknown': 'requires', 'preindex': 'requires',
                'ensures': 'ensures', 'index': 'slice index', 'write': 'slice index',
                'divisor': 'arithmetic', 'overflow': 'arithmetic', 'shift': 'arithmetic',
                'range': 'arithmetic',
                'init': 'invariant entry', 'step': 'invariant step', 'rank': 'decreases'}
    proof = [ROOT / 'src' / f'{m}.blade' for m in
             ('arena', 'lex', 'parse', 'check', 'mir', 'vcgen', 'solver', 'kernel')]
    for mode in ('--mode=dev', '--mode=release'):
        run(compiler, mode, lib, cases / 'good.blade', '-o', out)
        run(out, expected=42)
        run(compiler, mode, *proof, cases / 'corrupt.blade', '-o', out)
        run(out)  # Flip all 256 bits one at a time, then change the interval.
        out.unlink()
        for case, reason in failures.items():
            p = subprocess.run([compiler, mode, cases / f'{case}.blade', lib, '-o', out],
                               cwd=ROOT, capture_output=True, timeout=10)
            assert p.returncode == 6 and not out.exists(), (case, p.returncode, p.stderr)
            assert ('Unproved VC: ' + reason).encode() in p.stderr, (case, p.stderr)

    # Corrupt the proof *after* the solver's internal replay. Only Direct's
    # independent check can catch the change before the image is published.
    solver = ROOT / 'src/solver.blade'
    data = solver.read_text()
    marker = data.index('(return 4)', data.index('(fn solve'))
    bad = tmp / solver.name
    bad.write_text(data[:marker] + '(when (> (field v kind) 10) (body (put cert 1 0))) '
                   + data[marker:])
    altered = tmp / 'bad-solver'
    run(compiler, '--mode=dev', *(bad if p == solver else p for p in SOURCES), '-o', altered)
    for mode in ('--mode=dev', '--mode=release'):
        p = subprocess.run([altered, mode, lib, cases / 'good.blade', '-o', out],
                           cwd=ROOT, capture_output=True, timeout=10)
        assert p.returncode == 6 and b'certificate replay' in p.stderr, p.stderr
        assert not out.exists()


def check_replay(tmp, compiler):
    # A compiler whose kernel always refuses must not publish the next stage.
    kernel = ROOT / 'src/kernel.blade'
    text = kernel.read_text()
    marker = text.index('(body', text.index('(fn verify')) + len('(body')
    mutated = tmp / kernel.name
    mutated.write_text(text[:marker] + ' (return false)' + text[marker:])
    sources = [mutated if p == kernel else p for p in SOURCES]
    reject = tmp / 'reject'
    run(compiler, '--mode=dev', *sources, '-o', reject)
    assert elf(reject) != elf(compiler)
    out = tmp / 'forbidden'
    for mode in ('dev', 'release'):
        run(reject, '--mode=' + mode, *SOURCES, '-o', out, expected=6)
        assert not out.exists()

    # A changed compare must invalidate the index VC projection. The check
    # must run before accepting an assumption about the fall-through path.
    direct = ROOT / 'src/direct.blade'
    old, new = '0xd139485a58c18948', '0xd139485a58c08948'
    text = direct.read_text()
    assert text.count(old) == 1
    mutated = tmp / direct.name
    mutated.write_text(text.replace(old, new))
    sources = [mutated if p == direct else p for p in SOURCES]
    altered = tmp / 'altered'
    run(compiler, '--mode=dev', *sources, '-o', altered)
    source = tmp / 'indexed.blade'
    source.write_text(demo('(at "abc" 1)'))
    for mode in ('dev', 'release'):
        run(altered, '--mode=' + mode, source, '-o', out, expected=8)
        assert not out.exists()


def test_bootstrap(samples=1):
    with TemporaryDirectory() as location:
        tmp = Path(location)
        # Isolate the actual build from host compilers, assemblers, linkers,
        # hash utilities, and scripting languages other than the shell driver.
        tools = tmp / 'bin'
        tools.mkdir()
        for name in ('mkdir', 'chmod', 'cmp'):
            (tools / name).symlink_to(shutil.which(name))
        env = {'PATH': str(tools), 'LC_ALL': 'C'}
        cold = []
        timings = {'dev': [], 'release': []}
        baseline = None
        for i in range(samples):
            root = tmp / f'fresh {i}'
            cold.append(run(ROOT / 'bootstrap.sh', root, env=env))
            for name in ('hex0', 'asm0', 'lisp0'):
                elf(root / name)
            images = {name: elf(root / name) for name in
                      ('blade0', 'blade1', 'blade2', 'blade_rel', 'blade_rel2')}
            assert images['blade1'] == images['blade2']
            assert images['blade_rel'] == images['blade_rel2']
            assert len(set(images.values())) == 3
            if baseline is not None:
                assert images == baseline
            baseline = images
            for mode, name in [('dev', 'blade1'), ('release', 'blade_rel')]:
                out = root / mode
                timings[mode].append(run(root / name, '--mode=' + mode, *SOURCES,
                                         '-o', out, env=env))
                assert elf(out) == images[name]
        run(root / 'blade_rel2', '--mode=dev', *SOURCES, '-o', tmp / 'roundtrip')
        assert elf(tmp / 'roundtrip') == images['blade1']
        for name in ('blade0', 'blade1', 'blade2', 'blade_rel', 'blade_rel2'):
            for mode in ('dev', 'release'):
                verified_cases(tmp, root / name, mode)
                module_cases(tmp, root / name, mode)
        operand_cases(tmp, root / 'blade_rel')
        multimodule_proofs(tmp, root / 'blade_rel')
        check_replay(tmp, root / 'blade1')
        print(f'modules={len(SOURCES)} samples={samples} cold_bootstrap_total_ms={median(cold):.3f}')
        for name in ('blade0', 'blade1', 'blade_rel'):
            image = images[name]
            print(f'{name}_bytes={len(image)} {name}_sha256={sha256(image).hexdigest()}')
        for mode, key in [('dev', 'dev'), ('release', 'rel')]:
            print(f'fixpoint_{key}_exact=1 self_compile_{key}_ms={median(timings[mode]):.3f}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bench', action='store_true', help='median of 11 fresh builds')
    test_bootstrap(11 if parser.parse_args().bench else 1)
