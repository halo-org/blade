"""Build the raw seed chain, then check Lisp0's compiler and its native results."""

import hashlib
import random
from statistics import median
import struct
from time import perf_counter_ns

from native_cli import ROOT, checked, forms, read_exe, workspace
from test_lisp0 import build
from window_cases import WINDOW_SOURCE, check_windows

BOOT = ROOT / 'bootstrap' / 'compiler' / 'boot.lisp'
PROGRAMS = ROOT / 'test' / 'boot'
FRONTEND = [ROOT / p for p in ('compiler/driver/arena.blade', 'compiler/syntax/lex.blade', 'compiler/syntax/parse.blade', 'compiler/syntax/fmt.blade')]
GHOST = {'requires', 'ensures', 'ghost-enum', 'spec-fn', 'ghost-fn', 'proof',
         'meta', 'ct', 'inv', 'invariant', 'decreases', 'assert', 'by'}


def run(*argv, data=b'', status=0):
    return checked(*argv, data=data, status=status, timeout=10).stdout


def strip(form):
    # Project complete forms so proof words inside strings stay intact.
    if isinstance(form, str):
        return form
    if form and form[0] in GHOST:
        return ''
    return '( ' + ' '.join(filter(None, map(strip, form))) + ' )'


def compile_program(vm, sources, dest):
    dest.unlink(missing_ok=True)
    start = perf_counter_ns()
    out = run(vm, BOOT, *sources, '-o', dest)
    elapsed = perf_counter_ns()-start
    assert out == b''
    read_exe(dest)
    return elapsed


def mini_images(compiler, directory):
    # Exercise every possible exit byte in a child compiled by Mini.
    # The final digit lands on the last byte of its single 4096-byte
    # read. Reuse the output path to catch stale exit bytes.
    source, child = directory / 'long input', directory / 'mini child'
    for result in range(256):
        tail = f'{2**64 - 1} + {result + 1}'.encode()
        source.write_bytes(tail.rjust(4096) + b'!')
        assert not run(compiler, source, child)
        body = struct.pack('<BIBI2s', 0xbf, result, 0xb8, 231, b'\x0f\x05')
        assert read_exe(child)[120:] == body
        assert not run(child, status=result)
    # Invalid inputs must leave an existing output file untouched. Move
    # the same invalid byte just inside the read and end on a plus sign.
    previous = read_exe(child)
    for text, status in ((b'', 3), (b'1!'.rjust(4096), 4), (b'1+'.rjust(4096) + b'2', 4)):
        source.write_bytes(text)
        assert not run(compiler, source, child, status=status)
        assert read_exe(child) == previous
    print('boot_mini_exit_bytes=256')


def native(images, directory):
    assert run(images['hello']) == b'Hello, Blade!\n'
    assert run(images['echo']) == b''
    assert run(images['echo'], 'argv', '', 'a b', 'λ') == 'argv\n\na b\nλ\n'.encode()
    # Raw argument bytes, including embedded newlines and non-UTF-8,
    # separated by empty arguments and spanning multiple pages.
    raw = bytes(range(1, 256)) * 17
    for n in (255, 256, 257, 4095, 4096, 4097):
        args = (b'', raw[:n], b'', raw[:n][::-1], b'')
        assert run(images['echo'], *args) == b''.join(arg + b'\n' for arg in args)
    assert run(images['fib']) == struct.pack('<I', 317811)
    rng = random.Random(4194424)
    for size in (0, 1, 2, 7, 64, 127, 256):
        for data in (rng.randbytes(size), bytes(range(size)), bytes([42])*size):
            assert run(images['quicksort'], data=data) == bytes(sorted(data))
    for data in (b'', b'abc', bytes(range(32)), rng.randbytes(55)):
        assert run(images['sha256'], data=data) == hashlib.sha256(data).digest()
    run(images['sha256'], data=bytes(56), status=1)
    for n in (0, 1, 2, 31):
        run(images['features'], *(['arg']*n), status=40+n)
    source = directory / 'expression'
    for i, (text, status) in enumerate([('0', 0), ('1 + 41\n', 42), ('128+255+128', 255)]):
        child = directory / f'child-{i}'
        source.write_text(text)
        run(images['mini'], source, child)
        read_exe(child)
        assert run(child, status=status) == b''
    source.write_text('12+x')
    run(images['mini'], source, directory / 'bad', status=4)
    assert not (directory / 'bad').exists()
    # Compile the actual self-host frontend, then require byte-exact self-formatting.
    for path in FRONTEND:
        assert run(images['front'], data=path.read_bytes()) == path.read_bytes()


