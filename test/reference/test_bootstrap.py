"""Check the seed-only build, fixed points, and native compiler behavior."""

import argparse
from hashlib import sha256
import shutil
from statistics import median
from time import perf_counter_ns

from native_cli import ROOT, checked, read_exe, workspace

SOURCES = sorted((ROOT / 'src').glob('*.blade'))
BOUNDS = '(bounds (stack 64) (heap 0) (steps 64))'


def run(*args, expected=0, env=None):
    start = perf_counter_ns()
    p = checked(*args, cwd=ROOT, status=expected, error=None, timeout=60, env=env)
    assert not p.stdout, (args, p.stdout[:256])
    return (perf_counter_ns() - start) / 1e6


def reject_output(status, out, *args):
    run(*args, '-o', out, expected=status)
    assert not out.exists() and not out.is_symlink()


def demo(expr):
    return ('(module Demo (export main) (import) (fn main (params) u64 '
            f'(bounds (stack 64) (steps 64)) (body (return {expr}))))')


def verified_cases(tmp, compiler, mode):
    # Exercise the separate single-module MIR/translation-certificate interface.
    cases = [('42', 0, 42), ('(+ 3 6)', 0, 9), ('missing', 4, None),
             ('(/ 3 0)', 6, None), ('(+ 18446744073709551615 1)', 6, None)]
    source = tmp / 'demo.blade'
    for i, (expr, status, result) in enumerate(cases):
        source.write_text(demo(expr))
        out = tmp / f'{compiler.name}-{mode}-{i}'
        proof = out.with_suffix('.btv')
        command = '--internal-dev' if mode == 'dev' else 'build'
        run(compiler, command, f'--certificate={proof}', source, '-o', out, expected=status)
        if status:
            assert all(not p.exists() and not p.is_symlink() for p in (out, proof))
        else:
            image = read_exe(out)
            cert = proof.read_bytes()
            assert cert[:4] == b'BTV1' and cert[16:16 + len(image)] == image
            run(out, expected=result)


def module_cases(tmp, compiler, mode):
    # An unrelated program: exercise imports, aggregate arguments/results, slices,
    # indexing, syscall arguments, and changed input in both modes.
    lib, app, out = tmp / 'pair.blade', tmp / 'app.blade', tmp / 'native'
    cmd = [compiler, '--internal-' + mode]
    app.write_text(f'''(module App (export main) (import PairLib)
      (fn main (params) u64 (uses linux) {BOUNDS}
        (body (let p (make 12)) (let a (mmap 8))
          (set! (at a 1) p.right) (return (+ p.left (at a (argc)))))))''')
    previous = None
    for n in (3, 37):
        lib.write_text(f'''(module PairLib (export Pair make) (import)
          (struct Pair (open-record) (layout 16 8) (left u64 0) (right u64 8))
          (fn make (params (x u64)) Pair (uses) {BOUNDS}
            (body (return (Pair x {n})))))''')
        run(*cmd, app, lib, '-o', out)
        image = read_exe(out)
        assert image != previous
        previous = image
        run(out, expected=12 + n)
        run(out, *['x'] * 7, expected=255)  # guard traps before the read
        out.unlink()
    # Compact and explicit equivalents must emit the same machine code.
    lib.write_text(lib.read_text().replace('(left u64 0)', '(inv (> self.left 0)) (left u64 0)')
                   .replace('(uses) ', '').replace('(heap 0) ', ''))
    run(*cmd, app, lib, '-o', out)
    assert read_exe(out) == previous
    out.unlink()
    reject_output(4, out, *cmd, app)  # unresolved import
    reject_output(3, out, *cmd, app, lib, app)  # duplicate module
    original = app.read_bytes()
    run(*cmd, app, lib, '-o', app, expected=1)
    assert app.read_bytes() == original
    run(*cmd, lib, app, '--out', out, expected=1)
    assert not out.exists() and not out.is_symlink()
    other = tmp / 'other.blade'
    other.write_text(lib.read_text().replace('PairLib', 'Other'))
    app.write_text(app.read_text().replace('import PairLib', 'import PairLib Other'))
    for libs in ((lib, other), (other, lib)):
        reject_output(11, out, *cmd, app, *libs)  # ambiguous import
    for expr, status in [('(/ 1 0)', 6), ('(- 0 1)', 6), ('(>> 1 64)', 6),
                         ('(+ 18446744073709551615 1)', 6), ('(argc 2)', 34),
                         ('missing', 12), ('true', 21), ('(+ 1)', 3)]:
        app.write_text(demo(expr))
        reject_output(status, out, *cmd, app, lib)
    app.write_text(demo('Answer.Yes').replace('(import)', '(import) (enum Answer u64 (Yes 42))'))
    run(*cmd, app, '-o', out)
    run(out, expected=42)
    out.unlink()
    # A field and a local of the same name remain distinct.
    app.write_text('''(module Demo (export main) (import)
      (struct S (layout 8 8) (inv (<= self.x 10)) (x u64 0))
      (fn main (params) u64 (bounds (stack 256) (steps 128))
        (body (let (mut r) (type S)) (set! r.x 5) (let x 7) (return (+ x r.x)))))''')
    run(*cmd, '--nonfunc', app, '-o', out)
    run(out, expected=12)
    out.unlink()
    app.write_text(app.read_text().replace('self.x', 'self.unknown'))
    reject_output(42, out, *cmd, app)
    # Omitting heap declares zero, not an unbounded allocation allowance.
    app.write_text(demo('(len (mmap 8))').replace('(bounds', '(uses linux) (bounds'))
    reject_output(52, out, *cmd, '--nonfunc', app)
    app.write_text(demo('9'))
    lib.write_text('(module Bad (export) (import) (struct Bad (layout 8 8) (x u64 4)))')
    reject_output(6, out, *cmd, app, lib)


