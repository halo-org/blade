"""Native Lisp0: python3 test/reference/test_lisp0.py [--build DIR]."""
from pathlib import Path
import random
import re
import struct
import sys

from native_cli import ROOT, median_ns, checked, read_exe, workspace
from test_hex0 import build_hex0, run as assemble, write_exe


FIXTURES = ROOT / 'test/fixtures'
SOURCE = ROOT / 'bootstrap/lisp/lisp0.asm'


def build(directory):
    directory = Path(directory)
    directory.mkdir(exist_ok=True, parents=True)
    hex0 = build_hex0(directory)
    asm0 = write_exe(directory / 'asm0', assemble(hex0, (ROOT / 'bootstrap/assembler/asm0.hex').read_bytes()))
    return write_exe(directory / 'lisp0', assemble(asm0, SOURCE.read_bytes()))


def check_handlers(asm0, source, image):
    # Rebuild the table as ordinary jumps so stale offsets can be repaired
    # before Lisp0 is able to bootstrap the native layout checker.
    body, marker, table = source.partition(b'\n:handler_table\n')
    rows = re.findall(rb'# back16 (\w+) +(\d+) (.+)', table)
    assert [int(op) for _, op, _ in rows] == list(range(73))
    jumps = b''.join(b'jmp ' + label + b'\n' for label, _, _ in rows)
    probe = assemble(asm0, body + marker + jumps)
    start = len(probe) - 5 * len(rows)
    assert len(image) == start + 2 * len(rows)
    fixes = []
    for i, (opcode, displacement) in enumerate(struct.iter_unpack('<Bi', probe[start:])):
        assert opcode == 0xe9
        target = start + 5 * (i + 1) + displacement
        assert 120 <= target < start
        slot = start + 2 * i
        expected = struct.pack('<H', slot - target)
        if image[slot:slot+2] != expected:
            label, _, description = rows[i]
            fixes.append(f'    db {expected[0]:#04x} db {expected[1]:#04x}  '
                         f'# back16 {label.decode()}  {i} {description.decode()}')
    assert not fixes, 'stale Lisp0 handler offsets\n' + '\n'.join(fixes)


def reject(vm, message, *args):
    p = checked(vm, *args, status=1, error=None)
    assert message in p.stderr.decode(), (args, message, p.stderr)


def errors(vm, source, cases):
    for message, programs in cases.items():
        for program in programs:
            source.write_text(program)
            reject(vm, message, source)


def check_emit(vm, temp):
    program = temp / 'image'
    program.unlink(missing_ok=True)
    checked(vm, FIXTURES / 'emit.lisp', program)
    data = read_exe(program)
    assert len(data) == 2714
    # Independent encoding oracle for every emitted instruction.
    push = lambda n: b'\x68' + struct.pack('<I', n)
    sub = b'\x5f\x58\x29\xf8\x50'
    tree = push(3)
    for _ in range(8):
        tree = tree + tree + b'\x5f\x58\x01\xf8\x50'
    product = push(6) + push(7) + b'\x5f\x58\x0f\xaf\xc7\x50'
    end = b'\x5f\xb8\x3c\0\0\0\x0f\x05'
    assert data[120:] == product + tree + push(768) + sub + sub + end
    checked(program, status=42)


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


def program_checker(vm, source):
    def check(program, expected, *args):
        source.write_text(program)
        out = checked(vm, source, *args).stdout
        if isinstance(expected, str):
            expected = expected.encode()
        assert out == expected, (program, out[:256], expected[:256])
    return check


