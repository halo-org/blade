#!/usr/bin/env python3
"""Run the native Lisp suite, then time the two bootstrap workloads."""

import hashlib
import random
import re
import resource
import statistics
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent


def small_stack():
    resource.setrlimit(resource.RLIMIT_STACK, (128 * 1024, 128 * 1024))


class Lisp(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.dir = Path(temp.name)
        cls.exe = cls.dir / 'lisp0'
        cls.tiny = cls.dir / 'tiny'
        subprocess.run([HERE / 'build.sh', cls.exe], check=True)
        subprocess.run([HERE / 'build.sh', cls.tiny, '8'], check=True)

    def check(self, program, expected, *, tiny=False, stack=None):
        run = subprocess.run([self.tiny if tiny else self.exe], input=program.encode(),
                             capture_output=True, timeout=10, preexec_fn=stack)
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertEqual(run.stderr, b'')
        self.assertEqual(run.stdout, expected)

    def test_reader(self):
        self.check(r'''
            ; In a quoted expression, no identifiers are evaluated.
            (print '(#t #f nil () -17 (- 3 4) (x . y) #(a #() .done)))
            (print (read "'(a ; comment\nb)"))
            (print (read "#(1 #(2))"))
            (print "x\n\r\t\x00\xff\"\\")
            (print (= 'name (read "name")))
            (print (if #f 'bad (if nil 'good 'bad))) ; no final newline''',
            b'(#t #f () () -17 (- 3 4) (x . y) #(a #() .done))\n'
            b'(quote (a b))\n#(1 #(2))\n"x\\x0a\\x0d\\x09\\x00\\xff\\"\\\\"\n#t\ngood\n')

    def test_arithmetic(self):
        def wrap(n):
            return (n + 2**60) % 2**61 - 2**60
        rng = random.Random(19)
        program, output = [], []
        cases = [(-2**60, -1), (2**60 - 1, 1), (0, 7), (-23, 3), (23, -3)]
        cases += [(rng.randrange(-2**60, 2**60), rng.randrange(-500, 500) or 1)
                  for _ in range(100)]
        for a, b in cases:
            q = abs(a) // abs(b) * (-1 if (a < 0) != (b < 0) else 1)
            for op, result in zip('+-*/%<', (a+b, a-b, a*b, q, a-q*b, a < b)):
                program.append(f'(print ({op} {a} {b}))')
                output.append(('#t' if result else '#f') if op == '<' else str(wrap(result)))
        self.check('\n'.join(program), ('\n'.join(output)+'\n').encode())

    def test_lexical_bindings(self):
        self.check('''
            (define x 1000)
            (define (factory x) (lambda (n) (gc) (set! x (+ n x)) x))
            (define a (factory 10))
            (define b (factory 20))
            (print (cons (a 2) (cons (b 2) (cons (a 3) nil))))
            (print x)
            (print ((lambda (+) (+ 6 7)) *))
            (print ((if #f - +) 10 12))
            (print ((lambda (a b c) (if a b c)) #t 'yes 'no))
            (print (begin))
        ''', b'(12 22 15)\n1000\n42\n22\nyes\n()\n', tiny=True)

    def test_gc_and_tail_calls(self):
        # Neither stack nor live data may grow with the number of calls.
        self.check('''
            (define box (vector 4))
            (vector-set! box 0 box)
            (vector-set! box 1 (cons 'left 'right))
            (vector-set! box 2 (vector-ref box 1))
            (define (even n acc)
              (if (= n 0) acc (begin (cons acc acc) (odd (- n 1) (+ 1 acc)))))
            (define (odd n acc) (even (- n 1) (+ 1 acc)))
            (print (even 500000 0))
            (print box)
            (gc)
            (print (= (vector-ref box 1) (vector-ref box 2)))
            (print (= (vector-ref box 0) box))
            (print (cons (cons 'a 'b) (begin (gc) '(c d))))
            (print (car (read "(a b)")))
        ''', b'500000\n#(#<cycle> (left . right) (left . right) ())\n#t\n#t\n((a . b) c d)\na\n',
            tiny=True, stack=small_stack)
        self.check((HERE / 'fib.lisp').read_text(), b'317811\n', tiny=True)

    def test_copy_boundaries(self):
        self.check('''
            (define (check n)
              (begin
                (define data (make-bytes n))
                (if (< 0 n) (bytes-set! data (- n 1) 201) nil)
                (gc)
                (if (= n 0) (print (length data))
                    (if (= (bytes-ref data (- n 1)) 201)
                        (check (- n 1)) (print 'corruption)))))
            (check 300)
            (print (length (vector 3)))
            (print (bytes-ref (make-bytes 1) 0))
            (print (pair? '(1))) (print (null? nil)) (print (number? 0))
            (print (bytes? "")) (print (vector? #())) (print (symbol? 'a))
        ''', b'0\n3\n0\n'+b'#t\n'*6, tiny=True)

    def test_files(self):
        path = self.dir / 'test.lisp'
        source = self.dir / 'bytes'
        dest = self.dir / 'copy'
        source.write_bytes(bytes(range(256)) * 256)
        dest.write_bytes(bytes(100000))
        path.write_text('''
            (print (argv 0)) (print (argv 3))
            (define file (read-file (argv 1)))
            (gc) (write-file (argv 2) file)
            (emit-byte 0) (emit-byte 255) (emit-byte (bytes-ref file 42))
        ''')
        out = subprocess.check_output([self.exe, path, source, dest], timeout=5)
        self.assertEqual(out, f'"{path}"\n#f\n'.encode()+b'\x00\xff*')
        self.assertEqual(dest.read_bytes(), source.read_bytes())

    def test_errors(self):
        for program, message in [
            ('(', 'bad syntax'), (')', 'bad syntax'), ('(print "', 'bad syntax'),
            (r'(print "\xgg")', 'bad syntax'), ("'(a . b c)", 'bad syntax'),
            ('(if #f 2)', 'wrong arity'), ('(cons 3)', 'wrong arity'),
            ('((lambda (a b) a) 2)', 'wrong arity'), ('(car nil)', 'wrong type'),
            ('(null? x)', 'unbound variable'), ('(/ 1 0)', 'division by zero'),
            ('(vector-ref (vector 0) 0)', 'out of bounds'),
            ('(bytes-set! "abc" -1 10)', 'out of bounds'),
            ('(bytes-set! "abc" 1 256)', 'out of bounds'),
            ('(bytes-ref "abc" 3)', 'out of bounds'), ('(emit-byte -1)', 'out of bounds'),
            ('(make-bytes 8100)', 'out of memory'), (r'(read-file "/\x00")', 'I/O error'),
            ('(read-file "")', 'I/O error')]:
            with self.subTest(program=program):
                run = subprocess.run([self.tiny], input=program.encode(),
                                     capture_output=True, timeout=5)
                self.assertEqual(run.returncode, 1)
                self.assertEqual(run.stderr, f'lisp0: {message}\n'.encode())

    def test_native_benchmarks(self):
        fib, compiler = [], []
        for i in range(11):
            image = self.dir / f'image-{i}'
            start = time.perf_counter_ns()
            output = subprocess.check_output([self.exe, HERE / 'fib.lisp'])
            fib.append(time.perf_counter_ns() - start)
            self.assertEqual(output, b'317811\n')
            start = time.perf_counter_ns()
            subprocess.run([self.exe, HERE / 'emit.lisp', image], check=True)
            compiler.append(time.perf_counter_ns() - start)
            self.assertEqual(image.stat().st_size, 2714)
            self.assertEqual(hashlib.sha256(image.read_bytes()).hexdigest(),
                             '7c7128592969d71f1f374c08ba64190c35507b31135671a3d641134ee609909c')
            self.assertEqual(subprocess.run([image], timeout=5).returncode, 42)
        # wait4 can include Python's pre-exec HWM. Sample the Lisp process
        # after both semispaces have been filled, before any pages are freed.
        probe = (HERE / 'fib.lisp').read_bytes()+b'(print (read-file "/proc/self/smaps_rollup"))'
        out = subprocess.check_output([self.exe], input=probe)
        rss = re.search(rb'Rss: +([0-9]+) kB', out)
        self.assertIsNotNone(rss)
        print('binary_bytes', self.exe.stat().st_size)
        print('asm_loc', len((HERE / 'runtime.s').read_text().splitlines()))
        print('fib28_ms', statistics.median(fib)/1e6)
        print('mini_compiler_ms', statistics.median(compiler)/1e6)
        print('peak_rss_kb', int(rss[1]))


if __name__ == '__main__':
    unittest.main()
