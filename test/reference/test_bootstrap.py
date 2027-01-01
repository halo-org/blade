"""Check the seed-only build, fixed points, and native compiler behavior."""

import argparse
from hashlib import sha256
from itertools import product
import re
from select import select
import shutil
from statistics import median
from struct import pack
import subprocess
from time import perf_counter_ns

from cross_fuzz import check_cross_fuzz
from native_cli import ROOT, checked, forms, read_exe, workspace
from test_hex0 import bootstrap
from window_cases import WINDOW_SOURCE, check_windows

SOURCES = sorted((ROOT / 'compiler').glob('*/*.blade'))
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
    return ('(module Demo (export main) (import) (contract main (params) (returns u64) (uses) '
            f'(bounds (stack 64) (steps 64))) (fn main () (return {expr})))')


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
      (contract main (params) (returns u64) (uses linux) {BOUNDS})
      (fn main ()
        (let p (make 12)) (let a (mmap 8))
        (set! (at a 1) p.right) (return (+ p.left (at a (argc))))))''')
    previous = None
    for n in (3, 37):
        lib.write_text(f'''(module PairLib (export Pair make) (import)
          (struct Pair (open-record) (layout 16 8) (left u64 0) (right u64 8))
          (contract make (params (x u64)) (returns Pair) (uses) {BOUNDS})
          (fn make (x)
            (return (Pair x {n}))))''')
        run(*cmd, app, lib, '-o', out)
        image = read_exe(out)
        assert image != previous
        previous = image
        run(out, expected=12 + n)
        run(out, *['x'] * 7, expected=255)  # guard traps before the read
        out.unlink()
    # Compact and explicit equivalents must emit the same machine code.
    lib.write_text(lib.read_text().replace('(left u64 0)', '(inv (> self.left 0)) (left u64 0)')
                   .replace('(heap 0) ', ''))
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
        source = demo(expr)
        if expr == '(argc 2)':
            source = source.replace('(uses)', '(uses linux)')
        app.write_text(source)
        reject_output(status, out, *cmd, app, lib)
    app.write_text(demo('Answer.Yes').replace('(import)', '(import) (enum Answer u64 (Yes 42))'))
    run(*cmd, app, '-o', out)
    run(out, expected=42)
    out.unlink()
    # A field and a local of the same name remain distinct.
    app.write_text('''(module Demo (export main) (import)
      (struct S (layout 8 8) (inv (<= self.x 10)) (x u64 0))
      (contract main (params) (returns u64) (uses) (bounds (stack 256) (steps 128)))
      (fn main ()
        (let (mut r) (type S)) (set! r.x 5) (let x 7) (return (+ x r.x))))''')
    run(*cmd, '--nonfunc', app, '-o', out)
    run(out, expected=12)
    out.unlink()
    app.write_text(app.read_text().replace('self.x', 'self.unknown'))
    reject_output(42, out, *cmd, app)
    # Omitting heap declares zero, not an unbounded allocation allowance.
    app.write_text(demo('(len (mmap 8))').replace('(uses)', '(uses linux)'))
    reject_output(52, out, *cmd, '--nonfunc', app)
    app.write_text(demo('9'))
    lib.write_text('(module Bad (export) (import) (struct Bad (layout 8 8) (x u64 4)))')
    reject_output(6, out, *cmd, app, lib)


def binding_cases(tmp, compiler, vm):
    app, out = tmp / 'binding.blade', tmp / 'binding'
    for params, stmt in [('', '(let x.y 7)'), ('', '(let (mut x.y) (type u64))'),
                         ('', '(for i.x 0 1 (assert true))'), ('(x.y u64)', '')]:
        app.write_text(f"""(module Demo (export main) (import)
          (contract f (params {params}) (returns u64) {BOUNDS})
          (fn f ({'x.y' if params else ''}) {stmt} (return 0))
          (contract main (params) (returns u64) (uses) {BOUNDS})
          (fn main () (return 0)))""")
        # Dotted parameters are rejected during contract validation;
        # the other binders are checked when lowering the function body.
        native = ((4, b'error[E004]: contract input must be an undotted name')
                  if params else (9, b'error[E003]: dotted local binding'))
        for command, status, message in [
                ([compiler, 'build'], *native),
                ([vm, ROOT / 'bootstrap' / 'compiler' / 'boot.lisp'], 1, b'dotted local binding')]:
            error = checked(*command, app, '-o', out, status=status, error=None)
            assert message in error.stderr, error.stderr
            assert not out.exists() and not out.is_symlink()


def retired_forms(tmp, compiler, vm):
    app, out = tmp / 'retired.blade', tmp / 'retired'

    def reject(reason, hint):
        for command, status, message in [
                ([compiler, 'build'], 3, b'error[E003]'),
                ([vm, ROOT / 'bootstrap' / 'compiler' / 'boot.lisp'], 1, reason)]:
            error = checked(*command, app, '-o', out, status=status, error=None)
            assert message in error.stderr, error.stderr
            if status == 3 and hint:
                assert hint in error.stderr, error.stderr
            assert not out.exists() and not out.is_symlink()

    for implementation, reason, hint in [
            ('(params) 0', b'too many function binders', b'write parameters'),
            ('() (body 0)', b'retired form', b'write the items directly'),
            ('() (for i 0 1 (invariant true)) 0', b'missing statement', None),
            ('() (while false (decreases 0)) 0', b'missing statement', None),
            ('() (when false) 0', b'missing statement', None),
            ('()', b'missing implementation', None)]:
        app.write_text(f"""(module Demo (export main) (import)
          (contract main (params) (returns u64) (uses))
          (fn main {implementation}))""")
        reject(reason, hint)
    for decl, attr, statement, reason, hint in [
            ('(meta checked-slices true)', '', '', b'unexpected meta', b'write the attribute directly'),
            ('', '(meta ct true)', '', b'invalid contract clause', b'write the attribute directly'),
            ('', '', '(call sink)', b'retired form', b'(let _ (f args...))'),
            ('', '', '(var n u64 1)', b'retired form', b'(let (mut x)'),
            ('', '', '(put data 0 1)', b'retired form', b'(set! (at buffer'),
            ('', '', '(let x (field r value))', b'retired form', b'record.member'),
            ('', '', '(set! (field r value) 1)', b'not assignable', b'record.member')]:
        app.write_text(f"""(module Demo (export main) (import) {decl}
          (struct R (value u64))
          (contract sink (params) (returns unit) {BOUNDS})
          (fn sink () unit)
          (contract main (params) (returns u64) {attr} {BOUNDS})
          (fn main ()
            (let (mut data) (type (array u8 2)))
            (let (mut r) (type R)) {statement} (return 0)))""")
        reject(reason, hint)


def lookup_cases(tmp, vm):
    # More symbols than slots force collisions. Also check an imported
    # field whose type name means something else in the caller.
    lib, app, out = tmp / 'owner.blade', tmp / 'consumer.blade', tmp / 'names'
    lib.write_text(f'''(module Owner (export Box Word make) (import)
        (struct Word (open-record) (n u32)) (struct Box (open-record) (value Word))
        (contract make (params) (returns Box) (uses) {BOUNDS})
        (fn make () (return (Box (Word 1024)))))''')
    names = range(1025)
    decls = ' '.join(f'(const k{i} u64 {i})' for i in names)
    checks = ' '.join(f'(when (!= k{i} {i}) (return 1))' for i in names)
    app.write_text(f'''(module Consumer (export main) (import Owner) (struct Word (n u8))
        {decls} (contract main (params) (returns u64) (uses) (bounds (stack 256) (steps 65536)))
        (fn main ()
          {checks} (let b (make)) (return (u64 (>> b.value.n 8)))))''')
    boot = (vm, ROOT / 'bootstrap' / 'compiler' / 'boot.lisp', app, lib, '-o', out)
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
    binders = ' '.join(f'p{i}' for i in ns)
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
    checks = ' '.join(f'(when (not {expr}) (return {i}))'
                      for i, expr in enumerate(tests, 1))
    source = tmp / 'operands.blade'
    source.write_text(f'''(module Operands (export main) (import)
      (contract test (params {params}) (returns u64) (uses linux) (bounds (stack 512) (heap 0) (steps 4096)))
      (fn test ({binders})
        {copies} (let (mut a) (type i8 (i8 255))) (let (mut b) (type i16 (i16 65535)))
        (let (mut c) (type i32 (i32 4294967295)))
        (let (mut d) (type u16 65535))
        (let (mut buf) (type (array u16 4))) (set! (at buf 3) d)
        {checks} (return 0))
      (contract main (params) (returns u64) (uses linux) (bounds (stack 1024) (heap 0) (steps 8192)))
      (fn main ()
        (return (test {args}))))''')
    sizes = []
    for mode in ('dev', 'release'):
        out = tmp / f'operands-{mode}'
        run(compiler, '--internal-' + mode, source, '-o', out)
        sizes.append(len(read_exe(out)))
        run(out)
    assert sizes[1] < sizes[0]
    for expr in ('(/ 8 (- (argc) 1))', '(>> 1 (+ 63 (argc)))'):
        source.write_text(demo(expr).replace("(uses)", "(uses linux)"))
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

    witness('483b4808 0f83', '488b00 8b0488')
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


def quotient_cases(tmp, root):
    # Keep the dividend dynamic so folding cannot substitute for the
    # checked power-of-two lowering. Include both imm32 mask boundaries.
    shifts = [1, 2, 7, 8, 15, 16, 31, 32, 33, 62, 63]
    probes = [(width, 1 << k) for width in (32, 64) for k in shifts if k < width]
    writes = []
    for width, divisor in probes:
        for op in ('/', '%'):
            expr = f'({op} (u{width} x) {divisor})'
            writes.append(f'(set! (at dst {len(writes)}) (u64 {expr}))')
    size = len(writes) + 1
    source = tmp / 'quotients.blade'
    source.write_text(f"""(module Quotients (export main) (import)
      (contract main (params) (returns u64) (uses linux) (bounds (stack 4096) (steps 1048576)))
      (fn main ()
        (let (mut src) (type (array u64 2)))
        (let (mut dst) (type (array u64 {size})))
        (assert (== (read 0 src) 16))
        (let x (at src 0))
        {' '.join(writes)}
        (let (mut sum) (type u64 0))
        (let start (at src 1))
        (for i start 5 (set! sum (+ sum i)))
        (for j 125 128 (set! sum (+ sum j)))
        (set! (at dst {size-1}) sum)
        (assert (== (write 1 dst) {size*8}))
        (return 0)))""")
    maximum = (1 << 64) - 1
    values = {0, maximum, 0xaaaaaaaa55555555, 0x55555555aaaaaaaa}
    values.update((1 << k) + d for k in shifts for d in (-1, 0, 1))
    dev, rel = root / 'blade1', root / 'blade_rel'
    runs = 0
    for compiler, mode in ((dev, '--internal-dev'), (rel, 'build'), (rel, '--internal-release')):
        out = tmp / ('quotients-' + mode)
        run(compiler, mode, '--nonfunc', source, '-o', out)
        for verifier in dev, rel:
            run(verifier, 'verify', out)
        for x in sorted(values):
            results = []
            for width, divisor in probes:
                results.extend(divmod(x % (1 << width), divisor))
            for start in (0, 4, 5, 6, maximum):
                total = sum(range(start, 5)) + sum(range(125, 128))
                actual = checked(out, data=pack('<QQ', x, start)).stdout
                assert actual == pack(f'<{size}Q', *results, total), (mode, x, start)
                runs += 1
    print(f'quotient_pairs={runs*len(probes)} counted_loop_runs={runs}')


def register_profiles(tmp, root, name, body):
    fixture = (ROOT / 'test/blade/codegen/register_homes.blade').read_text()
    source, wide = tmp / (name + '.blade'), tmp / (name + '-wide.blade')
    wide.write_text('''(module Wide (export) (import)
      (contract unused (params) (returns u64) (bounds (stack 32) (steps 8)) (stack-fuel 1))
      (fn unused () 0))''')
    source.write_text(fixture[:fixture.index('(contract main ')] + body)
    dev, rel = root / 'blade1', root / 'blade_rel'
    for compiler, mode in ((dev, '--internal-dev'), (rel, 'build'), (rel, '--internal-release')):
        for extra in ([], [wide]):
            out = tmp / (name + '-' + mode + str(len(extra)))
            run(compiler, mode, source, *extra, '-o', out)
            for verifier in dev, rel:
                run(verifier, 'verify', out)
            yield out


def register_cases(tmp, root):
    # Keep the original callees. Exercise the same mutable and immutable
    # bounds with register homes and with the stack-only calling convention.
    body = '''
      (contract main (params) (returns u64) (uses linux) (bounds (stack 16384) (steps 1125899906842624)))
      (fn main ()
        (let (mut src) (type (array u64 384)))
        (let (mut dst) (type (array u64 384)))
        (assert (== (read 0 src) 3072))
        (for i 0 64
          (let p (* i 6))
          (let n (at src p))
          (let x (at src (+ p 1)))
          (let limit (at src (+ p 2)))
          (let r (Range (i32 (at src (+ p 3))) (i32 (at src (+ p 5)))))
          (set! (at dst p) (indexed (u32 n)))
          (set! (at dst (+ p 1)) (snapshot n))
          (set! (at dst (+ p 2)) (dispatch n))
          (set! (at dst (+ p 3)) (limits x 2 3 4 5 6 7 8 9 limit))
          (set! (at dst (+ p 4)) (u64 (compare (i32 (at src (+ p 4))) (ref r))))
          (set! (at dst (+ p 5)) (forward x)))
        (assert (== (write 1 dst) 3072)) 0))'''
    maximum = (1 << 64) - 1
    values = (0, 2**32 - 1, 2**32, 2**63, maximum - 44, maximum - 43, maximum - 1, maximum)
    low, high = -(2**31), 2**31 - 1
    intervals = ((low, low, high), (low, -1, high), (low, high, high), (-1, -2, 0),
                 (-1, -1, 0), (-1, 0, 0), (0, 0, 1), (high, 0, low))
    batches = []
    for n, delta in product((0, 1, 2, 7, 31, 127, 128, 255), (-1, 0, 1)):
        data, expected = bytearray(), bytearray()
        for x, (lo, v, hi) in product(values, intervals):
            total = (x + 44) & maximum
            limit = (total + delta) & maximum
            data += pack('<QQQqqq', n, x, limit, lo, v, hi)
            expected += pack('<6Q', sum(range(3, n + 2)), sum(range(2, n + 2)),
                             sum(range(2, n + 4)), total if total >= limit else 0,
                             lo <= v < hi, 18)
        batches.append((data, expected))
    rows = 0
    for out in register_profiles(tmp, root, 'homes', body):
        for i, (data, expected) in enumerate(batches):
            assert checked(out, data=data).stdout == expected, (out, i)
            rows += 64
    print(f'register_home_rows={rows}')


def operand_rows(tmp, root):
    # Both operands update the same counter. Reversing a comparison in the
    # instruction stream cannot reverse those effects. The nested call on
    # the right also forces the left value to survive a call boundary.
    body = '''
      (contract main (params) (returns u64) (uses linux) (bounds (stack 16384) (steps 1125899906842624)))
      (fn main ()
        (let (mut src) (type (array u64 256)))
        (let (mut dst) (type (array u64 512)))
        (let (mut a) (type (array u8 384)))
        (let (mut c) (type Counter))
        (assert (== c.n 0))
        (for i 0 384
          (assert (== (at a i) 0))
          (set! (at a i) (u8 (+ (* i 73) 17))))
        (assert (== (read 0 src) 2048))
        (for i 0 64
          (let p (* i 4)) (let q (* i 8))
          (set! c.n (at src p))
          (let d (at src (+ p 1)))
          (set! (at dst q) (u64 (< (tick (mut-ref c)) (- (tick (mut-ref c)) d))))
          (set! (at dst (+ q 1)) (u64 (>= (tick (mut-ref c)) (- (tick (mut-ref c)) d))))
          (set! (at dst (+ q 2)) (u64 (> (i32 (tick (mut-ref c))) (i32 (- (tick (mut-ref c)) d)))))
          (set! (at dst (+ q 3)) (u64 (<= (i32 (tick (mut-ref c))) (i32 (- (tick (mut-ref c)) d)))))
          (set! (at dst (+ q 4)) (- (tick (mut-ref c)) (tick (mut-ref c))))
          (set! (at dst (+ q 5)) (narrow a (u32 (at src (+ p 2)))))
          (set! (at dst (+ q 6)) (wide a (at src (+ p 3))))
          (set! (at dst (+ q 7)) c.n))
        (assert (== (write 1 dst) 4096)) 0))'''

    def signed(x):
        return (x + 2**31) % 2**32 - 2**31

    mask = 2**64-1
    octets = bytes((i*73+17) & 255 for i in range(384))
    values = [(x+k) & mask for x in (0, 2**31, 2**32, 2**63) for k in range(-12, 4)]
    batches = []
    for d in (0, 1, 2, 2**31-1, 2**31, 2**32, 2**63, mask):
        data, expected = bytearray(), bytearray()
        for i, x in enumerate(values):
            idx = 64*len(batches)+i
            lo, hi = idx % 257 - 1, 127 + idx % 130
            data += pack('<4Q', x, d, lo % 2**32, hi)
            small = octets[lo+1]*256 + octets[lo+128]
            large = octets[hi-127]*256 + octets[hi+127]
            expected += pack('<8Q', ((x+1) & mask) < ((x+2-d) & mask),
                             ((x+3) & mask) >= ((x+4-d) & mask),
                             signed(x+5) > signed(x+6-d), signed(x+7) <= signed(x+8-d),
                             mask, small, large, (x+10) & mask)
        batches.append((data, expected))
    rows = traps = 0
    for out in register_profiles(tmp, root, 'ordered', body):
        for data, expected in batches:
            assert checked(out, data=data).stdout == expected, out
            rows += 64
        for item in (0, 63):
            for col, bad in [(2, (256, 382, 383, 2**32-128, 2**32-2)),
                             (3, (126, 257, 2**64-127, mask))]:
                for value in bad:
                    altered = bytearray(batches[0][0])
                    at = (4*item+col)*8
                    altered[at:at+8] = pack('<Q', value)
                    assert not checked(out, data=altered, status=255).stdout
                    traps += 1
    assert (rows, traps) == (3072, 108)
    print(f'ordered_operand_rows={rows} index_traps={traps}')


def arithmetic_rows(tmp, root):
    # Feed signed and unsigned views of each word to different operators.
    # Check truncation toward zero without floating point or Python floor
    # division on negative operands, and mask only the left shift result.
    rows = traps = 0
    for width in (8, 16, 32, 64):
        body = f"""
          (contract main (params) (returns u64) (uses linux) (bounds (stack 16384) (steps 1125899906842624)))
          (fn main ()
            (let (mut src) (type (array u64 192)))
            (let (mut dst) (type (array u64 256)))
            (assert (== (read 0 src) 1536))
            (for i 0 64
              (let p (* i 3)) (let q (* i 4))
              (let x (i{width} (at src p)))
              (let y (i{width} (at src (+ p 1))))
              (let k (u{width} (at src (+ p 2))))
              (set! (at dst q) (u64 (/ x y)))
              (set! (at dst (+ q 1)) (u64 (% x y)))
              (set! (at dst (+ q 2)) (u64 (<< (u{width} x) k)))
              (set! (at dst (+ q 3)) (u64 (>> (u{width} x) k))))
            (assert (== (write 1 dst) 2048)) 0))"""
        low = -(1 << (width-1))
        high, mask = ~low, (1 << width)-1
        batches = []
        for n, divisor in enumerate((1, -1, 2, -2, 3, -3, low, high)):
            data, expected = bytearray(), bytearray()
            for i in range(64):
                x = (low, -16, 0, high-15)[i//16] + i%16
                y = 5 if x == low and divisor == -1 else divisor
                k = (i+n) % width
                data += pack('<qqQ', x, y, k)
                q = abs(x) // abs(y)
                if (x < 0) != (y < 0):
                    q = -q
                expected += pack('<qqQQ', q, x-q*y, (x << k) & mask, (x & mask) >> k)
            batches.append((data, expected))
        for out in register_profiles(tmp, root, f'arithmetic{width}', body):
            for data, expected in batches:
                assert checked(out, data=data).stdout == expected, out
                rows += 64
            for item in (0, 63):
                for col, bad in ((1, 0), (2, width), (2, width+1), (2, mask)):
                    altered = bytearray(batches[0][0])
                    at = (3*item+col)*8
                    altered[at:at+8] = pack('<Q', bad)
                    assert not checked(out, data=altered, status=255).stdout
                    traps += 1
    assert (rows, traps) == (12288, 192)
    print(f'signed_division_shift_rows={rows} arithmetic_traps={traps}')


def double_word_rows(tmp, root):
    # The high word may wrap while combining the high limbs or while
    # carrying or borrowing one from the low limbs. Use one Python
    # integer per double-width value, not the emitted overflow predicates.
    rows = 0
    for width in (8, 16, 32, 64):
        body = f"""
          (contract main (params) (returns u64) (uses linux) (bounds (stack 16384) (steps 1125899906842624)))
          (fn main ()
            (let (mut src) (type (array u64 256)))
            (let (mut dst) (type (array u64 384)))
            (assert (== (read 0 src) 2048))
            (for i 0 64
              (let p (* i 4)) (let q (* i 6))
              (let a (u{width} (at src p)))
              (let b (u{width} (at src (+ p 1))))
              (let x (u{width} (at src (+ p 2))))
              (let y (u{width} (at src (+ p 3))))
              (let sum (+ a x)) (let high (+ b y))
              (let upper (+ high (u{width} (< sum a))))
              (let diff (- a x)) (let high-diff (- b y))
              (let top (- high-diff (u{width} (> diff a))))
              (set! (at dst q) sum)
              (set! (at dst (+ q 1)) upper)
              (set! (at dst (+ q 2)) (u64 (or (< high b) (< upper high))))
              (set! (at dst (+ q 3)) diff)
              (set! (at dst (+ q 4)) top)
              (set! (at dst (+ q 5)) (u64 (or (> high-diff b) (> top high-diff)))))
            (assert (== (write 1 dst) 3072)) 0))"""
        half = 1 << (width-1)
        mask = 2*half-1
        values = (0, 1, 2, half-1, half, half+1, mask-1, mask)
        batches = []
        for a, b in product(values, repeat=2):
            left = (b << width) | a
            data, expected = bytearray(), bytearray()
            for x, y in product(values, repeat=2):
                right = (y << width) | x
                data += pack('<4Q', a, b, x, y)
                total, diff = left+right, left-right
                expected += pack('<6Q', total & mask, (total >> width) & mask,
                                 total >> (2*width), diff & mask,
                                 (diff >> width) & mask, diff < 0)
            batches.append((data, expected))
        for out in register_profiles(tmp, root, f'limbs{width}', body):
            for i, (data, expected) in enumerate(batches):
                assert checked(out, data=data).stdout == expected, (out, i)
                rows += 64
    assert rows == 98304
    print(f'double_word_rows={rows}')


def comparison_rows(tmp, root):
    # The low limb breaks ties as an unsigned word even when the high
    # limb is signed. Compare complete Python integers, including inputs
    # whose nonzero upper bits must disappear before the comparison.
    rows = 0
    for width in (8, 16, 32, 64):
        body = f"""
          (contract main (params) (returns u64) (uses linux) (bounds (stack 16384) (steps 1125899906842624)))
          (fn main ()
            (let (mut src) (type (array u64 256)))
            (let (mut dst) (type (array u64 256)))
            (assert (== (read 0 src) 2048))
            (for i 0 64
              (let p (* i 4))
              (let lo (u{width} (at src p)))
              (let hi (u{width} (at src (+ p 1))))
              (let x (u{width} (at src (+ p 2))))
              (let y (u{width} (at src (+ p 3))))
              (let lower (and (== hi y) (< lo x)))
              (let upper (and (== hi y) (>= lo x)))
              (set! (at dst p) (u64 (or (< hi y) lower)))
              (set! (at dst (+ p 1)) (u64 (or (> hi y) upper)))
              (set! (at dst (+ p 2)) (u64 (or (< (i{width} hi) (i{width} y)) lower)))
              (set! (at dst (+ p 3)) (u64 (or (> (i{width} hi) (i{width} y)) upper))))
            (assert (== (write 1 dst) 2048)) 0))"""
        sign = 1 << (2*width-1)
        half = 1 << (width-1)
        mask = 2*half-1
        padding = (1 << 64)-1-mask
        values = (0, 1, 2, half-1, half, half+1, mask-1, mask)
        batches = []
        for lo, hi in product(values, repeat=2):
            left = (hi << width) | lo
            signed_left = left if left < sign else left - 2*sign
            data, expected = bytearray(), bytearray()
            for x, y in product(values, repeat=2):
                data += pack('<4Q', lo | padding, hi, x, y | padding)
                right = (y << width) | x
                signed_right = right if right < sign else right - 2*sign
                expected += pack('<4Q', left < right, left >= right,
                                 signed_left < signed_right, signed_left >= signed_right)
            batches.append((data, expected))
        for out in register_profiles(tmp, root, f'compare{width}', body):
            for i, (data, expected) in enumerate(batches):
                assert checked(out, data=data).stdout == expected, (out, i)
                rows += 64
    assert rows == 98304
    print(f'double_word_comparisons={rows}')


def window_rows(tmp, root):
    # Slide a word-sized window across two limbs, with zero fill beyond
    # the high word. No branch may evaluate a shift by its operand width.
    rows = 0
    for width in (8, 16, 32, 64):
        body = f"""
          (contract extract (params (lo u{width}) (hi u{width}) (k u{width})) (returns u{width})
            (bounds (stack 256) (steps 1024)))
          (fn extract (lo hi k)
            (when (== k 0) (return lo))
            (when (>= k {2*width}) (return 0))
            (when (>= k {width}) (return (>> hi (- k {width}))))
            (return (| (>> lo k) (<< hi (- (u{width} {width}) k)))))
          (contract main (params) (returns u64) (uses linux) (bounds (stack 16384) (steps 1125899906842624)))
          (fn main ()
            (let (mut src) (type (array u64 192)))
            (let (mut dst) (type (array u64 64)))
            (assert (== (read 0 src) 1536))
            (for i 0 64
              (let p (* i 3))
              (let lo (u{width} (at src p)))
              (let hi (u{width} (at src (+ p 1))))
              (let k (u{width} (at src (+ p 2))))
              (set! (at dst i) (extract lo hi k)))
            (assert (== (write 1 dst) 512)) 0))"""
        half = 1 << (width-1)
        mask = 2*half-1
        padding = (1 << 64)-1-mask
        values = (0, 1, mask//3, half-1, half, half+1, 2*mask//3, mask)
        batches = []
        for k in range(2*width+1):
            data, expected = bytearray(), bytearray()
            for lo, hi in product(values, repeat=2):
                data += pack('<3Q', lo | padding, hi, k | padding)
                expected += pack('<Q', (((hi << width) | lo) >> k) & mask)
            batches.append((data, expected))
        for out in register_profiles(tmp, root, f'window{width}', body):
            for k, (data, expected) in enumerate(batches):
                assert checked(out, data=data).stdout == expected, (out, k)
                rows += 64
    assert rows == 93696
    print(f'double_word_windows={rows}')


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


def loan_cases(tmp, root):
    # Borrow the middle row as a whole, then check a single cell against
    # it in both argument orders. Touching endpoints are disjoint.
    source, out = tmp / 'loans.blade', tmp / 'loans'
    accepted = rejected = 0
    for width, right, kind, reverse, row in product(
            (1, 2, 4, 8), (False, True), ('ref', 'mut-ref'), (False, True), range(3)):
        field = 'right' if right else 'left'
        slot = 2 * row + right
        start = slot * width
        overlap = start < 4 * width and 2 * width < start + width
        value = (1 << (8 * width - 1)) + 37
        parent = f'rows bytes [{2 * width}, {4 * width})'
        child = f'rows bytes [{start}, {start + width})'
        params = [f'(src ({kind} Pair))', '(dst (mut-ref Cell))']
        args = [f'({kind} (at rows 1))', f'(mut-ref (at rows {row} {field}))']
        if reverse:
            params.reverse()
            args.reverse()
        source.write_text(f'''(module Loans (export main) (import)
          (struct Cell (n u{8 * width})) (struct Pair (left Cell) (right Cell))
          (contract copy (params {' '.join(params)}) (returns unit))
          (fn copy ({'dst src' if reverse else 'src dst'}) (let r src.right) (set! dst.n r.n))
          (contract main (params) (returns u64) (uses linux) (bounds (stack 1024) (steps 1048576))
            (ensures (== result 0)))
          (fn main ()
            (let (mut rows) (type (array Pair 3)))
            (for i 0 3
              (set! (at rows i) (Pair (Cell (u{8 * width} (+ i 1))) (Cell (u{8 * width} (+ i 4))))))
            (set! (at rows 1 right) (Cell {value}))
            (copy {' '.join(args)})
            (let (mut data) (type (array u{8 * width} 6)))
            (for i 0 3 (let a (at rows i left)) (let b (at rows i right))
              (set! (at data (* i 2)) a.n) (set! (at data (+ (* i 2) 1)) b.n))
            (let bytes (view-as u8 data)) (let _ (write 1 bytes)) 0))''')
        cells = [1, 4, 2, value, 3, 6]
        cells[slot] = value
        expected = b''.join(x.to_bytes(width, 'little') for x in cells)
        for compiler, command in [(root / 'blade1', '--internal-dev'), (root / 'blade_rel', 'build')]:
            audit = [compiler, 'audit', '--strict', '--nonfunc', source]
            build = [compiler, command, '--nonfunc', source, '-o', out]
            if overlap:
                conflict = f'{parent} and {child}' if reverse else f'{child} and {parent}'
                for cmd in (audit, build):
                    p = checked(*cmd, status=24, error=None)
                    assert b'error[E024]' in p.stderr and conflict.encode() in p.stderr, p.stderr
                    assert not out.exists() and not out.is_symlink()
                    rejected += 1
            else:
                checked(*audit)
                checked(*build)
                assert checked(out).stdout == expected, (width, args)
                out.unlink()
                accepted += 1
    print(f'disjoint_loan_images={accepted} contained_loans_rejected={rejected}')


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
    kernel = ROOT / 'compiler/verification/kernel.blade'
    text = kernel.read_text()
    signature = '(fn verify (code vcs id cert count s)'
    assert text.count(signature) == 1
    marker = text.index(signature) + len(signature)
    reject_mutant(kernel, text[:marker] + ' (return false)' + text[marker:], 6, *SOURCES)

    # A changed call target, guard, or return sequence must invalidate
    # the projection before accepting the checked fall-through assumption.
    direct = ROOT / 'compiler/targets/direct.blade'
    text = direct.read_text()
    source = tmp / 'indexed.blade'
    source.write_text(demo('(at "abc" 1)'))
    for old, new in [('0xd139485a9148', '0xc139485a9148'),
                     ('(rel (mut-ref c.out) branch-offset 153', '(rel (mut-ref c.out) branch-offset 154'),
                     ('(le16 (mut-ref c.out) 0xc357)', '(le16 (mut-ref c.out) 0xc356)')]:
        assert text.count(old) == 1
        reject_mutant(direct, text.replace(old, new), 8, source)


APP = '''(module App (export main) (import Gauge)
  (spec-fn known-score (params (value u64)) (returns bool) (<= value 255))
  (contract main (params) (returns u64) (uses) (ensures (known-score result)))
  (fn main () (score "abcd" (Pair 3 5))))