def guards(vm, directory):
    source, image = directory / 'guards.blade', directory / 'guard'
    for expr in ('(at a 2)', '(at a (- 0 1))', '(len (window a 1 2))',
                 '(/ 1 0)', '(<< 1 64)', '(% (i64 0x8000000000000000) (- 0 1))', '(len (argv 1))'):
        source.write_text(f'''(module Guard (export main) (import)
            (contract main (params) (returns u64) (uses) (bounds (stack 256) (heap 0) (steps 100)))
            (fn main ()
              (let (mut a) (type (array u8 2))) (return {expr})))''')
        compile_program(vm, [source], image)
        run(image, status=255)


def shared_guards(vm, directory):
    source, image = directory / 'guards.blade', directory / 'guard'
    cmp = bytes.fromhex('48 39 d0')

    def compile_checks(body):
        source.write_text(f"""(module Guard (export main) (import)
            (contract main (params) (returns u64) (uses linux) (bounds (stack 256) (heap 0) (steps 1024)))
            (fn main ()
              (let (mut a) (type (array u8 2)))
              {body}
              (return 42)))""")
        compile_program(vm, [source], image)
        code = image.read_bytes()
        sites = [i + len(cmp) for i in range(149, len(code)) if code.startswith(cmp, i)]
        for pc in sites:
            if code[pc] == 0x73:
                target = pc + 2 + struct.unpack_from('b', code, pc + 1)[0]
                assert target in sites and target < pc
                assert code[target:target+2] == bytes.fromhex('0f 83')
            else:
                assert code[pc:pc+2] == bytes.fromhex('0f 83')
                assert pc + 6 + struct.unpack_from('<i', code, pc + 2)[0] == 137
        return [code[pc] for pc in sites]

    # The first when shrinks around both sites. Its long guard can
    # still serve the third check, but not across the next open when.
    assert compile_checks("""
        (when (> (argc) 1)
          (let _ (at a 0))
          (let _ (at a (- (argc) 2))))
        (let _ (at a 0))
        (when (> (argc) 1) (let _ (at a 0)))""") == [0x0f, 0x73, 0x73, 0x0f]
    run(image, status=42)
    run(image, 'a', 'b', status=42)
    run(image, 'a', 'b', 'c', status=255)

    # The RHS is evaluated with the left operand on the stack. It gets
    # its own guard, then the next statement can reuse the outer guard.
    assert compile_checks("""
        (let _ (at a 0))
        (let _ (+ 1 (at a (argc))))
        (let _ (at a 1))""") == [0x0f, 0x0f, 0x73]
    run(image, status=42)
    run(image, 'a', status=255)

    # A 99-byte gap gives a displacement of -128. One more byte needs rel32.
    check = '(let _ (at a 0))'
    for padding, expected in [('(let _ (argc))' * 33, 0x73), ('(let _ 0)' * 50, 0x0f)]:
        assert compile_checks(check + padding + check) == [0x0f, expected]
        run(image, status=42)