def check_programs(vm, temp):
    source = temp / 'in.lisp'
    check = program_checker(vm, source)
    check('', '')
    # Alternate decimal and hex after a full-width token. Whitespace,
    # comments and the string escape must not leave stale high bits.
    check(r'''(print (read-all-from-bytes
        "0x3fffffffffffffff ; skip 0xff\n(-42 0XfF (123 0xAb)) ; eof"))
        (print (bytes-ref "\xFF" 0))''',
        '(4611686018427387903 (-42 255 (123 171)))\n255\n')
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
    # Operand bytes are unsigned. Exercise the highest arity and slot.
    params = [f'x{i}' for i in range(255)]
    args = [str(i) for i in range(255)]
    check(f"(define last (lambda ({' '.join(params)}) x254)) (print (last {' '.join(args)}))",
          '254\n')
    # Leave room to box the captured frame in the 4 KiB semispace.
    check(f"""(define capture (lambda ({' '.join(params[:129])}) (lambda () x128)))
        (define saved (capture {' '.join(args[:129])})) (gc) (print (saved))""", '128\n')
    # More calls than the value stack can hold, changing frame width.
    check('''(define even (lambda (n) (if (= n 0) #t (odd (- n 1) 99))))
        (define odd (lambda (n x) (begin x (if (= n 0) #f (even (- n 1))))))
        (print (even 1000001))
    ''', '#f\n')
    # The same read sees a box only if the lambda ran. Discarding the
    # call result must retain earlier operands even across a collection.
    check("""
        (define read-x (lambda (x capture)
          (if capture ((lambda () (set! x (cons 42 nil)))) nil)
          (gc) x))
        (read-x 0 #f)
        (print (cons 1 (begin (read-x nil #t) (read-x 'plain #f))))
        (print (read-x 0 #t))
        (print (read-x #f #f))
    """, '(1 . plain)\n(42)\n#f\n')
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
    # Both indirect cycles return through the same printer. A second
    # traversal must revisit unmarked nodes, even after collection.
    check('''(define v (vector 2)) (define p (cons 'head v))
        (vector-set! v 0 p) (vector-set! v 1 v)
        (print v) (gc) (print p) (print v)
        (print (length v)) (print (bytes-len "abc"))
        (print (emit-byte 90))''',
          '#((head . #<cycle>) #<cycle>)\n(head . #(#<cycle> #<cycle>))\n'
          '#((head . #<cycle>) #<cycle>)\n2\n3\nZ#t\n')
    original, copy = temp / 'original', temp / 'copy'
    for data in (bytes(range(256)), b''):
        original.write_bytes(data)
        copy.unlink(missing_ok=True)
        check('''(print (argv 0)) (define data (read-file (argv 1)))
            (print (length data)) (gc) (print (write-file (argv 2) data))''',
              f'{source}\n{len(data)}\n#t\n', original, copy)
        assert copy.read_bytes() == data
    programs, outputs = zip(*arithmetic_cases())
    check('\n'.join(programs), '\n'.join(outputs) + '\n')
    assert checked(vm, FIXTURES / 'fib.lisp').stdout == b'317811\n'
    check_emit(vm, temp)


def check_tags(vm, temp):
    source = temp / 'tags.lisp'
    check = program_checker(vm, source)
    # Exercise the same predicates through direct opcodes, fused local
    # tests and first-class primitives. Neither large nor small fixnums
    # are pointers even when their payload looks like an arena address.
    values = [('nil', None), ('#t', None), ('+', None), ('(lambda () 0)', None),
              ('0', 'number'), ('256', 'number'), ('-4611686018427387904', 'number'),
              ('0x1400000', 'number'), ("'s", 'symbol'), ('""', 'bytes'),
              ('(vector 1)', 'vector'), ("'(1)", 'pair'), ('(cons 1 2)', 'pair')]
    for kind in ('pair', 'number', 'symbol', 'bytes', 'vector'):
        program = [f'(define probe (lambda (x op) (print ({kind}? x)) (print (op x))))']
        expected = []
        for value, tag in values:
            program.append(f'(print ({kind}? {value})) (probe {value} {kind}?)')
            expected.append(('#t\n' if tag == kind else '#f\n') * 3)
        check('\n'.join(program), ''.join(expected))
    errors(vm, source, {'wrong type': [
        f'({op} {value}{arg})' for value, tag in values if tag != 'pair'
        for op, arg in [('car', ''), ('cdr', ''), ('set-car!', ' 0'), ('set-cdr!', ' 1')]]})
    # Each escape consumes exactly two digits, including the zero byte.
    digits = ''.join(f'\\x{i:02X}\\x{255-i:02x}' for i in range(256))
    payload = bytes(n for i in range(256) for n in (i, 255-i))
    check(f'(print "{digits}Z")', payload + b'Z\n')
    errors(vm, source, {'invalid syntax': [r'"\x"', r'"\x0"', r'"\xfg"', r'"\xG1"']})


