"""Native Lisp0: python3 test/test_lisp0.py [--build DIR]."""
from pathlib import Path
import random
import re
from statistics import median
import struct
import subprocess
import sys
import tempfile
from time import perf_counter_ns


ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / 'test/fixtures'
SOURCE = ROOT / 'lisp/lisp0.asm'


def executable(path, image):
    path.write_bytes(image)
    path.chmod(0o700)
    return path


def assemble(asm0, source):
    return subprocess.run([asm0], input=source, capture_output=True, check=True, timeout=5).stdout


def build(directory):
    directory = Path(directory)
    directory.mkdir(exist_ok=True, parents=True)
    source = (ROOT / 'seed/hex0.hex').read_bytes()
    image = bytes.fromhex(' '.join(line.partition('#')[0] for line in source.decode().splitlines()))
    hex0 = executable(directory / 'hex0', image)
    if assemble(hex0, source) != image:
        raise AssertionError('hex0 did not reproduce itself')
    asm0 = executable(directory / 'asm0', assemble(hex0, (ROOT / 'seed/asm0.hex').read_bytes()))
    return executable(directory / 'lisp0', assemble(asm0, SOURCE.read_bytes()))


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
    # One static RX segment from asm0. All writable storage is mapped
    # by Lisp0, not part of the seed's executable output.
    assert headers == [(1, 5)], headers
    assert struct.unpack_from('<Q', data, 24)[0] == 0x400078
    assert struct.unpack_from('<Q', data, 96)[0] == len(data)


def check_emit(vm, temp):
    program = temp / 'image'
    run(vm, FIXTURES / 'emit.lisp', program)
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
    assert run(vm, FIXTURES / 'fib.lisp').stdout == b'317811\n'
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