def frame_tests(vm, directory):
    source, image = directory / 'frame-tests.blade', directory / 'frame-tests'
    source.write_text("""(module FrameTest (export main) (import)
        (contract choose (params (b bool)) (returns u64) (uses) (bounds (stack 512) (steps 1024)))
        (fn choose (b)
          (let (mut gap) (type (array u64 20)))
          (let wide (not b))
          (when b (when (not wide) (return 15)))
          (when wide (return 27))
          (return 99))
        (contract main (params) (returns u64) (uses) (bounds (stack 1024) (steps 2048)))
        (fn main ()
          (let word (u64 256))
          (when word (return (+ (choose true) (choose false))))
          (return 1)))""")
    compile_program(vm, [source], image)
    run(image, status=42)
    # Test the byte in place for either branch sense. The argument
    # uses disp8 and the local beyond gap needs disp32. Bit 8
    # of word must still affect the integer condition.
    code = image.read_bytes()[149:]
    assert bytes.fromhex('80 7d 10 00 74') in code
    far = bytes.fromhex('80 bd') + struct.pack('<i', -168)
    assert far + bytes.fromhex('00 75') in code
    assert far + bytes.fromhex('00 74') in code


def window_guards(image):
    # Both windows check start and length at the same stack depth.
    # The second JB must target the first JB, which jumps to the trap.
    code = image.read_bytes()
    prefix = bytes.fromhex('48 29 ce 0f 82')
    assert code.count(prefix) == 2
    pos = 149
    for _ in range(2):
        start = code.index(prefix, pos) + 3
        assert start + 6 + struct.unpack_from('<i', code, start + 2)[0] == 137
        pos = start + 6
        assert code[pos:pos+4] == bytes.fromhex('48 39 d6 72')
        assert pos + 5 + struct.unpack_from('b', code, pos + 4)[0] == start


def frame_arithmetic(vm, directory):
    source, image = directory / 'arithmetic.blade', directory / 'arithmetic'
    # A parameter uses disp8. The local beyond gap needs disp32.
    ops = [('+', '03', 25), ('-', '2b', 11), ('*', '0faf', 126),
           ('&', '23', 2), ('|', '0b', 23), ('^', '33', 21)]
    checks = '\n'.join(f'(when (!= ({op} 18 {name}) {expected}) (return 1))'
                       for name in ('x', 'y') for op, _, expected in ops)
    source.write_text(f"""(module Arithmetic (export main) (import)
        (contract calc (params (x i64)) (returns u64) (uses) (bounds (stack 512) (steps 1024)))
        (fn calc (x)
          (let (mut gap) (type (array u64 20)))
          (let y (u64 7))
          {checks}
          (when (not (< (- 0 x) 0)) (return 2))
          (let narrow (i8 255))
          (when (!= (+ 11 narrow) 10) (return 3))
          (return (+ 10 (* 2 (+ x y)))))
        (contract main (params) (returns u64) (uses) (bounds (stack 1024) (steps 2048)))
        (fn main ()
          (return (calc 7))))""")
    compile_program(vm, [source], image)
    run(image, status=38)
    code = image.read_bytes()[120:]
    for _, opcode, _ in ops:
        assert bytes.fromhex(f'48 {opcode} 45 10') in code
        assert bytes.fromhex(f'48 {opcode} 85') + struct.pack('<i', -168) in code
    # Force primitive stores across several growth boundaries. Relocations
    # and the final image must be independent of the initial buffer size.
    tiny = directory / 'grow.lisp'
    boot = BOOT.read_bytes()
    assert boot.count(b'(- 1048576 8)') == 1
    tiny.write_bytes(boot.replace(b'(- 1048576 8)', b'(- 128 8)'))
    grown = directory / 'grown'
    run(vm, tiny, source, '-o', grown)
    assert grown.read_bytes() == image.read_bytes()


