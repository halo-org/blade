#!/usr/bin/env python3
"""Run on Linux x86-64. Compile, inspect and execute every generated ELF."""

import random
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from bench import surface
from variants import ROOT, VARIANTS, build

DEMO = (ROOT / 'demo.blade').read_text()
RECURSION = '''
fn main() { return fib(10) - 3 * (9 - 5) - 1; }
fn fib(n) {
    if n < 2 { return n; }
    return fib(n-1) + fib(n-2);
}'''
IO = '''
fn main() {
    let bytes[2];
    let n = syscall(0, 0, &bytes[1], 8);
    return syscall(1, 1, &bytes[1], n);
}'''


class Surface(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dest = Path(tmp.name)
        self.image = self.dest / 'a.out'
        self.lisp = [sys.executable, ROOT / 'lisp0.py']
        self.boot = ROOT / 'boot.lisp'

    def compile(self, text):
        self.image.unlink(missing_ok=True)
        source = self.dest / 'source.blade'
        source.write_text(text)
        return subprocess.run(self.lisp + [self.boot, source, self.image],
                              capture_output=True, timeout=10)

    def native(self, text, code, stdout=b'', stdin=b''):
        compiler = self.compile(text)
        self.assertEqual(compiler.returncode, 0, compiler.stdout + compiler.stderr)
        data = self.image.read_bytes()
        self.assertEqual(data[:7], b'\x7fELF\x02\x01\x01')
        self.assertEqual(struct.unpack_from('<HHIQQ', data, 16), (2, 62, 1, 0x400078, 64))
        self.assertEqual(struct.unpack_from('<II6Q', data, 64),
                         (1, 5, 0, 0x400000, 0x400000, len(data), len(data), 4096))
        result = subprocess.run([self.image], input=stdin, capture_output=True, timeout=3)
        self.assertEqual((result.returncode, result.stdout, result.stderr), (code, stdout, b''))
        return data

    def test_ablations(self):
        reference = self.native(DEMO, 42, b'OK\n')
        self.lisp = [sys.executable, self.dest / 'lisp0.py']
        self.boot = self.dest / 'boot.lisp'
        for variant in VARIANTS:
            with self.subTest(variant=variant):
                metrics = surface(*build(variant, self.dest))
                flags = variant.split('+')
                extra = 2 * (('dict' in flags) + ('bytes' in flags))
                removed = 2 * (('plain' in flags) + ('pairs' in flags))
                self.assertEqual(metrics['lisp0_primitive_count'], 23 + extra - removed)
                self.assertEqual(metrics['lisp0_special_forms_count'], 5 - ('plain' in flags))
                self.assertEqual(reference, self.native(DEMO, 42, b'OK\n'))
                self.native(RECURSION, 42)
                self.native(IO, 5, b'hi\x00!\n', b'hi\x00!\n')

    def test_proof_erasure(self):
        stripped = '\n'.join(s for s in DEMO.splitlines() if not s.startswith(('    proof', '    spec')))
        self.assertEqual(self.native(DEMO, 42, b'OK\n'), self.native(stripped, 42, b'OK\n'))

    def test_arithmetic(self):
        # Differential check whole 64-bit results, not just process status.
        rng = random.Random(17)
        source = ['fn main() { let x = 0;']
        expected = bytearray()
        for _ in range(32):
            a, b, c = [rng.getrandbits(32) for _ in range(3)]
            source.append(f'x = ({a} - {b}) * {c} + (0 - 1 < 0); syscall(1, 1, &x, 8);')
            expected.extend(struct.pack('<Q', ((a - b) * c + 1) % (1 << 64)))
        self.native('\n'.join(source + ['return 0; }']), 0, bytes(expected))

    def test_errors(self):
        for text in ('', 'fn missing() {}', 'fn main(x) {}', 'fn main() proof { { }',
                     'struct X { x, x } fn main() {}', 'fn main() {} fn main() {}',
                     'fn main() { let a[0]; }', 'fn main() { let a: Missing; }',
                     'fn main() { 0 = 1; }', 'fn main() { return 9999999999; }',
                     'fn main() { return 1a; }', 'fn main() { let x = 1; let x = 2; }',
                     'fn main() { return f(1); } fn f() {}', 'fn main() { unknown(); }',
                     'fn main() { syscall(0); }', 'fn main() { return (3 + 2; }',
                     'struct P {x} fn main() { let p: P; return p.y; }'):
            with self.subTest(source=text):
                result = self.compile(text)
                self.assertEqual(result.returncode, 1)
                self.assertTrue(result.stdout.strip())
                self.assertNotIn(b'Traceback', result.stderr)
                self.assertFalse(self.image.exists())

    def test_interpreter(self):
        source = self.dest / 'script.lisp'
        source.write_text('''
          (define adder (lambda (x) (lambda (n) (+ x n))))
          (define loop (lambda (n x) (if (= n 0) x (loop (- n 1) (+ 1 x)))))
          (define add1 (adder 1))
          (print (add1 (loop 10000 0)))
          (print (if (eq? (quote ok) (car (quote (ok)))) 42 (car #f)))
          (print (if (null? (quote ())) 1 0))
        ''')
        self.assertEqual(subprocess.check_output(self.lisp + [source], timeout=5), b'10001\n42\n1\n')
        for bad in ('(', ')', '"', '(lambda (x x) x)', '(if #t 2)', '(+ 1)', '(car #f)',
                    '(vector-ref (vector 1) -1)', '(bytes-set! (make-bytes 1) 0 256)',
                    '(make-bytes -1)', '(+ "a" "b")', '(eval (quote (print 1)))'):
            with self.subTest(lisp=bad):
                source.write_text(bad)
                result = subprocess.run(self.lisp + [source], capture_output=True, timeout=5)
                self.assertEqual(result.returncode, 1)
                self.assertTrue(result.stderr.startswith(b'lisp0: '), result.stderr)


if __name__ == '__main__':
    unittest.main()