def extensions(vm, temp):
    source = temp / 'features.lisp'

    def check(program, expected):
        source.write_text(program)
        result = run(vm, source).stdout
        if result != expected:
            raise AssertionError((program, result[:256], expected[:256]))

    check('''
        (print (let ((x 10) (y 20)) (let ((x y) (y x)) (- x y))))
        (define counter 0)
        (define bump (lambda () (set! counter (+ counter 1))))
        (print (let ((a (bump)) (b (bump))) (- b a)))
        (print (let () (begin (set! counter 42) counter)))
        (define box (lambda (x)
          (cons (lambda (z) (set! x (+ x z))) (lambda () x))))
        (define p (box 3)) (gc) (print ((car p) 39)) (gc) (print ((cdr p)))
        (print (let ((n 40)) (set! n (+ 2 n)) n))
        (print (let ((x 1)) (let ((f (lambda () x))) (set! x 5) (f))))
        (print (not #f)) (print (not 0)) (print (<= 1 1)) (print (>= 0 -1))
        (print (> 4 4)) (print (== -0x2a -42)) (print 0XfF)
    ''', b'10\n1\n42\n42\n42\n42\n5\n#t\n#f\n#t\n#t\n#f\n#t\n255\n')
    check(r'''
        (define xs (read-all-from-bytes
          "; ignored\n(module foo_bar (export foo.bar) (import) (fn foo-bar (+ <= != #t #f 0xDeAd)))\n\"bye\""))
        (gc) (print xs) (print (eq? (car (car xs)) 'module))
        (print (bytes-eq? (symbol->bytes 'foo.bar) "foo.bar"))
        (print (read-all-from-bytes ""))
        (print (read "(true false 0x2a -55)"))
        (define data "\x00\xFF\t\n\r\\\"\0")
        (print (bytes-len data)) (print (bytes-ref data 1))
        (define copy (bytes-slice data 0 8)) (gc)
        (print (bytes-eq? data copy)) (bytes-set! data 0 23)
        (print (bytes-eq? data copy)) (print (bytes-eq? "" (bytes-slice data 2 2)))
        (print (bytes-slice copy 2 7))
    ''', b'((module foo_bar (export foo.bar) (import) (fn foo-bar (+ <= != #t #f 57005))) bye)\n'
         b'#t\n#t\n()\n(true false 42 -55)\n8\n255\n#t\n#f\n#t\n\t\n\r\\"\n')
    # A static quoted pair can point into moving space. Keep both indirect
    # cycles alive and print twice to exercise header restoration.
    check('''
        (define cycle '(a b)) (set-cdr! (cdr cycle) cycle)
        (set-car! cycle (cons 7 '()))
        (gc) (print cycle) (gc) (print cycle)
        (define self (cons 0 5)) (set-car! self self) (print self)
        (set-cdr! self (vector 1)) (vector-set! (cdr self) 0 self)
        (gc) (print (eq? (vector-ref (cdr self) 0) self))
    ''', b'((7) b . #<cycle>)\n((7) b . #<cycle>)\n(#<cycle> . 5)\n#t\n')
    # Force repeated collections at closure creation and slice allocation.
    check('''
        (define loop (lambda (n data)
          (if (= n 0) (bytes-ref data 2)
              (let ((get (lambda () data)))
                  (loop (- n 1) (bytes-slice (get) 0 17))))))
        (print (loop 5000 (read "\\\"abcdefghijklmnopq\\\"")))
    ''', b'99\n')
    # Local superinstructions must dereference captured boxes, preserve
    # lexical shadowing, and distinguish predicates from ordinary values.
    check('''
        (define calc (lambda (x)
          (begin (lambda () x) (set! x (+ x 2)) (gc)
            (if (< x 10) (- x 1) (+ x 1)))))
        (print (calc 2)) (print (calc 12))
        (print ((lambda (x) (< x 3)) 2))
        (print ((lambda (x) (pair? x)) #t))
        (print ((lambda (x) (begin (lambda () x) (gc)
          (if (pair? x) (+ (car x) (cdr x)) 0))) (cons 2 3)))
        (print ((lambda (+ x) (+ x 2)) - 7))
        (print ((lambda (op x) (op x)) car '(7)))
        (print ((lambda (n) (if (< n 5) 2 1)) 6))
    ''', b'3\n15\n#t\n#f\n5\n5\n7\n1\n')
    # A guarded return can consume a computed unary argument directly,
    # but the same expression must also honor a changed callee or body.
    check('''
        (define sum (lambda (x) (if (< x -1) x (+ 2 (sum (+ x -3))))))
        (print (sum 5))
        (define step (lambda (n) (if (< n 1) n
          (begin (set! step (lambda (x) 99)) (+ 2 (step (- n 1)))))))
        (print (step 1))
        (define size (lambda (n) (if (< n 1) 10 (+ 1 (size (- n 1))))))
        (print (size 2))
        (define choose (lambda (x y) (begin (lambda () y) (gc)
          (if (pair? x) 1 (if (null? y) 2 (if (number? y) y 3))))))
        (print (choose nil 42)) (print (choose 1 nil)) (print (choose 1 #f))
    ''', b'2\n101\n12\n42\n2\n3\n')
    # Short names can begin at the very first payload byte. Test all
    # padding widths, delimiter lookalikes and comments ending at EOF.
    check('''
        (print (read-all-from-bytes ";done"))
        (print (read-all-from-bytes "a ab abc abcd abcde abcdef abcdefg abcdefgh abcdefghi;end"))
        (print (eq? (read "a@~!") 'a@~!))
    ''', b'()\n(a ab abc abcd abcde abcdef abcdefg abcdefgh abcdefghi)\n#t\n')
    check('''
        (define b (make-bytes 9))
        (print (store-le! b 1 -258 8))
        (print (store-le! b 9 0 0))
        (print (bytes-ref b 0)) (print (bytes-ref b 1))
        (print (bytes-ref b 2)) (print (bytes-ref b 8))
        (print (store-le! b 0 0x12345678 3))
        (print (bytes-ref b 0)) (print (bytes-ref b 2))
        (define key (symbol-slot 'key)) (gc)
        (print (= key (symbol-slot (read "key"))))
        (print (< key 1024)) (print (>= key 0))
    ''', b'9\n9\n0\n254\n254\n255\n3\n120\n52\n#t\n#t\n#t\n')
    check(r'''
        (define src "(const n u64 0xffffffffffffffff) 1234567890123456")
        (define module (read-s1 src)) (gc)
        (print module) (print src)
        (print (read-all-from-bytes "1234567890123456"))
        (print (read "1234567890123456"))
        (print (read-s1 "(a 0x1234 123456789012345 \"1234567890123456\")"))
        (print ((lambda (r) (r "1234567890123456")) read-s1))
        (print (eq? (car (cdr module)) '@1234567890123456))
        (define pairs '((a 1) (b 2) (a 3)))
        (print (assq 'a pairs)) (print (assq 'c pairs))
        (print (eq? (assq 'b pairs) (car (cdr pairs))))
    ''', b'((const n u64 @0xffffffffffffffff) @1234567890123456)\n'
         b'(const n u64 0xffffffffffffffff) 1234567890123456\n'
         b'(1234567890123456)\n1234567890123456\n((a 4660 123456789012345 1234567890123456))\n'
         b'(@1234567890123456)\n#t\n(a 1)\n#f\n#t\n')
    # Vary symbol lengths over padding boundaries. Collections must find
    # every global cell without visiting the sparse hash table.
    names = ['prefix' + 'x'*i for i in range(40)]
    check(''.join(f'(define {name} (cons {i} nil))' for i, name in enumerate(names))
          + '(gc)(gc)' + ''.join(f'(print (car {name}))' for name in names),
          ''.join(f'{i}\n' for i in range(len(names))).encode())
    for program, message in [
        ("(assq 'a '(1))", 'wrong type'), ("(assq 'a 3)", 'wrong type'),
        ('(read-s1 1)', 'wrong type'), ('(nil 1)', 'wrong type'),
        ('(define f (lambda (x y) (+ x (f (- x 1))))) (f 3 0)', 'wrong arity'),
        ('(define f (lambda (x y) (f x))) (f 1 2)', 'wrong arity'),
        ('(store-le! "x" 1 0 1)', 'out of bounds'), ('(store-le! "" -1 0 0)', 'out of bounds'),
        ('(store-le! (make-bytes 9) 0 1 9)', 'out of bounds'), ('(symbol-slot 1)', 'wrong type'),
        ('(store-le! "" 0 #f 0)', 'wrong type'), ('(store-le! "" 0 0 #f)', 'wrong type'),
        ('((lambda (x) (+ x 2)) #t)', 'wrong type'), ('((lambda (x) (< x 1)) nil)', 'wrong type'),
        ('((lambda (x) (- x 1)) -4611686018427387904)', 'arithmetic error'),
        ('((lambda (x) (+ x 1)) 4611686018427387903)', 'arithmetic error'),
        ('((lambda (x) (cdr x)) 1)', 'wrong type'),
        ('(bytes-slice "abc" 1 0)', 'out of bounds'), ('(bytes-slice "abc" -1 2)', 'out of bounds'),
        ('(bytes-slice "abc" 0 4)', 'out of bounds'), ('(bytes-len (vector 1))', 'wrong type'),
        ('(bytes-eq? "" 1)', 'wrong type'), ('(set-car! 7 2)', 'wrong type'),
        ('(set! missing 1)', 'undefined symbol'), ('(set! + 42)', 'invalid syntax'),
        ('(let (1) 1)', 'invalid syntax'), ('(let ((x 1) (x 2)) x)', 'invalid syntax'),
        ('(read-all-from-bytes "(x))")', 'invalid syntax'), ('0x', 'invalid syntax'),
        ('0x3fffzzzz', 'invalid syntax'), ('0x4000000000000000', 'arithmetic error'),
        (r'"\xZZ"', 'invalid syntax'), ('(error "expected failure")', 'expected failure'),
    ]:
        source.write_text(program)
        if message.encode() not in run(vm, source, status=1).stderr:
            raise AssertionError((program, message))