def scalar_slots(vm, directory):
    source, image = directory / 'slots.blade', directory / 'slots'
    source.write_text("""(module Slots (export main) (import)
        (contract extend (params (n u64) (m u64) (v i8)) (returns i64) (bounds (stack 128) (steps 128)))
        (fn extend (n m v)
          (return (+ (i64 v) (+ n m))))
        (contract normalized (params (b bool)) (returns u64) (bounds (stack 128) (steps 128)))
        (fn normalized (b)
          (return (u64 b)))
        (contract main (params) (returns u64) (uses) (bounds (stack 1024) (steps 2048)))
        (fn main ()
          (let (mut count) (type u64 0))
          (for i 127 127 (return 1))
          (for i 127 128 (set! count (+ count 1)))
          (for i 2147483646 2147483647 (set! count (+ count 1)))
          (for i 2147483647 2147483648 (set! count (+ count 1)))
          (let (mut stop) (type u64 3))
          (for i 0 stop (set! stop 0) (set! count (+ count 1)))
          (when (!= count 6) (return 2))
          (let v (i8 255))
          (when (>= v 0) (return 3))
          (when (!= (extend count 37 v) 42) (return 4))
          (let (mut bytes) (type (array u8 1)))
          (set! (at bytes 0) 2)
          (let raw (at (view-as bool bytes) 0))
          (when (!= (normalized raw) 1) (return 5))
          (let fresh (i8 255))
          (return (u64 (extend count 37 fresh)))))""")
    compile_program(vm, [source], image)
    run(image, status=42)
    code = image.read_bytes()[149:]
    # Keep the signed-immediate boundaries, and snapshot every dynamic limit.
    assert bytes.fromhex('48 83 7d f0 7f') in code
    assert bytes.fromhex('48 3d 80 00 00 00') in code
    assert bytes.fromhex('48 3d ff ff ff 7f') in code
    assert bytes.fromhex('48 3d 00 00 00 80') not in code
    # A frame push and an immediate push both preserve the fresh value in RAX.
    assert bytes.fromhex('ff 75 f8 6a 25 50 e8') in code


def slice_slots(vm, directory):
    source, image = directory / 'slices.blade', directory / 'slices'
    program = """(module Slices (export main) (import)
        (struct Box (layout 24 8) (tag u64 0) (data (slice u8) 8))
        (struct Trio (layout 3 1) (first u8 0))
        (contract count (params (b Box)) (returns u64) (uses (read b)) (bounds (stack 128) (steps 128)))
        (fn count (b)
          (return (len b.data)))
        (contract main (params) (returns u64) (uses) (bounds (stack 2048) (steps 2048)))
        (fn main ()
          (let (mut words) (type (array u32 4)))
          (let bytes (view-as u8 words))
          (when (!= (len bytes) 16) (return 1))
          (let cut (window bytes 1 15))
          (let box (Box 0 cut))
          (when (!= (len box.data) 15) (return 2))
          (when (!= (count box) 15) (return 3))
          (let scaled (view-as u32 cut))
          (when (!= (len scaled) 3) (return 4))
          (when (!= (len (view-as Trio cut)) 5) (return 5))
          (when (== (len words) 4)
            (let tail (window cut 14 1))
            (set! (at tail 0) 42))
          (return (u64 (at bytes 15)))))"""
    source.write_text(program)
    compile_program(vm, [source], image)
    run(image, status=42)
    code = image.read_bytes()[149:]
    # Store the descriptor once, then load its count directly from the slot.
    assert bytes.fromhex('48 89 45 d0 48 89 55 d8 48 8b 45 d8') in code
    assert bytes.fromhex('48 8b 40 10') in code  # length through the parameter
    assert bytes.fromhex('48 c1 e8 02') in code  # divide by four, dropping the tail
    assert code.count(bytes.fromhex('48 f7 f1')) == 1  # only Trio needs DIV
    source.write_text(program.replace('window bytes 1 15', 'window bytes 2 15'))
    compile_program(vm, [source], image)
    run(image, status=255)