'''
GAUGE = '''(module Gauge
  (export Pair score Limit)
  (import Seq)
  (struct Pair (open-record) (x u64) (y u64))
  (contract bump (params (n u64)) (returns u64))
  (fn bump (n) (^ n 1))
  (const Limit u64 (comptime (bump 99)))
  (contract total (params (p Pair)) (returns u64) (uses (read p)))
  (fn total ((a b)) (if (< a b) (| a b) a))
  (contract score (params (xs (slice u8)) (p Pair)) (returns u64)
    (uses (read xs p))
    (ensures (<= result 255)))
  (fn score (xs p)
    (let threshold (u8 Limit))
    (let n (count-if xs (fn ((x u8)) (> x threshold))))
    (u64 (u8 (^ n (total p))))))
'''


def session_cases(work, compiler, files):
    app, gauge, _ = files
    out, fresh = work / 'resident', work / 'fresh'
    command = [compiler, 'session', *files, '-o', out]

    def compare(expected):
        assert not checked(compiler, 'build', *files, '-o', fresh, cwd=work).stdout
        image = read_exe(out)
        assert image == read_exe(fresh)
        fresh.unlink()
        assert not checked(compiler, 'verify', out).stdout
        assert not checked(out, status=expected).stdout
        assert set(work.iterdir()) == {*files, out}
        return image

    # Keep the pipes live across writes; a stuck or partial reply must fail.
    with subprocess.Popen(command, cwd=work, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, bufsize=0) as peer:
        def build(reply):
            peer.stdin.write(b'(build)\n')
            assert select([peer.stdout], [], [], 10)[0], 'no session reply'
            assert peer.stdout.read(64) == reply

        try:
            build(b'(ok rebuilt)\n')
            first = compare(5)
            out.write_bytes(b'not an ELF')
            build(b'(ok unchanged)\n')
            assert compare(5) == first
            # An equal-length edit changes the captured threshold from 98 to 97.
            gauge.write_text(GAUGE.replace('bump 99', 'bump 96'))
            build(b'(ok rebuilt)\n')
            second = compare(4)
            assert second != first
            app.write_text(APP.replace('known-score result', '== result 0'))
            rejected = checked(compiler, 'build', *files, '-o', fresh, cwd=work,
                               status=6, error=None)
            assert not rejected.stdout and rejected.stderr.startswith(b'error[E006]: Unproved VC: ensures main: ==\n')
            assert peer.communicate(b'(build)\n', timeout=10) == (b'', rejected.stderr)
            assert peer.returncode == 6 and read_exe(out) == second
            assert set(work.iterdir()) == {*files, out}
        finally:
            if peer.poll() is None:
                peer.kill()
    app.write_text(APP)
    gauge.write_text(GAUGE)
    result = checked(*command, cwd=work, data=b'(build)\n(quit)\n')
    assert result.stdout == b'(ok rebuilt)\n' and compare(5) == first
    out.unlink()


def query_cases(compiler, files):
    def inspect(flag, target):
        return checked(compiler, 'inspect', '--' + flag, target, *files).stdout.decode()

    queries = [
        'describe Gauge.Limit export (const Limit u64 98)',
        'describe Gauge.total private (fn total ((p Pair)) u64 (uses (read p)))',
        'describe Gauge.score export (fn score ((xs (slice u8)) (p Pair)) u64 '
        '(uses (read xs p)) (contract (ensures (<= result 255))))',
        'callers Gauge.bump Gauge.Limit',
        'callers Gauge.total Gauge.score',
        'callers Seq.count-if Gauge.score',
        'callers Gauge.score App.main',
        'effects App.main (uses) (reachable Gauge.score (uses (read xs p))) '
        '(reachable Seq.count-if (uses (read xs))) (reachable Gauge.total (uses (read p)))',
        'affected Gauge.bump (module App (export main)) (module Gauge (export score Limit))',
        'affected Seq.count-if (module App (export main)) (module Gauge (export score)) '
        '(module Seq (export count-if))',
        'why-unproved Gauge.score',
        'why-unproved App.main (ensures (uninterpreted-predicate known-score) (known-score result))',
        'why-unproved Seq.count-if (not-verified template)',
    ]
    for query in queries:
        flag, target, *_ = query.split()
        assert inspect(flag, target) == f'({query})\n', query
    # Code size and stack optimizations may change, but not which frames
    # own the call and the bounded loop or how they compose.
    pos = files[2].read_bytes().index(b'(for i 0 (len xs)') + 1
    frames = [('Gauge.score', 4, 16, ' (via Seq.count-if)', ''),
              ('Seq.count-if', 5, 24, '', f' (loop (at {pos}) (trips dynamic))')]
    peaks = []
    for name, frame, local, via, loop in frames:
        text = inspect('why-slow', name)
        match = re.search(r'\(code-bytes ([1-9][0-9]*)\).*\(peak ([1-9][0-9]*)\)', text)
        assert match, text
        size, peak = match.groups()
        assert text == (f'(why-slow {name} (profile wide) (blocked inferred-bounds) '
                        f'(frame {frame} (code-bytes {size}) (simd) (stack (bound inferred) '
                        f'(peak {peak}){via}) (frame-bytes {local}) (register-spills 0) '
                        f'(bounds-checks 0) (loop-depth {int(bool(loop))}){loop}))\n')
        peaks.append(int(peak))
    assert peaks[0] > peaks[1]
    for flag in ('describe', 'callers', 'effects', 'affected', 'why-slow', 'why-unproved'):
        reason = 'no concrete native function' if flag == 'why-slow' else 'unknown declaration'
        error = f"error[E004]: {reason} 'Gauge.invalid'\n".encode()
        assert not checked(compiler, 'inspect', '--' + flag, 'Gauge.invalid', *files,
                           status=4, error=error).stdout

    templates = ('count-if find-index any all fold fold-indexed zip-fold map-into filter-into rfind-index '
                 'fold-filter filter-map-fold min-index-by max-index-by partition-by is-sorted-by binary-search-by dedup-sorted-by sort-by').split()
    expected = ['export fn App.main', '  ensures [unproved] (known-score result)',
                'private fn Gauge.bump', 'private fn Gauge.total', 'export fn Gauge.score',
                '  ensures [proved] (<= result 255)',
                *(f'template Seq.{name} (not verified)' for name in templates),
                'private fn Gauge.count-if', '  ensures [proved] (<= result (len xs))',
                '  ensures [proved] (== (len xs) (len (old xs)))',
                '  invariant [proved] (<= i (len xs))',
                'proved_clauses=4 unproved_clauses=1 unproved_export_clauses=1 unproved_bounds=0']
    status = checked(compiler, 'audit', '--status', *files).stdout
    assert status == ('\n'.join(expected) + '\n').encode(), status
    strict = checked(compiler, 'audit', '--strict', *files, status=6, error=None)
    assert strict.stdout == status
    assert strict.stderr.startswith(b"error[E006]: unproved exported 'ensures' clause\n")


def mutation_cases(work, compiler, files):
    # Pin both coordinate systems. Derive expected mutant syntax from the
    # original bytes, not from Blade's formatter or another compiler tier.
    cases = [(1, 4, 16, 'return', 209, 234, '0', 0),
             (2, 6, 17, 'return', 167, 174, '0', 3),
             (2, 6, 21, 'constant', 172, 173, '0', 6),
             (2, 9, 22, 'swap', 316, 323, (324, 325), 1),
             (2, 9, 26, 'boundary', 309, 310, '<=', 5),
             # Count 'b' too at the inclusive boundary: (3 xor 7) == 4.
             (2, 15, 39, 'boundary', 536, 537, '>=', 4),
             (2, 16, 6, 'return', 558, 584, '0', 0)]
    source = [APP, GAUGE]
    listed, patches = [], []
    command = (compiler, 'mutate')
    for i, (file, line, col, kind, a, b, change, result) in enumerate(cases, 1):
        text = source[file - 1]
        if kind == 'swap':
            c, d = change
            op = f'(swap {a} {b} {c} {d})'
            mutated = text[:a] + text[c:d] + text[b:c] + text[a:b] + text[d:]
        else:
            op = f'(replace {a} {b} "{change}")'
            mutated = text[:a] + change + text[b:]
        head = f'(mutation {i} (file {file}) (at {line} {col}) {kind}'
        listed.append(head + ')\n')
        patches.append(f'{head} {op})\n')
        indexed = checked(*command, '--index', str(i), *files[:2]).stdout
        assert forms(indexed) == forms(mutated.encode()), i
        variant, out = work / 'variant.blade', work / 'variant'
        variant.write_bytes(indexed)
        inputs = list(files)
        inputs[file - 1] = variant
        assert not checked(compiler, 'build', *inputs, '-o', out).stdout
        read_exe(out)
        assert not checked(out, status=result).stdout
        variant.unlink()
        out.unlink()
    assert checked(*command, *files[:2]).stdout == ''.join(listed).encode()
    assert checked(*command, '--all', *files[:2]).stdout == ''.join(patches).encode()
    bad = checked(*command, '--index', '8', *files[:2], status=1, error=None)
    assert not bad.stdout and bad.stderr.startswith(b"error[E001]: mutation index out of range: '8'\n")


def witness_cases(work, root):
    # Run the actual witness entry point in a private tree, without starting
    # another bootstrap in the concurrent ./test.sh --cli output directory.
    work.mkdir()
    for name, path in [('compiler', ROOT / 'compiler'), ('std', ROOT / 'std'), ('test', ROOT / 'test'), ('build', root)]:
        (work / name).symlink_to(path, target_is_directory=True)
    sources = ('compiler/syntax/lex compiler/syntax/parse compiler/diagnostics/mutate std/encoding/io std/system/fd_io '
               'std/testing/property_cli test/blade/support test/runner/process '
               'test/runner/fixtures test/mutation/witness').split()
    image = work / 'witness'
    compiler = root / 'blade_rel'
    assert not checked(compiler, 'build', *(f'{s}.blade' for s in sources),
                       '-o', image, cwd=work).stdout
    run(compiler, 'verify', image)

    def check(name, args, expected, code=0, error=b''):
        p = checked(image, name, *args.split(), cwd=work, status=code, error=error)
        assert p.stdout == expected.encode(), (args, p.stdout)

    # Locate each edit in the original independently of the emitted patch.
    bytering = (ROOT / 'std/collections/bytering.blade').read_text()
    btree = (ROOT / 'std/collections/btree.blade').read_text()
    store = '(set! cursor (+ cursor 1))'
    write = bytering.index(store, bytering.index('(fn copy-in '))
    read = bytering.index(store, bytering.index('(fn copy-out '))
    start = btree.index('(for i 0 8', btree.index('(fn balance ')) + len('(for i ')
    mutants = {'bytering': bytering[:read] + bytering[read + len(store):],
               'btree': btree[:start] + '1' + btree[start + 1:]}

    def location(text, pos):
        line = text.count('\n', 0, pos) + 1
        col = pos - text.rfind('\n', 0, pos)
        return f'{line}:{col}'

    plus = bytering.index('+ cursor', write)

    ring = (f'fast: SURVIVED 64 std/collections/bytering.blade:{location(bytering, read + 1)}:'
            'omit-store (set! cursor (+ cursor 1)) -> <omit>\n')
    fifo = (ring + 'witness seed=0x2 observation=10 original=0 mutant=1 model=0 '
            'initial=empty,capacity:3 trace: push 1 push 0 read 2\n'
            'replay: ./test.sh --witness bytering 64 --replay 2\n')
    tree = (f'fast: SURVIVED 228 std/collections/btree.blade:{location(btree, start)}:'
            'constant 0 -> 1\n'
            'witness seed=0x2 observation=389 original=7 mutant=8 model=7 initial=empty trace: '
            'put 11=0 put 6=0 put 12=0 put 10=0 put 4=0 put 2=0 put 3=0 put 9=0 put 8=0 '
            'put 13=0 put 7=0 put 1=0 put 16=0 put 5=0 put 14=0 put 0=0 remove 0 put 7=0\n'
            'replay: ./test.sh --witness btree 228 --replay 2\n')
    for model, index, expected in [('bytering', '64', fifo), ('btree', '228', tree)]:
        check(model, f'{model} {index}', expected)
        check(model + '-replay', f'{model} {index} --replay 2', expected)
        src = ROOT / 'std/collections' / f'{model}.blade'
        changed = (work / model / 'mutant.blade').read_bytes()
        assert changed == mutants[model].encode()
        assert changed == (work / (model + '-replay') / 'mutant.blade').read_bytes()
        assert forms(changed) == forms(checked(compiler, 'mutate', '--index', index, src).stdout)
    check('miss', 'bytering 64 --replay 1', ring + 'no distinguishing input in seeded search\n', 1)
    check('trap', 'bytering 54',
          f'fast: SURVIVED 54 std/collections/bytering.blade:{location(bytering, plus)}:'
          'arithmetic (+ cursor 1) -> (- cursor 1)\ntrap during property search; no semantic witness\n', 1)
    check('zero', 'bytering 0', '', 1, b'invalid mutation index\n')
    check('bad', 'bytering 64 --replay x', '', 1,
          b'./test.sh --witness [bytering|btree INDEX [--replay HEX]]\n')


def agent_cli_cases(tmp, root):
    work = tmp / 'agent'
    work.mkdir()
    files = [work / f'{name}.blade' for name in ('app', 'gauge', 'seq')]
    sources = [APP, GAUGE, (ROOT / 'std/collections/seq.blade').read_text()]
    for path, text in zip(files, sources, strict=True):
        path.write_text(text)
    for compiler in (root / 'blade1', root / 'blade_rel'):
        session_cases(work, compiler, files)
        query_cases(compiler, files)
        mutation_cases(work, compiler, files)
        assert set(work.iterdir()) == set(files)
        assert [path.read_text() for path in files] == sources
    witness_cases(tmp / 'reproduction', root)
    print('session_tiers=2 mutation_edits=14 witness_replays=2 witness_controls=4')


def replay_stages(tmp, root, images, env):
    # Independently reconstruct the inputs to stage 0 rather than trusting
    # only the agreement of two compilers produced by the same seed chain.
    seeds = {name: read_exe(root / name) for name in ('hex0', 'asm0', 'lisp0')}
    for name in ('hex0', 'asm0'):
        source = ROOT / 'bootstrap' / ('hex' if name == 'hex0' else 'assembler') / f'{name}.hex'
        assert seeds[name] == bootstrap(source)
        assert checked(root / 'hex0', data=source.read_bytes()).stdout == seeds[name]
    asm = (ROOT / 'bootstrap/lisp/lisp0.asm').read_bytes()
    assert checked(root / 'asm0', data=asm).stdout == seeds['lisp0']
    work = tmp / 'stage replay'
    work.mkdir()
    stage0 = work / 'boot image'
    run(root / 'lisp0', ROOT / 'bootstrap/compiler/boot.lisp', *SOURCES, '-o', stage0, env=env)
    assert read_exe(stage0) == images['blade0']

    # Cross every producer with both profiles and every verifier. The
    # direct boot image is executable but lacks a machine certificate.
    # Only the self-hosted images should pass source-free verification.
    builds = verified = refused = 0
    damaged = work / 'truncated'
    for producer in images:
        compiler = root / producer
        p = checked(compiler, 'verify', stage0, status=8, error=None)
        assert not p.stdout and b'error[E008]:' in p.stderr and b'BLADETV1' in p.stderr
        for mode, reference in [('dev', 'blade1'), ('release', 'blade_rel')]:
            out = work / f'{producer} {mode}'
            run(compiler, '--internal-' + mode, *SOURCES, '-o', out, env=env)
            data = read_exe(out)
            assert data == images[reference], (producer, mode)
            builds += 1
            damaged.write_bytes(data[:-1])
            for verifier in images:
                assert not checked(root / verifier, 'verify', out).stdout
                verified += 1
                p = checked(root / verifier, 'verify', damaged, status=8, error=None)
                assert not p.stdout and b'error[E008]:' in p.stderr and b'BLADETV1' in p.stderr
                refused += 1
    assert (builds, verified, refused) == (12, 72, 72)

    # Existing output directories take a different path through the shell
    # driver. It must replace stale contents and restore execute bits.
    for name in seeds | images:
        path = work / name
        path.write_bytes(b'incomplete previous build')
        path.chmod(0o600)
    run(ROOT / 'bootstrap.sh', work, env=env)
    for name, data in (seeds | images).items():
        assert read_exe(work / name) == read_exe(root / name) == data, name
    print(f'stage_rebuilds={builds} stage_verify_pairs={verified} stale_images_restored=9')


def cold_seed_layouts(tmp, root, images, env):
    # Run the real shell driver on private seeds. Split the two digits
    # of each byte across a comment, including a 16 KiB read in asm0's
    # input to hex0. Neither source ends with a newline.
    work = tmp / 'seed layouts'
    seed = {'hex0': work / 'bootstrap' / 'hex' / 'hex0.hex',
            'asm0': work / 'bootstrap' / 'assembler' / 'asm0.hex'}
    for path in seed.values():
        path.parent.mkdir(parents=True, exist_ok=True)
    driver = work / 'bootstrap.sh'
    shutil.copy(ROOT / 'bootstrap.sh', driver)
    (work / 'compiler').symlink_to(ROOT / 'compiler')
    (work / 'bootstrap' / 'compiler').symlink_to(ROOT / 'bootstrap' / 'compiler')
    lisp = work / 'bootstrap' / 'lisp' / 'lisp0.asm'
    lisp.parent.mkdir(parents=True, exist_ok=True)
    original = (ROOT / 'bootstrap/lisp/lisp0.asm').read_bytes()
    lisp.write_bytes(original)
    sources = {}
    for name in ('hex0', 'asm0'):
        marker = '#' if name == 'hex0' else ';'
        digits = read_exe(root / name).hex()
        text = '\t'.join(f'{hi.upper()} {marker} 0F\r\n{lo}'
                         for hi, lo in zip(digits[::2], digits[1::2], strict=True))
        if name == 'asm0':
            text = text.replace(';', ';' + 'F' * 16384, 1)
        sources[name] = text.encode('ascii')
        seed[name].write_bytes(sources[name])
    out = work / 'cold [1]'
    run(driver, out, env=env)
    for name in ('hex0', 'asm0', 'lisp0', *images):
        assert read_exe(out / name) == read_exe(root / name), name

    # Drop the final low nibble or replace it with a non-digit. A valid
    # prefix, even an almost complete seed, must not start the next stage.
    rejected = 0
    for name, following in [('hex0', 'asm0'), ('asm0', 'lisp0')]:
        path = seed[name]
        for end, message in [(b'', b'incomplete hex seed\n'), (b'!', b'invalid hex seed\n')]:
            path.write_bytes(sources[name][:-1] + end)
            out = work / f'failed {rejected}'
            p = checked(driver, out, env=env, status=1, error=message if name == 'hex0' else b'')
            assert not p.stdout and not (out / 'blade0').exists()
            assert not (out / following).exists() or not (out / following).read_bytes()
            rejected += 1
        path.write_bytes(sources[name])
    # Put the final seed nibble at the beginning of the third hex0 read.
    # A comment holds it pending across the entire intervening block.
    # Give asm0 exactly its input limit without assuming a Lisp0 size.
    encoded = read_exe(root / 'asm0').hex().encode()
    digits = encoded[:-1] + b'#'
    boundary = (len(digits) // 16384 + 2) * 16384
    padded = digits.ljust(boundary - 1, b'F') + b'\n' + encoded[-1:]
    seed['asm0'].write_bytes(padded)
    full = original + b'\n#'
    assert len(full) < 2**20
    full = full.ljust(2**20, b'x')
    lisp.write_bytes(full)
    out = work / 'full read'
    run(driver, out, env=env)
    for name in ('hex0', 'asm0', 'lisp0', *images):
        assert read_exe(out / name) == read_exe(root / name), name

    # Even an extra ignored byte must fail before writing a Lisp image.
    lisp.write_bytes(full + b'x')
    out = work / 'overlong read'
    assert not checked(driver, out, env=env, status=1).stdout
    assert read_exe(out / 'asm0') == read_exe(root / 'asm0')
    assert not (out / 'lisp0').read_bytes() and not (out / 'blade0').exists()
    rejected += 1

    # Keep the byte count valid but end in a different incomplete state
    # each time. Reuse the failed output directory for a clean retry.
    label = b'cold_seed_tail'
    assert label not in original
    for tail in (b':' + label + b' :' + label, b'jne ' + label, b'lea r13,',
                 b'dq 18446744073709551616', b'"missing end', b':' + label):
        body = full[:len(full) - len(tail) - 1] + b'\n' + tail
        assert len(body) == len(full) and body.startswith(original)
        lisp.write_bytes(body)
        if tail == b':' + label:
            run(driver, out, env=env)
            for name in ('hex0', 'asm0', 'lisp0', *images):
                assert read_exe(out / name) == read_exe(root / name), name
        else:
            assert not checked(driver, out, env=env, status=1).stdout
            assert read_exe(out / 'asm0') == read_exe(root / 'asm0')
            assert not (out / 'lisp0').read_bytes() and not (out / 'blade0').exists()
            rejected += 1
    assert rejected == 10
    print(f'cold_seed_rejections={rejected}')


def fixed_point_cases(tmp, root, images):
    # Exercise the actual Lisp0 gate independently of the shell driver.
    # A mismatch in any input must suppress the success marker.
    gate = (root / 'lisp0', ROOT / 'bootstrap/compiler/fixed.lisp')
    paths = [root / name for name in
             ('blade1', 'blade2', 'blade_rel', 'blade_rel0', 'blade_rel2')]
    assert checked(*gate, *paths).stdout == b'1\n'
    bad = tmp / 'mismatch'
    for i, path in enumerate(paths):
        data = images[path.name]
        args = paths[:i] + [bad] + paths[i + 1:]
        if i < 2:
            error = b'blade1 and blade2 differ\n'
        elif i < 4:
            error = b'blade_rel and blade_rel0 differ\n'
        else:
            error = b'blade_rel and blade_rel2 differ\n'
        for offset in (0, len(data) // 2, len(data) - 1):
            mutant = bytearray(data)
            mutant[offset] ^= 1
            bad.write_bytes(mutant)
            assert checked(*gate, *args, status=1, error=error).stdout == b''
        bad.write_bytes(data[:-1])
        assert checked(*gate, *args, status=1, error=error).stdout == b''

    # Compiler images can be word aligned. Exercise every short tail
    # after the last full word, including a mismatch in the final byte.
    left, right = tmp / 'left', tmp / 'right'
    for n in range(1, 25):
        data = bytes(range(n))
        left.write_bytes(data)
        right.write_bytes(data)
        args = [left, right, left, right, right]
        assert checked(*gate, *args).stdout == b'1\n'
        right.write_bytes(data[:-1] + bytes([data[-1] ^ 128]))
        assert checked(*gate, *args, status=1, error=b'blade1 and blade2 differ\n').stdout == b''

    # A matching final word must not hide a difference across the page
    # boundary. Place the two variants in each comparison independently,
    # with the release reference also used by the last comparison.
    cases = 0
    for edge in (4096, 16384, 65536):
        data = bytes(range(256)) * (edge // 256) + bytes(17)
        left.write_bytes(data)
        for pos in range(edge - 8, edge + 8):
            mutant = bytearray(data)
            mutant[pos] ^= 1 << (pos % 8)
            right.write_bytes(mutant)
            for index, message in ((1, b'blade1 and blade2 differ\n'),
                                   (3, b'blade_rel and blade_rel0 differ\n'),
                                   (4, b'blade_rel and blade_rel2 differ\n')):
                args = [left] * 5
                args[index] = right
                assert checked(*gate, *args, status=1, error=message).stdout == b''
                cases += 1
        right.write_bytes(data)
        assert checked(*gate, left, right, right, left, right).stdout == b'1\n'
    assert cases == 144
    print(f'fixed_point_word_mismatches={cases}')

    # Dev and Release must each reproduce themselves, not each other.
    # Try every assignment of two distinct images to the five inputs and
    # check which mismatch is reported first when several disagree.
    for a, b in ((b'', b'\0'), (bytes(range(8)), bytes(range(8)) + b'\0'),
                 (b'\xff' * 16, b'\xff' * 8 + b'\x7f' + b'\xff' * 7)):
        left.write_bytes(a)
        right.write_bytes(b)
        for args in product((left, right), repeat=5):
            dev, dev2, release, release0, release2 = args
            if dev != dev2:
                error = b'blade1 and blade2 differ\n'
            elif release != release0:
                error = b'blade_rel and blade_rel0 differ\n'
            elif release != release2:
                error = b'blade_rel and blade_rel2 differ\n'
            else:
                assert checked(*gate, *args).stdout == b'1\n'
                continue
            assert checked(*gate, *args, status=1, error=error).stdout == b''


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
                      ('blade0', 'blade1', 'blade2', 'blade_rel0', 'blade_rel', 'blade_rel2')}
            assert images['blade1'] == images['blade2']
            assert images['blade_rel0'] == images['blade_rel'] == images['blade_rel2']
            assert len(set(images.values())) == 3
            assert baseline is None or images == baseline
            baseline = images
            for mode, name in [('dev', 'blade1'), ('release', 'blade_rel')]:
                out = root / mode
                timings[mode].append(run(root / name, '--internal-' + mode, *SOURCES,
                                         '-o', out, env=env))
                assert read_exe(out) == images[name]
        fixed_point_cases(tmp, root, images)
        replay_stages(tmp, root, images, env)
        cold_seed_layouts(tmp, root, images, env)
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
        loan_cases(tmp, root)
        windows = tmp / 'windows.blade'
        windows.write_text(WINDOW_SOURCE)
        for compiler, command in [(root / 'blade1', '--internal-dev'), (root / 'blade_rel', 'build')]:
            probe = tmp / f'windows-{compiler.name}'
            run(compiler, command, windows, '-o', probe)
            check_windows(probe)
        encoding_cases(tmp, root)
        quotient_cases(tmp, root)
        register_cases(tmp, root)
        operand_rows(tmp, root)
        arithmetic_rows(tmp, root)
        double_word_rows(tmp, root)
        comparison_rows(tmp, root)
        window_rows(tmp, root)
        agent_cli_cases(tmp, root)
        check_cross_fuzz(tmp, root)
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