def binding_cases(tmp, compiler, vm):
    app, out = tmp / 'binding.blade', tmp / 'binding'
    for params, stmt in [('', '(let x.y 7)'), ('', '(let (mut x.y) (type u64))'),
                         ('', '(for i.x 0 1 (body))'), ('(x.y u64)', '')]:
        app.write_text(f"""(module Demo (export main) (import)
          (fn f (params {params}) u64 {BOUNDS} (body {stmt} (return 0)))
          (fn main (params) u64 {BOUNDS} (body (return 0))))""")
        for command, status, message in [
                ([compiler, 'build'], 9, b'error[E003]: dotted local binding'),
                ([vm, ROOT / 'boot' / 'boot.lisp'], 1, b'dotted local binding')]:
            error = checked(*command, app, '-o', out, status=status, error=None)
            assert message in error.stderr, error.stderr
            assert not out.exists() and not out.is_symlink()


def retired_forms(tmp, compiler, vm):
    app, out = tmp / 'retired.blade', tmp / 'retired'
    for decl, attr, statement, reason, hint in [
            ('(meta checked-slices true)', '', '', b'unexpected meta', b'write the attribute directly'),
            ('', '(meta ct true)', '', b'unexpected meta', b'write the attribute directly'),
            ('', '', '(call sink)', b'retired form', b'(let _ (f args...))'),
            ('', '', '(var n u64 1)', b'retired form', b'(let (mut x)'),
            ('', '', '(put data 0 1)', b'retired form', b'(set! (at buffer'),
            ('', '', '(let x (field r value))', b'retired form', b'record.member'),
            ('', '', '(set! (field r value) 1)', b'not assignable', b'record.member')]:
        app.write_text(f"""(module Demo (export main) (import) {decl}
          (struct R (value u64))
          (fn sink (params) unit {BOUNDS} (body unit))
          (fn main (params) u64 {attr} {BOUNDS}
            (body (let (mut data) (type (array u8 2)))
              (let (mut r) (type R)) {statement} (return 0))))""")
        for command, status, message in [
                ([compiler, 'build'], 3, b'error[E003]'),
                ([vm, ROOT / 'boot' / 'boot.lisp'], 1, reason)]:
            error = checked(*command, app, '-o', out, status=status, error=None)
            assert message in error.stderr, error.stderr
            if status == 3:
                assert hint in error.stderr, error.stderr
            assert not out.exists() and not out.is_symlink()


def lookup_cases(tmp, vm):
    # More symbols than slots force collisions. Also check an imported
    # field whose type name means something else in the caller.
    lib, app, out = tmp / 'owner.blade', tmp / 'consumer.blade', tmp / 'names'
    lib.write_text(f'''(module Owner (export Box Word make) (import)
        (struct Word (open-record) (n u32)) (struct Box (open-record) (value Word))
        (fn make (params) Box {BOUNDS} (body (return (Box (Word 1024))))))''')
    names = range(1025)
    decls = ' '.join(f'(const k{i} u64 {i})' for i in names)
    checks = ' '.join(f'(when (!= k{i} {i}) (body (return 1)))' for i in names)
    app.write_text(f'''(module Consumer (export main) (import Owner) (struct Word (n u8))
        {decls} (fn main (params) u64 (bounds (stack 256) (steps 65536))
        (body {checks} (let b (make)) (return (u64 (>> b.value.n 8))))))''')
    boot = (vm, ROOT / 'boot' / 'boot.lisp', app, lib, '-o', out)
    run(*boot)
    read_exe(out)
    run(out, expected=4)
    out.unlink()
    app.write_text(app.read_text().replace('(fn main', '(const k0 u64 7) (fn main'))
    error = checked(*boot, status=1, error=None)
    assert b'duplicate declaration' in error.stderr
    assert not out.exists() and not out.is_symlink()


