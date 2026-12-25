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
        run(compiler, '--mode=release', source, '-o', out)
        run(out, expected=255)


def regalloc_cases(tmp, compiler):
    source, out = tmp / 'registers.blade', tmp / 'registers'

    def check(body, expected=0, helpers='', args=()):
        source.write_text(f'''(module Registers (export main) (import)
          {helpers}
          (fn main (params) u64 (uses linux) {BOUNDS}
            (body {body})))''')
        images = []
        for mode in ('dev', 'release'):
            run(compiler, '--mode=' + mode, source, '-o', out)
            run(out, *args, expected=expected)
            images.append(elf(out))
        return images

    # More simultaneously live names than physical registers; the nested calls
    # overwrite caller-saved GPRs, and Linux mmap also uses R8, R9, R10, R11.
    ids = range(1, 15)
    init = ' '.join(f'(var n{i} u64 {i})' for i in ids)
    updates = ' '.join(f'(set! n{i} (+ n{i} {i}))' for i in ids)
    tests = ' '.join(f'(when (!= n{i} {10*i}) (body (return {i})))' for i in ids)
    helper = f'''(fn rec (params (x u64)) u64 (uses) {BOUNDS}
        (body (when (== x 0) (body (return 0)))
          (let a (+ x 1)) (let b (+ x 2)) (let c (+ x 3))
          (return (+ (- (+ a b) c) (rec (- x 1))))))'''
    dev, release = check(f'''{init}
        (for j 1 (rec 4) (body {updates}
          (let buf (mmap 8)) (put buf 0 (rec (rec 2)))
          (when (!= (at buf 0) 6) (body (return 111)))))
        {tests} (return 42)''', 42, helper)
    for opcode in ('53', '4154', '4155', '4156', '4157', '4150', '4151', '4152', '4153'):
        assert bytes.fromhex(opcode) in release[153:]
    assert len(release) < len(dev)

    # Keep the process stack in R15 even if argc/argv occur only in a callee.
    helper = f'''(fn arguments (params) u64 (uses linux) {BOUNDS}
        (body (return (+ (argc) (at (argv 1) 0)))))'''
    check(f'''{init} (for j 0 9 (body {updates} (call arguments)))
              {tests} (return (arguments))''', 67, helper, ('A',))

    # Shadow an enregistered parameter, take a scalar address, and wrap a
    # u32 induction variable through zero. The inner and outer x must not alias.
    helper = f'''(fn add (params (x u32)) u32 (uses) {BOUNDS}
        (body (set! x (+ x 1))
          (when true (body (var x u32 0) (set! x (+ x 9))))
          (return x)))'''
    check('''(var x u64 7) (let addr (ref x)) (set! x (+ x 5))
             (var y u32 4294967295) (set! y (+ y 1))
             (when (!= y 0) (body (return 99)))
             (var z i8 127) (set! z (+ z 1))
             (when (>= z 0) (body (return 98)))
             (return (+ x (add y)))''', 13, helper)

    # Scale 1/2/4/8 SIB reads, writes and signed-disp8 index expressions.
    for width, load in [(8, '0fb60408'), (16, '0fb70448'),
                        (32, '8b0488'), (64, '488b04c8')]:
        _, image = check(f'''(var a (array u{width} 12)) (var h u64 0)
            (for i 0 11 (body (put a (+ i 1) (+ i 2))
                (set! h (+ h (at a (+ i 1)))))) (return h)''', 77)
        assert bytes.fromhex(load) in image[153:]
    for idx in ('(+ i 1)', '(- i 4)'):
        for op in (f'(return (at a {idx}))', f'(put a {idx} 1) (return 0)'):
            check(f'(var a (array u32 4)) (var i u32 3) {op}', 255)

    _, image = check('''(var i u64 0)
        (while (and (< i 9) (< i 7)) (body (set! i (+ i 1))))
        (return i)''', 7)
    assert b'\x49\xff\xc0' in image[153:]  # inc r8
    assert b'\x72' in image[153:]          # rel8 jb on short back edge
    long_body = '(set! i (+ i 1)) ' * 50
    _, image = check(f'(var i u64 0) (while (< i 99) (body {long_body})) (return i)', 100)
    assert b'\x0f\x82' in image[153:]      # rel32 jb beyond signed byte range


def byte_table_cases(tmp, compiler):
    # A different function, evaluated on the entire u8 domain. Earlier calls
    # must still work through the normal ABI; later calls can load directly.
    src, out = tmp / 'domain.blade', tmp / 'domain'
    program = f'''(module Domain (export main) (import)
      (fn earlier (params (x u8)) u8 (uses) {BOUNDS} (body (return (mix x))))
      (fn mix (params (x u8)) u8 (uses) {BOUNDS}
        (body (let y (+ x 247)) (let y (^ y 165)) (let a (- y 10))
          (let high (| (>= a 204) (< x 9)))
          (let odd (== (& x 1) 1)) (let edge (| (> x 212) (<= x 13)))
          (let both (& odd (!= x y)))
          (return (u8 (| (| (u8 high) (<< (u8 both) 1))
                         (| (<< (u8 edge) 2) (<< (>> a 3) 3)))))))
      (fn main (params) u64 (uses linux) {BOUNDS}
        (body (let dst (mmap 256))
          (for i 0 256 (body (let b (mix (u8 i)))
            (when (!= (earlier (u8 i)) b) (body (return 1)))
            (put dst i b))) (call write 1 dst) (return 0))))'''

    def ref(x):
        y = ((x + 247) & 255) ^ 165
        a = (y - 10) & 255
        return (a & 248) | (a >= 204 or x < 9) | (((x & 1) and x != y) << 1) | (
            (x > 212 or x <= 13) << 2)

    oracle = bytes(map(ref, range(256)))
    stub = bytes.fromhex('0fb64424080fb680')
    variants = [program, program.replace('(import)', '(import) (meta ct true)'),
                program.replace('(uses)', '(uses linux)')]
    for code in variants:
        src.write_text(code)
        for mode in ('dev', 'release'):
            run(compiler, '--mode=' + mode, src, '-o', out)
            assert subprocess.check_output([out], timeout=5) == oracle
            data = elf(out)
            if mode == 'release' and code == program:
                pc = data.index(stub, 153)
                assert data[pc + 13:pc + 269] == oracle
                assert bytes.fromhex('0fb6c00fb680') in data[pc + 269:]
            else:
                assert stub not in data[153:]

    # Do not erase traps, even if their result is dead. Shifts >= 8 are
    # outside this u8 operation's domain. Both checked paths must still fire.
    src.write_text(program.replace('(let a ', '(let dead (<< x x)) (let a '))
    for mode in ('dev', 'release'):
        run(compiler, '--mode=' + mode, src, '-o', out)
        assert stub not in elf(out)[153:]
        run(out, expected=255)
    for bad, status in [('(mix)', 31), ('(mix 1 2)', 32), ('(mix true)', 21)]:
        src.write_text(program.replace('(mix (u8 i))', bad))
        run(compiler, '--mode=release', src, '-o', out, expected=status)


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
        regalloc_cases(tmp, root / 'blade_rel')
        byte_table_cases(tmp, root / 'blade_rel')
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