def check_dispatch(vm, temp):
    source = temp / 'dispatch.lisp'
    check = program_checker(vm, source)
    # Exercise the shared numeric entry with both direct and tail calls.
    # Compare in both directions and at equality across the sign boundary.
    lo, hi = -(1 << 62), (1 << 62) - 1
    program = ['(define apply2 (lambda (f x y) (f x y)))']
    expected = []
    for x, y in ((lo, hi), (hi, lo), (lo, lo), (hi, hi)):
        for op, value in (('<', x < y), ('>', x > y), ('<=', x <= y), ('>=', x >= y)):
            program.append(f'(print ({op} {x} {y})) (print (apply2 {op} {x} {y}))')
            expected.append(('#t\n' if value else '#f\n') * 2)
    for op, x, y, value in (('+', lo, hi, -1), ('-', lo, -1, lo + 1),
                            ('*', lo, 1, lo), ('/', -17, 5, -3), ('%', -17, 5, -2)):
        program.append(f'(print ({op} {x} {y})) (print (apply2 {op} {x} {y}))')
        expected.append(f'{value}\n' * 2)
    check('\n'.join(program), ''.join(expected))
    errors(vm, source, {
        'wrong type': [f'((if #t {op} +) {args})' for op in '+ - * / % < > <= >='.split()
                       for args in ('#f 0', '1 nil', "'a 'b")] +
                      [f'((lambda (f) (f)) {v})' for v in ('nil', '#f', '#t', '0', "'if")],
        'invalid syntax': [f'(print {name})' for name in ('quote', 'define', 'lambda', 'set!')],
        'arithmetic error': [f'(- {lo} 1)', f'(* {lo} -1)', f'((if #t / +) {lo} -1)'],
    })

    # Retain a boxed pair and a vector across collection. Local pair tests
    # either return a boolean or consume a branch before the closure reads it.
    check('''
        (define probe (lambda (x) (if (pair? x) (car x) 'miss)))
        (define test (lambda (x) (pair? x)))
        (define saved (let ((x (cons 7 9)) (v (vector 2)))
          (lambda (y) (begin (vector-set! v 1 x) (set! x y) v))))
        (gc) (print (saved 'next)) (gc) (print (saved nil))
        (print (probe -4611686018427387904)) (print (probe nil))
        (print (probe (vector 0))) (print (probe '(match)))
        (print (test 0x1400000)) (print (test (cons nil nil)))
    ''', '#(0 (7 . 9))\n#(0 next)\nmiss\nmiss\nmiss\nmatch\n#f\n#t\n')

    # Cross every reset and shared prefix in the reordered builtin stream.
    check('''
        (let ((run gc) (size vector-len) (same eq?) (equal ==) (make make-bytes)
              (copy bytes-copy!) (name symbol->bytes) (slot symbol-slot)
              (put store-le!) (find assq) (all read-all-from-bytes) (one read-s1))
          (let ((buf (make 9)))
            (print (run)) (print (size (vector 0))) (print (bytes-ref buf 8))
            (print (copy buf 0 (name 'abc))) (print (put buf 3 0x6564 2))
            (print (bytes-slice buf 0 5)) (print (equal (slot 'abc) (slot (read "abc"))))
            (print (same (car (find 'b (all "(a 1) (b 2)"))) 'b))
            (print (one "1234567890123456"))))
    ''', '#t\n0\n0\n3\n5\nabcde\n#t\n#t\n(@1234567890123456)\n')