def operand_cases(tmp, compiler):
    # Cross both signed-disp8 boundaries with parameters and local copies.
    ns = range(1, 19)
    params = ' '.join(f'(p{i} u64)' for i in ns)
    args = ' '.join(map(str, ns))
    copies = ' '.join(f'(let (mut x{i}) (type u64 p{i}))' for i in ns)
    tests = [f'(== x{i} {i})' for i in ns] + [
        '(== (+ x1 127) 128)', '(== (- x5 4) 1)', '(== (* x3 42) 126)',
        '(== (& x7 5) 5)', '(== (| x5 2) 7)', '(== (^ x7 5) 2)',
        '(> x2 1)', '(>= x2 2)', '(<= x3 3)', '(!= x1 2)',
        '(== (+ x1 128) 129)', '(== (+ x1 255) 256)',
        '(== (+ x1 4294967295) 4294967296)',
        '(< a 0)', '(<= b 0)', '(== (+ c 2) 1)', '(== d 65535)',
        '(== a b)', '(== b c)', '(== (+ x1 c) 0)', '(== (+ x1 d) 65536)',
        '(and (< a x1) (and (>= x2 x1) (== x1 p1)))',
        '(not (or (not (== x18 p18)) (or (> a b) (!= p17 x17))))',
        '(or (and false (== (at "a" (argc)) 0)) (not false))',
        '(and (or true (== (at "a" (argc)) 0)) (not (and true false)))',
        '(== (len buf) 4)', '(== (at buf 3) 65535)',
        '(== (at (view-as u32 buf) 1) 4294901760)',
        '(== (at (view-as u64 buf) 0) 18446462598732840960)',
    ]
    checks = ' '.join(f'(when (not {expr}) (body (return {i})))'
                      for i, expr in enumerate(tests, 1))
    source = tmp / 'operands.blade'
    source.write_text(f'''(module Operands (export main) (import)
      (fn test (params {params}) u64 (uses) (bounds (stack 512) (heap 0) (steps 4096))
        (body {copies} (let (mut a) (type i8 (i8 255))) (let (mut b) (type i16 (i16 65535)))
              (let (mut c) (type i32 (i32 4294967295)))
              (let (mut d) (type u16 65535))
              (let (mut buf) (type (array u16 4))) (set! (at buf 3) d)
              {checks} (return 0)))
      (fn main (params) u64 (uses) (bounds (stack 1024) (heap 0) (steps 8192))
        (body (return (test {args})))))''')
    sizes = []
    for mode in ('dev', 'release'):
        out = tmp / f'operands-{mode}'
        run(compiler, '--internal-' + mode, source, '-o', out)
        sizes.append(len(read_exe(out)))
        run(out)
    assert sizes[1] < sizes[0]
    for expr in ('(/ 8 (- (argc) 1))', '(>> 1 (+ 63 (argc)))'):
        source.write_text(demo(expr))
        out.unlink()
        run(compiler, '--internal-release', source, '-o', out)
        run(out, expected=255)


def encoding_cases(tmp, root):
    # Relate the isolated ISA vectors to real bootstrap and checked output.
    # Inspect the guards on a small probe; scanning the entire compiler
    # for their opcodes would also find opcode literals in data.
    hx = bytes.fromhex
    assert hx('48c1e903 f348a7 7507 88d1 80e107 f3a6') in read_exe(root / 'lisp0')
    stage0 = read_exe(root / 'blade0')
    assert any(hx(f'f30f6f48{d:02x} f30f6f00 f30f7f07 f30f7f4f{d:02x}') in stage0
               for d in range(1, 17))
    assert any(hx(f'660fefc0 f30f7f00 f30f7f40{d:02x}') in stage0 for d in range(17))
    probe = tmp / 'encodings'
    run(root / 'blade_rel', 'build', ROOT / 'test/reference/encodings.blade', '-o', probe)
    image = read_exe(probe)
    assert image[141:153] == hx('bfff000000 b8e7000000 0f05')

    def witness(prefix, suffix):
        # Each rel32 ends just before its own fall-through instruction.
        before, after = hx(prefix), hx(suffix)
        sites = []
        start = 0
        while (pos := image.find(before, start)) >= 0:
            start = pos + 1
            end = pos + len(before) + 4
            if image.startswith(after, end):
                delta = int.from_bytes(image[end-4:end], 'little', signed=True)
                assert end + delta == 141, (pos, prefix)
                sites.append(end)
        assert sites, (prefix, suffix)
        return sites

    witness('483b4808 0f83', '488b00 488d0488')
    witness('4889c1 58 5a 4839d1 0f83', '488d0488')
    witness('4889c1 58 5a 4839d1 0f83', '486bc90c 4801c8')
    for width, load in [(2, '0fb700'), (4, '8b00'), (8, '488b00')]:
        for end in witness(f'488b5008 4883ea{width:02x} 0f82', '4839d1 0f87'):
            assert end + 9 in witness('4839d1 0f87', '488b00 4801c8 ' + load)
    # The last eight-byte window is exactly in bounds. One extra argument
    # trips the window check; two also exceed the array subscript limit.
    run(probe, expected=3 + 7 + 3 * ord('1'))
    run(probe, 'a', expected=255)
    run(probe, 'a', 'b', expected=255)