def check_blade(vm, temp):
    source = temp / 'blade.lisp'
    source.write_text('''
        (define data (read-file (argv 1)))
        (define m (read data))
        (define all (read-all-from-bytes data))
        (gc)
        (print (car m)) (print (car (cdr m)))
        (print (eq? (car m) (car (car all))))
        (print (null? (cdr all)))
    ''')
    for name in ('elf64', 'kernel', 'quicksort', 'sha256', 'slab'):
        path = ROOT / f'grammar/examples/{name}.blade'
        module = path.read_bytes().split(maxsplit=2)[1]
        expected = b'module\n' + module + b'\n#t\n#t\n'
        result = run(vm, source, path).stdout
        if result != expected:
            raise AssertionError((path, result))


def walk_fixture(temp):
    # 499 steps x ten canonical S1 lines, a seven-line main and the
    # module/export/import lines. Thousands of distinct numbered names
    # stress symbol collisions. Independently checksum every atom in Python.
    lines = ['(module Scale', '  (export main)', '  (import)']
    for i in range(499):
        op = f'step{i-1}' if i else '+'
        lines.extend(f'''  (fn step{i} (params (x{i} u64) (y{i} u64)) u64
    (uses)
    (bounds (stack 65536) (heap 0) (steps 8192))
    (body
      (let a{i} ({op} x{i} y{i}))
      (let b{i} (^ a{i} {i}))
      (let c{i} (+ b{i} x{i}))
      (let d{i} (* c{i} 9))
      (let e{i} (^ d{i} y{i}))
      (return e{i})))'''.splitlines())
    lines.extend('''  (fn main (params) u64
    (uses)
    (bounds (stack 65536) (heap 0) (steps 8192))
    (body
      (let x (step498 1 2))
      (let y (& x 255))
      (return y)))'''.splitlines())
    text = '\n'.join(lines) + ')\n'
    assert len(text.splitlines()) == 5000
    atoms = re.findall(r'[^()\s]+', text)
    expected = sum(int(t) if t.isdecimal() else 1 for t in atoms)
    blade, script = temp/'scale.blade', temp/'walk.lisp'
    blade.write_text(text)
    script.write_text('''
        (define walk (lambda (x)
          (if (pair? x) (+ (walk (car x)) (walk (cdr x)))
            (if (null? x) 0 (if (number? x) x 1)))))
        (print (walk (read (read-file (argv 1)))))
    ''')
    return (script, blade), f'{expected}\n'.encode()