def shared_returns(vm, directory):
    source, image = directory / 'returns.blade', directory / 'returns'

    def check(body, status, suffix):
        source.write_text(f"""(module Returns (export main) (import)
            (contract choose (params (x u64)) (returns u64) (uses) (bounds (stack 256) (steps 1024)))
            (fn choose (x)
              {body})
            (contract main (params) (returns u64) (uses) (bounds (stack 512) (steps 8192)))
            (fn main ()
              (return (+ (choose 0) (choose 1) (choose 2)))))""")
        compile_program(vm, [source], image)
        assert image.read_bytes().endswith(bytes.fromhex(suffix))
        assert run(image, status=status) == b''

    # Both sites move twice. The inner jump reuses XOR and the outer
    # one must preserve 7 in RAX by landing directly on LEAVE.
    check("""(when (< x 2) (when (== x 0) (return 0)) (return 0))
             (return 7)""", 7, '31 c0 c9 c2 08 00 eb f8 31 c0 b0 07 eb f4')
    # An open conditional separates the first two epilogues. Do not
    # jump across it while the conditional could still shorten.
    check("""(when (== x 0) (return 42)) (when (== x 1) (return 7))
             (return 0)""", 49, '31 c0 b0 07 c9 c2 08 00 31 c0 eb f8')
    # A six-byte zero return plus sixty two-byte literals reaches -128.
    for n, suffix in [(60, 'eb 80'), (61, '31 c0 c9 c2 08 00')]:
        check('(when (== x 0) (return 0)) ' + '(let _ 0) ' * n + '(return 0)', 0, suffix)


def crossing_branches(vm, directory):
    source, image = directory / 'cross.blade', directory / 'cross'

    def check(body, fallback, status):
        source.write_text(f"""(module Cross (export main) (import)
            (contract choose (params (x u64)) (returns u64) (uses) (bounds (stack 256) (steps 8192)))
            (fn choose (x)
              {body} (return {fallback}))
            (contract main (params) (returns u64) (uses) (bounds (stack 512) (steps 32768)))
            (fn main ()
              (return (+ (choose 0) (choose 1) (choose 2)))))""")
        compile_program(vm, [source], image)
        assert run(image, status=status) == b''
        return image.read_bytes().rsplit(bytes.fromhex('55 48 89 e5 48 81 ec'), 1)[1][4:]

    # The first JE crosses the second JNE. Shortening JNE moves JE's
    # destination, not its source. An embedded address freezes both sites,
    # but a completed inner loop moves intact with the enclosing body.
    for padding, left, right in [
            ('(let _ 0)' * 59, '74 07', '75 7e'),
            ('(let _ 0)' * 60, '74 0b', '0f 85 80 00 00 00'),
            ('(let _ "fixed")', '0f 84 0b 00 00 00', '0f 85'),
            ('(for j 0 x (let _ j))', '74 07', '75 2a')]:
        body = f'(when (or (== x 0) (== x 1)) {padding} (return 5))'
        code = check(body, 1, 11)
        assert code.startswith(bytes.fromhex(f'48 83 7d 10 00 {left} 48 83 7d 10 01 {right}'))

    # The second zero return is exactly -128 bytes away after shortening.
    # One extra byte needs a new epilogue. A crossing OR must still take
    # the body on either match, not fall through to the nonzero fallback.
    for padding, edge in [('(let _ 0)' * 55 + '(let _ 256)', '74 80'),
                          ('(let _ 0)' * 58, '75 06 31 c0 c9 c2 08 00')]:
        body = f'(when (== x 0) (return 0)) {padding} (when (== x 1) (return 0))'
        assert bytes.fromhex('48 83 7d 10 01 ' + edge) in check(body, 1, 1)
    body = '(when (== x 0) (return 0)) (when (or (== x 1) (== x 3)) (return 0))'
    assert bytes.fromhex('74 07 48 83 7d 10 03 75 02 eb ea') in check(body, 1, 1)

    arm = '(when (== x 0) (return 0)) (when (== x 1) {})'
    plain = check(arm.format('(return 0)'), 1, 1)
    assert check(arm.format('(assert true) (return 0) (assert true)'), 1, 1) == plain

    # Each shortened exit moves the backedge but not the loop head.
    # Exercise both displacement widths for each loop form.
    for n, exit_op, back in [(54, '73 72', 'eb 84'), (55, '73 77', 'e9 7f ff ff ff')]:
        padding = '(let _ 0)' * n
        body = f'(let (mut i) (type u64 0)) (while (< i x) {padding} (set! i (+ i 1)))'
        for code in (check(body, 'i', 3), check(f'(for i 0 x {padding})', 'x', 3)):
            assert bytes.fromhex('48 8b 45 f8 48 3b 45') in code
            assert bytes.fromhex(exit_op) + bytes.fromhex('31 c0') * n + bytes.fromhex(
                '48 ff 45 f8 ' + back) in code


