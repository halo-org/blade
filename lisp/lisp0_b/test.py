"""Native differential, GC and error tests for Lisp0 B (make test)."""
from pathlib import Path
import random
import struct
import subprocess
import sys
import tempfile


HERE = Path(__file__).resolve().parent


def run(*argv, status=0):
    p = subprocess.run(argv, capture_output=True, timeout=8)
    if p.returncode != status or (status != 1 and p.stderr):
        raise AssertionError((argv, p.returncode, p.stdout[:128], p.stderr))
    return p


def check_elf(vm):
    data = vm.read_bytes()
    assert data[:7] == b'\x7fELF\x02\x01\x01'
    assert struct.unpack_from('<HH', data, 16) == (2, 62)
    offset, = struct.unpack_from('<Q', data, 32)
    size, count = struct.unpack_from('<HH', data, 54)
    headers = [struct.unpack_from('<II', data, offset + size*i) for i in range(count)]
    # RX image, RW data, RW stack. No interpreter or dynamic linker.
    assert headers == [(1, 5), (1, 6), (0x6474e551, 6)], headers


def check_emit(vm, temp):
    program = temp / 'image'
    run(vm, HERE / 'emit.lisp', program)
    data = program.read_bytes()
    assert len(data) == 2714
    assert int.from_bytes(data[24:32], 'little') == 0x400078
    assert int.from_bytes(data[96:104], 'little') == len(data)
    # Independent encoding oracle for every emitted instruction.
    push = lambda n: b'\x68' + struct.pack('<I', n)
    sub = b'\x5f\x58\x29\xf8\x50'
    tree = push(3)
    for _ in range(8):
        tree = tree + tree + b'\x5f\x58\x01\xf8\x50'
    product = push(6) + push(7) + b'\x5f\x58\x0f\xaf\xc7\x50'
    end = b'\x5f\xb8\x3c\0\0\0\x0f\x05'
    assert data[120:] == product + tree + push(768) + sub + sub + end
    run(program, status=42)


def arithmetic_cases():
    rng = random.Random(0xB1ADE)
    for _ in range(512):
        x, y = rng.randrange(-10**8, 10**8), rng.randrange(1, 10**8)
        if rng.randrange(2):
            y = -y
        q = abs(x) // abs(y) * (1 if x*y >= 0 else -1)
        op, expected = rng.choice([('+', x+y), ('-', x-y), ('*', x*y),
                                   ('/', q), ('%', x-q*y)])
        f = op if rng.randrange(2) else f'(if (< {x} {y}) {op} {op})'
        yield f'(print ({f} {x} {y}))', str(expected)