def check_primitive_arities(vm, temp):
    # This inventory is independent of the VM's opcode order. A literal
    # call is checked while compiling, even in an untaken branch. Passing
    # the same primitive as a value defers the check until dispatch.
    names = (
        'gc',
        'car cdr null? pair? number? symbol? bytes? vector? vector make-bytes '
        'length read-file argv print read emit-byte not bytes-len read-all-from-bytes '
        'error symbol->bytes vector-len symbol-slot read-s1',
        '+ - * / % < = cons vector-ref bytes-ref write-file > <= >= set-car! '
        'set-cdr! bytes-eq? eq? == assq',
        'vector-set! bytes-set! bytes-slice bytes-copy!',
        'store-le!',
    )
    source = temp / 'arity.lisp'
    check = program_checker(vm, source)
    for arity, group in enumerate(names):
        for name in group.split():
            call = f'({name}{" nil" * arity})'
            check(f'(if #f {call} (print 42))', '42\n')
            for n in (arity - 1, arity + 1):
                if n < 0:
                    continue
                args = ' nil' * n
                for program in (f'(if #f ({name}{args}) (print 42))',
                                f'((if #t {name} #f){args})'):
                    source.write_text(program)
                    result = checked(vm, source, status=1, error=b'lisp0: wrong arity\n')
                    assert not result.stdout, program

    # Aliases reset the opcode sequence. Check their results and the
    # first primitive after the aliases through first-class calls.
    check('''(let ((same eq?) (equal ==) (size vector-len)
                   (copy bytes-copy!) (put store-le!) (out (make-bytes 4)))
               (print (same (size (vector 3)) 3))
               (print (equal (copy out 0 "ab") 2))
               (print (put out 2 0x6463 2)) (print out))''', '#t\n#t\n4\nabcd\n')