def bench(vm, temp):
    fib = FIXTURES / 'fib.lisp'
    times = []
    for _ in range(11):
        start = perf_counter_ns()
        result = run(vm, fib)
        times.append(perf_counter_ns() - start)
        if result.stdout != b'317811\n':
            raise AssertionError(result.stdout)
    print(f'fib28_ms={median(times)/1e6:.6f}')
    args, expected = walk_fixture(temp)
    times = []
    for _ in range(11):
        start = perf_counter_ns()
        result = run(vm, *args)
        times.append(perf_counter_ns() - start)
        assert result.stdout == expected, (result.stdout, expected)
    print(f'read_5kloc_blade_ms={median(times)/1e6:.6f}')
    # Linux wait4 can inherit the pre-exec Python high-water mark. The VM
    # never unmaps: sample its own resident pages at the end of each run.
    resident = []
    probe = temp / 'probe.lisp'
    for program in (fib, FIXTURES / 'emit.lisp'):
        probe.write_bytes(program.read_bytes() + b'\n(print (read-file "/proc/self/smaps_rollup"))')
        text = run(vm, probe, temp / 'probe.elf').stdout
        resident.append(int(re.search(rb'Rss:\s+([0-9]+) kB', text)[1]))
    print(f'peak_rss_kb={max(resident)}')


def test(temp):
    times = []
    for _ in range(11):
        start = perf_counter_ns()
        vm = build(temp)
        times.append(perf_counter_ns() - start)
    print(f'bootstrap_hex0_asm0_lisp0_ms={median(times)/1e6:.6f}')
    print(f'lisp0_binary_bytes={vm.stat().st_size}')
    assert vm.stat().st_size <= 10240
    asm = SOURCE.read_bytes()
    print(f'lisp0_asm_lines={len(asm.splitlines())}')
    size = b'16777216  # bytes per semispace'
    if asm.count(size) != 1:
        raise AssertionError('missing semispace sizing instruction')
    tiny = executable(temp / 'tiny', assemble(temp / 'asm0', asm.replace(size, b'4096')))
    for exe in (vm, tiny):
        check_elf(exe)
        check_programs(exe, temp)
        extensions(exe, temp)
    check_blade(vm, temp)
    check_errors(vm, tiny, temp)
    bench(vm, temp)
    print('all_tests_pass=1')


if __name__ == '__main__':
    if sys.argv[1:2] == ['--build'] and len(sys.argv) == 3:
        print(build(sys.argv[2]))
    elif len(sys.argv) != 1 or not __debug__:
        sys.exit(__doc__)
    else:
        with tempfile.TemporaryDirectory() as tmp:
            test(Path(tmp))