def check_programs(vm, temp):
    source = temp / 'in.lisp'

    def check(program, expected, *args):
        source.write_text(program)
        out = run(vm, source, *args).stdout.decode()
        assert out == expected, (out[:256], expected[:256])

    check('', '')
    check('''; comment
        (print (if #f missing 1)) (print (if #t 42 (/ 1 0)))
        (print '(() a -3 #f #t)) (print (cons 2 3))
        (print (eq? 'thing 'thing)) (print (null? (cdr '(x))))
        (print (pair? (cons 0 1))) (print (pair? '()))
        (print (length "a\\nb")) (print "a\\nb")
        (print -4611686018427387904) (print 4611686018427387903)
    ''', '1\n42\n(() a -3 #f #t)\n(2 . 3)\n#t\n#t\n#t\n#f\n3\na\nb\n'
         '-4611686018427387904\n4611686018427387903\n')
    check('''(define make (lambda (a) (lambda (b) (lambda (c) (+ a (+ b c))))))
        (define inc ((make 1) 0)) (gc) (print (inc 2))
        (print ((lambda (+) (+ 8 2)) -))
        (print (((lambda (x) (lambda (x) x)) 5) 7))
        (print ((lambda () 123)))
        (define f (lambda (op a b) (op a b)))
        (print (f * 6 7)) (print (f (lambda (a b) (- a b)) 6 7))
        (print ((if #t gc +)))
    ''', '3\n6\n7\n123\n42\n-1\n#t\n')
    # More calls than the value stack can hold, changing frame width.
    check('''(define even (lambda (n) (if (= n 0) #t (odd (- n 1) 99))))
        (define odd (lambda (n x) (begin x (if (= n 0) #f (even (- n 1))))))
        (print (even 1000001))
    ''', '#f\n')
    # Live cycles, aliasing, globals and captured operands survive copying.
    check('''(define root (vector 3))
        (vector-set! root 0 root)
        (define box (lambda (x) (lambda () x)))
        (vector-set! root 1 (box (cons 'hello (make-bytes 33))))
        (vector-set! root 2 (cdr ((vector-ref root 1))))
        (bytes-set! (vector-ref root 2) 32 255)
        (define churn (lambda (n v) (if (< n 1) v
           (begin (vector 9) (make-bytes 40) (churn (- n 1) (cons n '()))))))
        (print (cons (cons 0 '()) (churn 50000 '())))
        (gc) (print (= root (vector-ref root 0)))
        (print (car ((vector-ref root 1))))
        (print (bytes-ref (cdr ((vector-ref root 1))) 32))
        (print (= (vector-ref root 2) (cdr ((vector-ref root 1)))))
        (print (vector 3)) (print (length (make-bytes 0)))
    ''', '((0) 1)\n#t\nhello\n255\n#t\n#(0 0 0)\n0\n')
    check(r'''(define datum (read "(a 123 \"xyz\" #f) ; done"))
        (gc) (print datum) (print (eq? (car datum) 'a))
        (print (read "'foo")) (print (read "(new-symbol)"))
        (print (symbol? 'a)) (print (bytes? "")) (print (number? -5))
        (print (vector? (vector 0))) (print (null? nil)) (print (argv 1))
        (emit-byte 65) (emit-byte 10)
        (define cyc (vector 1)) (vector-set! cyc 0 cyc)
        (print cyc) (gc) (print cyc)
    ''', '(a 123 xyz #f)\n#t\n(quote foo)\n(new-symbol)\n'
         '#t\n#t\n#t\n#t\n#t\n#f\nA\n#(#<cycle>)\n#(#<cycle>)\n')
    original, copy = temp / 'original', temp / 'copy'
    for data in (bytes(range(256)), b''):
        original.write_bytes(data)
        check('''(print (argv 0)) (define data (read-file (argv 1)))
            (print (length data)) (gc) (write-file (argv 2) data)''',
              f'{source}\n{len(data)}\n', original, copy)
        assert copy.read_bytes() == data
    programs, outputs = zip(*arithmetic_cases())
    check('\n'.join(programs), '\n'.join(outputs) + '\n')
    assert run(vm, HERE / 'fib.lisp').stdout == b'317811\n'
    check_emit(vm, temp)


def check_errors(vm, small, temp):
    source = temp / 'bad.lisp'
    cases = {
        'invalid syntax': ['(', ')', "'", '(lambda (x x) x)', '(define + 1)',
                           '(read "1 2")', '(read "(")', '(begin)', '(if 1 2)', '"unfinished', '1\0bad'],
        'wrong arity': ['(+ 1)', '((lambda (n) n))', '((if #t + -) 1 2 3)'],
        'wrong type': ['(1 2)', '(+ #t 0)', '(length 0)', '(car #f)',
                       '(cdr 5000)', '(bytes-ref (vector 1) 0)', '(argv +)'],
        'undefined symbol': ['missing'],
        'out of bounds': ['(bytes-ref "" 0)', '(vector-ref (vector 3) -1)',
                          '(bytes-set! "a" 0 256)', '(emit-byte -1)', '(vector -1)'],
        'arithmetic error': ['(/ 0 0)', '(% 1 0)', '4611686018427387904',
                             '(+ 4611686018427387903 1)',
                             '(/ -4611686018427387904 -1)', '(* 4000000000 4000000000)'],
        'file error': ['(read-file "")', '(read-file (make-bytes 4))'],
        'stack limit': ['(define f (lambda () (+ 1 (f)))) (f)'],
        'heap exhausted': ['(define v (vector 300)) (vector 300)'],
    }
    for error, programs in cases.items():
        for program in programs:
            source.write_text(program)
            p = run(small, source, status=1)
            assert error in p.stderr.decode(), (program, p.stderr)
    assert b'need program' in run(vm, status=1).stderr
    assert b'file error' in run(vm, temp / 'absent', status=1).stderr
    source.write_bytes(b' ' * (4194304 + 1))
    assert b'too large' in run(vm, source, status=1).stderr


if __name__ == '__main__':
    default, tiny = (Path(arg).resolve() for arg in sys.argv[1:])
    with tempfile.TemporaryDirectory() as tmp:
        for binary in (default, tiny):
            check_elf(binary)
            check_programs(binary, Path(tmp))
        check_errors(default, tiny, Path(tmp))
    print('PASS: native ELF, 512 arithmetic cases, closures, TCO, copying GC, I/O and errors')