def check_tail_frames(vm, temp):
    # Grow a one-argument frame over the source, then shrink it to just
    # the closure. At arity 255 the move must copy 256 full-width words.
    source = temp / 'tail.lisp'
    check = program_checker(vm, source)
    for n in (0, 1, 2, 7, 31, 127, 128, 254, 255):
        params = [f'p{i}' for i in range(n)]
        values = [str((-1)**i * (2**59 + i * (2**32 + 1))) for i in range(n)]
        args = values.copy()
        if n:
            args[n // 2] = "(cons 'live 73)"
            values[n // 2] = '(live . 73)'
        body = ' '.join(f'(print {p})' for p in params)
        check(f"""(define finish (lambda (result) (lambda () (gc) result)))
            (define make (lambda (done) (lambda ({' '.join(params)}) (gc) {body} (done))))
            (define wide (make (finish 42)))
            (define forward (lambda (go) (go {' '.join(args)})))
            (print (forward wide))""", '\n'.join(values + ['42', '']))
        if n == 255:
            source.write_text(f"""(define wide (lambda ({' '.join(params)}) 0))
                (define forward (lambda () (wide {' '.join(args[:-1])}))) (forward)""")
            reject(vm, 'wrong arity', source)


def check_read_file(vm, temp):
    source = temp / 'reader.lisp'
    data = temp / 'source'
    check = program_checker(vm, source)
    # At byte zero the prefix cannot be written into the input. Force a
    # collection before parsing on the small VM, then reuse file scratch.
    words = '18446744073709551615 0xffffffffffffffff end'
    data.write_text(words + ';' + 'x' * 100)
    expected = '(@18446744073709551615 @0xffffffffffffffff end)\n'
    check('''(define module (read-s1 (read-file (argv 1))))
        (read-file (argv 0)) (gc) (print module)''', expected, data)
    check('''(define read-bytes (lambda (path) (read-file path)))
        (define text (read-bytes (argv 1))) (print (read-s1 text))
        (print text)''', expected + data.read_text() + '\n', data)
    data.write_bytes(b'')
    check('(print (read-s1 (read-file (argv 1))))', '()\n', data)
    data.write_bytes(b'(')
    reject(vm, 'invalid syntax', source, data)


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
    errors(small, source, cases)
    source.write_text('(print (read-s1 (read-file (argv 1))))')
    data = temp / 'too-many-bytes'
    data.write_bytes(b' ' * 4096)
    reject(small, 'heap exhausted', source, data)
    # A literal is static and can be larger than the tiny semispace.
    token = '9' * 4200
    program_checker(small, source)(f'(print (read-s1 "{token}"))', f'(@{token})\n')
    # The fatal path adds a prefix. Lisp's error writes raw bytes instead.
    # Both end with one newline and exit 1, even after a successful write.
    source.write_text(r'(error "raw\x00\xff")')
    assert checked(vm, source, status=1, error=b'raw\0\xff\n').stdout == b''
    source.write_text('(print 0x12g)')
    assert checked(vm, source, status=1, error=b'lisp0: invalid syntax\n').stdout == b''
    reject(vm, 'need program')
    reject(vm, 'file error', temp / 'absent')
    source.write_bytes(b' ' * (4194304 + 1))
    reject(vm, 'too large', source)


def extensions(vm, temp):
    source = temp / 'features.lisp'
    check = program_checker(vm, source)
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
    # Direct and first-class setters return the newly stored value. Keep
    # both full-width fixnums live through a vector reference and GC.
    check('''
        (define p (cons nil nil)) (define v (vector 1))
        (define set-tail set-cdr!)
        (print (set-car! p -4611686018427387904))
        (print (set-tail p 4611686018427387903))
        (print (eq? (vector-set! v 0 p) p))
        (gc) (print (vector-ref v 0))
    ''', b'-4611686018427387904\n4611686018427387903\n#t\n'
         b'(-4611686018427387904 . 4611686018427387903)\n')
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
    check("""
        (define classify (lambda (x)
          (if (pair? x) (car x) (if (number? x) 2 (if (null? x) 3 4)))))
        (print (classify '(1))) (print (classify -1)) (print (classify nil))
        (print (classify #t)) (print (classify 's)) (print (classify "abc"))
        (print (classify (vector 0))) (print (classify (cons 5 6)))
    """, b'1\n2\n3\n4\n4\n4\n4\n5\n')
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
    # Direct and higher-order addition share the same tagged operand check.
    check("""
        (define add (lambda (x y) (+ x y)))
        (define apply (lambda (f x y) (f x y)))
        (print (add 4611686018427387903 -4611686018427387904))
        (print (+ 7 (apply + -6 41)))
    """, b'-1\n42\n')
    errors(vm, source, {
        'wrong type': ['((lambda (f) (f 1 #f)) +)', '((lambda (x y) (+ x y)) 1 nil)'],
        'arithmetic error': ['((lambda (f) (f -4611686018427387904 -1)) +)'],
    })
    # Check every width, including the bytes on either side of the store.
    value = -0x123456789abcdef
    for width in range(9):
        initial = b'0123456789'
        expected = initial[:1] + struct.pack('<q', value)[:width] + initial[1+width:]
        check(f'(define dst "0123456789")(print (store-le! dst 1 {value} {width}))'
              + ''.join(f'(print (bytes-ref dst {i}))' for i in range(10)),
              ''.join(f'{n}\n' for n in [width+1, *expected]).encode())
    # Vary symbol lengths over padding boundaries. Collections must find
    # every global cell without visiting the sparse hash table.
    names = ['prefix' + 'x'*i for i in range(40)]
    check(''.join(f'(define {name} (cons {i} nil))' for i, name in enumerate(names))
          + '(gc)(gc)' + ''.join(f'(print (car {name}))' for name in names),
          ''.join(f'{i}\n' for i in range(len(names))).encode())
    errors(vm, source, {
        'wrong type': ["(assq 'a '(1))", "(assq 'a 3)", '(read-s1 1)', '(nil 1)', '(symbol-slot 1)',
            '(store-le! "" 0 #f 0)', '(store-le! "" 0 0 #f)', '((lambda (x) (+ x 2)) #t)',
            '((lambda (x) (< x 1)) nil)', '((lambda (x) (cdr x)) 1)', '(bytes-len (vector 1))',
            '(bytes-eq? "" 1)', '(set-car! 7 2)', '(bytes-copy! "a" #f "a")'],
        'wrong arity': ['(define f (lambda (x y) (+ x (f (- x 1))))) (f 3 0)',
            '(define f (lambda (x y) (f x))) (f 1 2)'],
        'out of bounds': ['(store-le! "x" 1 0 1)', '(store-le! "" -1 0 0)',
            '(store-le! (make-bytes 9) 0 1 9)', '(bytes-slice "abc" 1 0)',
            '(bytes-slice "abc" -1 2)', '(bytes-slice "abc" 0 4)', '(bytes-copy! "a" 1 "a")'],
        'arithmetic error': ['((lambda (x) (- x 1)) -4611686018427387904)',
            '((lambda (x) (+ x 1)) 4611686018427387903)', '0x4000000000000000'],
        'undefined symbol': ['(set! missing 1)'],
        'invalid syntax': ['(set! + 42)', '(let (1) 1)', '(let ((x 1) (x 2)) x)',
            '(read-all-from-bytes "(x))")', '0x', '0x3fffzzzz', '"\\xZZ"'],
        'expected failure': ['(error "expected failure")'],
    })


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
        assert checked(vm, source, path).stdout == expected, path


def walk_fixture(temp):
    # 499 steps x ten canonical S1 lines, a seven-line main and the
    # module/export/import lines. Thousands of distinct numbered names
    # stress symbol collisions. Independently checksum every atom in Python.
    lines = ['(module Scale', '  (export main)', '  (import)']
    for i in range(499):
        op = f'step{i-1}' if i else '+'
        lines.extend(f'''  (contract step{i} (params (x{i} u64) (y{i} u64)) (returns u64)
    (uses)
    (bounds (stack 65536) (heap 0) (steps 8192)))
  (fn step{i} (x{i} y{i})
    (let a{i} ({op} x{i} y{i}))
    (let b{i} (^ a{i} {i}))
    (let c{i} (+ b{i} x{i}))
    (let d{i} (* c{i} 9))
    (let e{i} (^ d{i} y{i}))
    (return e{i}))'''.splitlines())
    lines.extend('''  (contract main (params) (returns u64)
    (uses)
    (bounds (stack 65536) (heap 0) (steps 8192)))
  (fn main ()
    (let x (step498 1 2))
    (let y (& x 255))
    (return y))'''.splitlines())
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
    cases = [('fib28_ms', (fib,), b'317811\n'),
             ('read_5kloc_blade_ms', *walk_fixture(temp))]
    for metric, args, expected in cases:
        ns = median_ns(11, expected, lambda: checked(vm, *args).stdout)
        print(f'{metric}={ns / 1e6:.6f}')
    # Linux wait4 can inherit the pre-exec Python high-water mark. The VM
    # never unmaps: sample its own resident pages at the end of each run.
    resident = []
    probe = temp / 'probe.lisp'
    for program in (fib, FIXTURES / 'emit.lisp'):
        probe.write_bytes(program.read_bytes() + b'\n(print (read-file "/proc/self/smaps_rollup"))')
        text = checked(vm, probe, temp / 'probe.elf').stdout
        resident.append(int(re.search(rb'Rss:\s+([0-9]+) kB', text)[1]))
    print(f'peak_rss_kb={max(resident)}')


def test(temp):
    vm = temp / 'lisp0'
    ns = median_ns(11, vm, build, temp)
    print(f'bootstrap_hex0_asm0_lisp0_ms={ns / 1e6:.6f}')
    print(f'lisp0_binary_bytes={vm.stat().st_size}')
    asm = SOURCE.read_bytes()
    check_handlers(temp / 'asm0', asm, vm.read_bytes())
    assert vm.stat().st_size <= 5049
    print(f'lisp0_asm_lines={len(asm.splitlines())}')
    size = b'16777216  # bytes per semispace'
    assert asm.count(size) == 1, 'missing semispace sizing instruction'
    tiny = write_exe(temp / 'tiny', assemble(temp / 'asm0', asm.replace(size, b'4096')))
    for exe in (vm, tiny):
        read_exe(exe)
        check_programs(exe, temp)
        check_tags(exe, temp)
        check_dispatch(exe, temp)
        check_primitive_arities(exe, temp)
        check_tail_frames(exe, temp)
        check_read_file(exe, temp)
        extensions(exe, temp)
    check_blade(vm, temp)
    check_errors(vm, tiny, temp)
    bench(vm, temp)
    print('all_tests_pass=1')


if __name__ == '__main__':
    if sys.argv[1:2] == ['--build'] and len(sys.argv) == 3:
        print(build(sys.argv[2]))
    elif len(sys.argv) != 1:
        sys.exit(__doc__)
    else:
        with workspace() as tmp:
            test(tmp)