def string_buckets(vm, directory):
    # Equal lengths and identical endpoints force a shared literal bucket.
    # Check the emitted bytes, including escaped quotes, not just lengths.
    source, image = directory / 'strings.blade', directory / 'strings'
    for n in (7, 8, 9, 15, 16, 17, 127, 128, 129):
        strings = ['a' + c * (n-2) + 'z' for c in ('"', '\\', '\n')]
        order = [0, 1, 0, 2, 1, 2, 0]
        writes = []
        for i in order:
            text = strings[i].replace('\\', r'\\').replace('"', r'\"').replace('\n', r'\n')
            writes.append(f'(let _ (write 1 "{text}"))')
        source.write_text(f"""(module Strings (export main) (import)
            (contract main (params) (returns u64) (uses linux) (bounds (stack 512) (steps 4096)))
            (fn main ()
              {' '.join(writes)} (return 0)))""")
        compile_program(vm, [source], image)
        assert run(image) == ''.join(strings[i] for i in order).encode(), n


def escaped_literals(vm, directory):
    # The source spelling is too long for a short jump in every case.
    # Choose the jump by decoded length and share only identical payloads.
    source, image = directory / 'escaped.blade', directory / 'escaped'
    count = 0
    for n in (109, 110, 111, 112):
        for pos in (1, n // 2, n - 2):
            data = ('Z"\n\\' * (1 + n // 4))[:n]
            literals = [data[:pos] + ch + data[pos+1:] for ch in ('"', '\n', '\\')]
            # Repeat each pair before retiring its first member.
            order = (0, 1, 0, 1, 2, 1, 2)
            writes = []
            for i in order:
                text = literals[i].replace('\\', r'\\').replace('"', r'\"').replace('\n', r'\n')
                assert len(text) > 127
                writes.append(f'(let _ (write 1 "{text}"))')
            source.write_text(f"""(module Escaped (export main) (import)
                (contract main (params) (returns u64) (uses linux) (bounds (stack 512) (steps 4096)))
                (fn main ()
                  {' '.join(writes)} (return 0)))""")
            compile_program(vm, [source], image)
            code = image.read_bytes()
            assert run(image) == ''.join(literals[i] for i in order).encode()
            skip = n + 17
            jump = struct.pack('<Bb', 0xeb, skip) if skip < 128 else struct.pack('<Bi', 0xe9, skip)
            for text in literals:
                payload = text.encode() + b'\0'
                assert code.count(payload) == 1
                start = code.index(payload)
                assert code[:start].endswith(jump + struct.pack('<QQ', 0x400000 + start, n))
                count += 1
    assert count == 36
    print(f'boot_escaped_descriptors={count}')


def literal_boundaries(vm, directory):
    source, image = directory / 'pages.blade', directory / 'pages'
    lengths = set()

    def check(n):
        text = ('0123456789abcdef' * (1 + n // 16))[:n]
        source.write_text(f"""(module Pages (export main) (import)
            (contract main (params) (returns u64) (uses linux) (bounds (stack 512) (steps 4096)))
            (fn main ()
              (let _ (write 1 "{text}")) (return 0)))""")
        compile_program(vm, [source], image)
        code = image.read_bytes()
        payload = text.encode()
        pos = code.index(payload)
        assert code[pos + n] == 0 and run(image) == payload
        assert struct.unpack_from('<QQ', code, pos - 16) == (0x400000 + pos, n)
        # The jump must skip the descriptor, literal and trailing NUL.
        skip = 16 + n + 1
        jump = struct.pack('<Bb', 0xeb, skip) if skip < 128 else struct.pack('<Bi', 0xe9, skip)
        assert code[:pos - 16].endswith(jump), (n, pos)
        lengths.add(n)
        return len(code), pos + n

    # First cross the short-jump limit. Calibrate the long form using
    # this build, then put the ELF end and the literal end independently
    # on either side of page and length-field boundaries.
    for n in (109, 110, 111):
        check(n)
    sizes = check(112)
    for field, size in enumerate(sizes):
        for edge in (4096, 8192, 16384, 65536):
            for target in (edge - 1, edge, edge + 1):
                assert check(target - size + 112)[field] == target
    assert len(lengths) == 28
    print(f'boot_literal_edges={len(lengths)}')


def descriptor_splits(vm, directory):
    # Vary the first literal to slide the second pointer and length across
    # a page. Check both jump encodings next to the moving descriptor.
    source, image = directory / 'split.blade', directory / 'split'
    cases = 0
    for size in (110, 111):
        suffix = 'B' + 'c' * (size - 2) + 'D'

        def check(n):
            prefix = 'q' * n
            source.write_text(f"""(module Split (export main) (import)
                (contract main (params) (returns u64) (uses linux) (bounds (stack 512) (steps 4096)))
                (fn main ()
                  (let _ (write 1 "{prefix}")) (let _ (write 1 "{suffix}"))
                  (return 0)))""")
            compile_program(vm, [source], image)
            code = image.read_bytes()
            pos = code.index(suffix.encode())
            assert struct.unpack_from('<QQ', code, pos - 16) == (0x400000 + pos, size)
            assert code[pos + size] == 0 and run(image) == (prefix + suffix).encode()
            jump = struct.pack('<Bb', 0xeb, 127) if size == 110 else struct.pack('<Bi', 0xe9, 128)
            assert code[:pos - 16].endswith(jump), (n, size)
            return pos - 16

        fixed = check(512) - 512
        for edge in (4096, 16384, 65536):
            for split in range(17):
                assert check(edge - fixed - split) == edge - split
                cases += 1
    assert cases == 102
    print(f'boot_descriptor_splits={cases}')


def primitive_names(vm, directory):
    # read-s1 interns these names before Blade sees them. They must still
    # bind as ordinary Blade functions, independent of Lisp's arities.
    names = ('car cdr cons vector vector-ref length make-bytes bytes-ref '
             'bytes-slice vector-len read-all-from-bytes bytes-len symbol-slot '
             'assq gc read-s1').split()
    source, image = directory / 'names.blade', directory / 'names'

    def compile_with(labels):
        functions, checks = [], []
        for i, name in enumerate(labels, 1):
            functions.append(f'(contract {name} (params (x u64)) (returns u64) '
                             f'(bounds (stack 64) (steps 64))) (fn {name} (x) '
                             f'(return (+ x {i})))')
            checks.append(f'(when (!= ({name} {i}) {2*i}) (return {i}))')
        source.write_text(f"""(module Names (export main) (import)
            {' '.join(functions)}
            (contract main (params) (returns u64) (uses) (bounds (stack 512) (steps 4096)))
            (fn main ()
              {' '.join(checks)} (return 42)))""")
        compile_program(vm, [source], image)
        assert run(image, status=42) == b''
        return image.read_bytes()

    assert compile_with(names) == compile_with(f'helper{i}' for i in range(len(names)))


def wide_literals(vm, directory):
    # read-s1 changes representation at 16 characters. Check each byte
    # independently when the decimal and hex spellings cross that edge.
    source, image = directory / 'wide.blade', directory / 'wide'
    header = """(module Wide (export main) (import)
        (contract main (params) (returns u64) (uses) (bounds (stack 512) (steps 8192)))
        (fn main ()"""
    for n in (2**32 + 1, 10**15 - 1, 10**15, 2**52 - 1, 2**52,
              2**63 - 1, 2**63 + 1, 2**64 - 1):
        tests = ''.join(f'(when (!= (& (>> v {i}) 255) {(n >> i) & 255}) (return 1))'
                        for i in range(0, 64, 8))
        images = []
        for literal in (str(n), hex(n)):
            source.write_text(f'{header} (let v (type u64 {literal})) {tests} (return 42)))')
            compile_program(vm, [source], image)
            assert run(image, status=42) == b''
            images.append(image.read_bytes())
            assert b'\x48\xb8' + struct.pack('<Q', n) in images[-1]
        assert images[0] == images[1]
    image.unlink()
    for literal in (str(2**64), hex(2**64)):
        source.write_text(f'{header} (return {literal})))')
        p = checked(vm, BOOT, source, '-o', image, status=1, error=b'u64 literal overflow\n')
        assert p.stdout == b'' and not image.exists()


def rejected_forms(vm, directory):
    source, image = directory / 'body.blade', directory / 'body'

    def reject(reason, declarations='', body=''):
        source.write_text(f"""(module Body (export main) (import)
            {declarations}
            (contract main (params) (returns u64) (uses))
            (fn main () {body} (return 0)))""")
        checked(vm, BOOT, source, '-o', image, status=1, error=reason + b'\n')
        assert not image.exists()

    for header in ('(axiom)', '(axiom proof)', '(const n u64 0) (axiom late true)'):
        reject(b'expected ABI axiom', declarations=header)
    for body in ('(spec (ensures true))', '(proof (show true))',
                 '(let (mut n) (type u64 0)) (let _ (ref-window (ref n)))'):
        reject(b'unknown declaration', body=body)


def main(directory):
    vm = build(directory)
    read_exe(vm)
    cases = {name: [PROGRAMS / f'{name}.blade'] for name in
             ('hello', 'echo', 'fib', 'quicksort', 'sha256', 'mini', 'features', 'front')}
    cases['quicksort'].append(PROGRAMS / 'sort.blade')
    cases['front'].extend(FRONTEND)
    images, times = {}, []
    for name, sources in cases.items():
        images[name] = directory / name
        for _ in range(5):
            times.append(compile_program(vm, sources, images[name]))
        # Erase separately, concatenate all modules and exercise OUT-first CLI.
        erased = directory / f'{name}.stripped'
        erased.write_text('\n'.join(strip(form) for p in sources for form in forms(p.read_bytes())))
        alternate = directory / f'{name}.elf'
        run(vm, BOOT, alternate, erased)
        assert alternate.read_bytes() == images[name].read_bytes()
    native(images, directory)
    mini_images(images['mini'], directory)
    guards(vm, directory)
    shared_guards(vm, directory)
    shared_returns(vm, directory)
    crossing_branches(vm, directory)
    string_buckets(vm, directory)
    escaped_literals(vm, directory)
    literal_boundaries(vm, directory)
    descriptor_splits(vm, directory)
    primitive_names(vm, directory)
    wide_literals(vm, directory)
    rejected_forms(vm, directory)
    frame_tests(vm, directory)
    frame_arithmetic(vm, directory)
    scalar_slots(vm, directory)
    slice_slots(vm, directory)
    windows = directory / 'windows.blade'
    windows.write_text(WINDOW_SOURCE)
    compile_program(vm, [windows], directory / 'windows-boot')
    window_guards(directory / 'windows-boot')
    check_windows(directory / 'windows-boot')
    cold = []
    for i in range(9):
        path = directory / f'cold-{i}'
        dest = path / 'hello'
        start = perf_counter_ns()
        fresh = build(path)
        run(fresh, BOOT, *cases['hello'], '-o', dest)
        assert run(dest) == b'Hello, Blade!\n'
        cold.append(perf_counter_ns()-start)
    print(f'boot_lisp_loc={len(BOOT.read_bytes().splitlines())}')
    print(f'programs_compiled_and_passed={len(cases)} erasure_identical=1')
    print(f'compile_ms_on_lisp0={median(times)/1e6:.6f}')
    print(f'cold_chain_hex0_to_native_ms={median(cold)/1e6:.6f}')


if __name__ == '__main__':
    with workspace() as tmp:
        main(tmp)