def expression_cases(tmp, compiler):
    # Run only after the seed-only fixed points. The C model neither reads
    # the Blade source nor supplies any artifact to bootstrap.sh.
    base = ROOT / 'test' / 'reference' / 'expressions'
    reference = tmp / 'reference'
    checked('cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-pedantic',
            base.with_suffix('.c'), '-o', reference)
    expected = checked(reference).stdout
    assert len(expected) == 1024 * 8
    source = base.with_suffix('.blade')
    text = source.read_text()
    call = '(mix (mut-ref p.left) (mut-ref p.right))'
    assert text.count(call) == 1
    invalid = tmp / 'overlap.blade'
    invalid.write_text(text.replace(call, call.replace('p.right', 'p.left')))
    for tier in ('--internal-dev', '--internal-release', 'build'):
        out = tmp / f'expr-{tier}'
        run(compiler, tier, source, '-o', out)
        assert checked(out).stdout == expected, tier
        out.unlink()
        refused = checked(compiler, tier, invalid, '-o', out, status=24, error=None)
        assert b'error[E024]' in refused.stderr and not out.exists() and not out.is_symlink()
    print('expression_cross_checks=3072 overlapping_loans_rejected=3')


def check_replay(tmp, compiler):
    def reject_mutant(original, changed, status, *program):
        mutated, altered = tmp / original.name, tmp / 'altered'
        mutated.write_text(changed)
        sources = [mutated if p == original else p for p in SOURCES]
        altered.unlink(missing_ok=True)
        run(compiler, '--internal-dev', *sources, '-o', altered)
        assert read_exe(altered) != read_exe(compiler)
        for mode in ('dev', 'release'):
            reject_output(status, tmp / 'forbidden', altered, '--internal-' + mode, *program)

    # A compiler whose kernel always refuses must not publish the next stage.
    kernel = ROOT / 'src/kernel.blade'
    text = kernel.read_text()
    marker = text.index('(body', text.index('(fn verify')) + len('(body')
    reject_mutant(kernel, text[:marker] + ' (return false)' + text[marker:], 6, *SOURCES)

    # A changed call target, guard, or return sequence must invalidate
    # the projection before accepting the checked fall-through assumption.
    direct = ROOT / 'src/direct.blade'
    text = direct.read_text()
    source = tmp / 'indexed.blade'
    source.write_text(demo('(at "abc" 1)'))
    for old, new in [('0xd139485a9148', '0xc139485a9148'),
                     ('(branch o 0xe8) 153', '(branch o 0xe8) 154'),
                     ('(le o 0xc357 2)', '(le o 0xc356 2)')]:
        assert text.count(old) == 1
        reject_mutant(direct, text.replace(old, new), 8, source)


def test_bootstrap(samples=1):
    assert samples > 0
    with workspace() as tmp:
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
                read_exe(root / name)
            images = {name: read_exe(root / name) for name in
                      ('blade0', 'blade1', 'blade2', 'blade_rel', 'blade_rel2')}
            assert images['blade1'] == images['blade2']
            assert images['blade_rel'] == images['blade_rel2']
            assert len(set(images.values())) == 3
            assert baseline is None or images == baseline
            baseline = images
            for mode, name in [('dev', 'blade1'), ('release', 'blade_rel')]:
                out = root / mode
                timings[mode].append(run(root / name, '--internal-' + mode, *SOURCES,
                                         '-o', out, env=env))
                assert read_exe(out) == images[name]
        run(root / 'blade_rel2', '--internal-dev', *SOURCES, '-o', tmp / 'roundtrip')
        assert read_exe(tmp / 'roundtrip') == images['blade1']
        for name in images:
            for mode in ('dev', 'release'):
                verified_cases(tmp, root / name, mode)
                module_cases(tmp, root / name, mode)
        binding_cases(tmp, root / 'blade_rel', root / 'lisp0')
        retired_forms(tmp, root / 'blade_rel', root / 'lisp0')
        lookup_cases(tmp, root / 'lisp0')
        operand_cases(tmp, root / 'blade_rel')
        check_replay(tmp, root / 'blade1')
        expression_cases(tmp, root / 'blade_rel')
        encoding_cases(tmp, root)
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
