"""Build with native hex0, test native ELF output, compare two 200-op sources."""

from pathlib import Path
import re
from statistics import median
from struct import pack
import subprocess
from tempfile import TemporaryDirectory
from time import perf_counter_ns


ROOT = Path(__file__).resolve().parents[1]
SEED = ROOT / 'seed/hex0.hex'
ASM = ROOT / 'seed/asm0.hex'
PROGRAM = ROOT / 'test/fixtures/fib.asm'
REGS = 'rax rcx rdx rbx rsp rbp rsi rdi r8 r9 r10 r11 r12 r13 r14 r15'.split()


def run(exe, data, status=0, error=b''):
    p = subprocess.run([exe], input=data, capture_output=True, timeout=5)
    if (p.returncode, p.stderr) != (status, error):
        raise AssertionError((exe, data[:80], p.returncode, p.stderr))
    return p.stdout


def write_exe(path, image):
    path.write_bytes(image)
    path.chmod(0o700)
    return path


def key(name):
    value = 0
    for ch in name:
        value = value * 39 + 'abcdefghijklmnopqrstuvwxyz0123456789'.index(ch) + 1
    return value


def annotated(source):
    image, labels, targets = bytearray(), {}, []
    instructions = {}
    verbs = bytearray()
    width = 1
    indirect = {'call r8': '41ffd0', 'call r9': '41ffd1', 'call r11': '41ffd3',
                'call r13': '41ffd5', 'call r10': '41ffd2'}
    for line in source.decode('ascii').splitlines():
        digits, _, comment = line.partition('#')
        if not digits.strip():
            continue
        op = bytes.fromhex(digits)
        offset, *words = comment.split()
        assert int(offset, 16) == len(image), line
        if words[0].endswith(':'):
            name = words.pop(0)[:-1]
            assert name not in labels
            labels[name] = len(image)
        image.extend(op)
        text = ' '.join(words)
        instructions[text] = op
        if text in indirect:
            assert op.hex() == indirect[text], line
        elif words[0].startswith('j') or words[0] == 'call':
            rel = op[-1:] if len(op) == 2 else op[-4:]
            targets.append((words[1], len(image), rel))
        elif '[rip+' in comment:
            targets.append((words[-1][5:-1], len(image), op[-4:]))
        elif words[0].startswith('"'):
            name = words[0].strip('"')
            assert name.isalpha() and name.islower() and 1 <= len(name) <= 7
            value = key(name)
            while value >= 1 << (width * 8):
                verbs.append(0)
                width += 1
            assert 1 <= width <= 5 and value & 255 > 1
            assert op == value.to_bytes(width, 'little') + bytes([int(words[1], 0)])
            verbs.extend(op)
    for name, pc, rel in targets:
        assert labels[name] == pc + int.from_bytes(rel, 'little', signed=True), name
    # Check every indirect branch above and the five entry points it uses.
    assert indirect.keys() <= instructions.keys()
    target = pack('<I', 0x400000 + labels['token'])
    assert instructions['mov r8d, BASE+token-start'] == bytes.fromhex('41b8') + target
    for reg, base, opcode, name, anchor in [('r13d', 'r8', '458d68', 'peek', 'token'),
                                            ('r11d', 'r13', '458d5d', 'number', 'peek'),
                                            ('r10d', 'r8', '458d50', 'encode', 'token'),
                                            ('r9d', 'r11', '458d4b', 'reg', 'number'),
                                            ('ebx', 'r9', '418d59', 'verbs', 'reg')]:
        delta = labels[name] - labels[anchor]
        assert instructions[f'lea {reg}, [{base}{delta:+}]'] == bytes.fromhex(opcode) + pack('b', delta)
    delta = labels['registers'] + 32 - labels['reg']
    lookup = instructions[f'movzx edx, word ptr [r9+rcx*2{delta:+}]']
    assert lookup == bytes.fromhex('410fb75449') + pack('b', delta)
    assert image[labels['registers']:labels['verbs']] == b''.join(pack('<H', key(r)) for r in REGS)
    assert image[labels['verbs']:] == verbs + bytes([1])
    return bytes(image)


def build(directory):
    source = SEED.read_bytes()
    seed = bytes.fromhex(' '.join(s.partition('#')[0] for s in source.decode().splitlines()))
    hex0 = write_exe(directory / 'hex0', seed)
    assert run(hex0, source) == seed
    source = ASM.read_bytes()
    image = run(hex0, source)
    assert image == annotated(source)
    print(f'asm0_binary_bytes={len(image)} total_seed_bytes={len(seed) + len(image)}')
    print(f'asm0_source_lines={len(source.splitlines())}')
    verbs = source.decode().split(' verbs:')[1]
    names = re.findall(r'"(\w+)"\s+0x', verbs)
    assert len(names) == len(set(names)) == 42
    print(f'ops_supported_count={len(set(names) - {"db", "dd", "dq"})}')
    return write_exe(directory / 'asm0', image)


def elf(code):
    size = 120 + len(code)
    header = pack('<16sHHIQQQI6H', bytes.fromhex('7f454c46020101'), 2, 62, 1,
                  0x400078, 64, 0, 0, 64, 56, 1, 0, 0, 0)
    load = pack('<II6Q', 1, 5, 0, 0x400000, 0x400000, size, size, 4096)
    return header + load + code


def encodings(asm):
    # Exhaustive register pairs, including the three REX extension bits.
    source, code = [], bytearray()
    for i, dst in enumerate(REGS):
        for name, opcode in [('push', 80), ('pop', 88)]:
            source.append(f'{name} {dst}')
            if i >= 8:
                code.append(0x41)
            code.append(opcode + i % 8)
        for j, src in enumerate(REGS):
            for name, op in [('mov', 0x89), ('movb', 0x88), ('cmp', 0x39),
                             ('xor', 0x31), ('add', 1), ('sub', 0x29),
                             ('and', 0x21), ('or', 9)]:
                source.append(f'{name} {dst},{src}')
                rex = (0x40 if name == 'movb' else 0x48) | (j >> 3) * 4 | (i >> 3)
                code.extend([rex, op, 0xc0 | (j % 8) * 8 | i % 8])
    assert run(asm, ' '.join(source).encode()) == elf(code)
    examples = {
        'test rax,-1 test r10,1': '48a9ffffffff49f7c201000000',
        'test r15,r9 test [r12-8],r10': '4d85cf4d855424f8',
        'imul r8,r10 cqo idiv rcx': '4d0fafc2489948f7f9',
        'inc r13 dec rbx not r9 neg rsi': '49ffc548ffcb49f7d148f7de',
        'sar r11,1 sar rdx,0 sar r8,63': '49d1fb48c1fa0049c1f83f',
        'mov r8,[r12+128]': '4d8b842480000000',
        'mov [rbp-128],r9': '4c894d80',
        'movb r15,[r13]': '4d0fb67d00',
        'movb [rsp-129],rsi': '4088b4247fffffff',
        'sub r10,[r11+127]': '4d2b537f',
        'xor [rax],r15': '4c317800',
        'shl r14,0 shr r10,63': '49c1e60049c1ea3f',
        'mov r8,0xffffffff': '41b8ffffffff',
        'mov rdi,-2147483648': '48c7c700000080',
        'mov r15,0x100000000': '49bf0000000001000000',
        'cmp rax,-128 add rbx,128': '4883f8804881c380000000',
        ':a jmp A :A lea r9,a': 'e9000000004c8d0df4ffffff',
        'db 255 dd 0x1234abcd dq -9223372036854775808': 'ffcdab34120000000000000080',
        'dq 18446744073709551615': 'ffffffffffffffff',
        '" # " db 34 # discarded': '20232022',
    }
    for text, digits in examples.items():
        assert run(asm, text.encode()) == elf(bytes.fromhex(digits)), text
    for op, condition in zip('jo jb jae je jne jbe ja js jns jl jge jle jg'.split(),
                             [0, 2, 3, 4, 5, 6, 7, 8, 9, 12, 13, 14, 15]):
        assert run(asm, f'{op} .L :.L ret'.encode()) == elf(bytes([15, 128 + condition, 0, 0, 0, 0, 195]))


def boundaries(asm):
    # Equal low bytes or words are not equal keys. Case folding is only for probing symbols.
    assert key('jx') == key('db') + 256
    assert key('avh9') == key('ret') + 65536
    assert key('avea') == key('rax') + 65536
    for source in [b'jx 1', b'avh9', b'push avea', b'push rAx', b'push raX', b'push R15',
                   b'rEt', b'reT', b'ret_', b'ret.', b'sysCall', b'syscall0']:
        assert run(asm, source, 1) == b'', source
    for source in [b'', b'#', b'mov rax', b'mov r16,rax', b'push ra', b'push rax0',
                   b'push r8z', b'push R8', b'push r08', b'Mov rax,1', b'ret0', b'syscalL',
                   b'db -1', b'dd -1', b'test rax,2147483648', b'test rax,-2147483649', b'test rbx',
                   b'inc r16', b'dec', b'neg 1', b'not [rsp]', b'jo missing', b'js', b'jns',
                   b'imul rax', b'imul rdx,4', b'idiv', b'sar rax,64', b'sar rcx,-1',
                   b'mul', b'mov rax,1x', b'add rax,2147483648', b'and rax,-2147483649',
                   b'shl rax,64', b'shr rax,-1', b'dq 0x', b'db 256', b'dd 4294967296',
                   b'dq -9223372036854775809', b'dq 18446744073709551616', b'movb rax,1',
                   b':a ret :a', b'jmp missing', b'lea rax,undef', b'call', b'"abc',
                   b'mov rax,[rax', b'mov rax,[rax+2147483648]', b'mov [rsp], [rsp]',
                   b'ret\0ret', b'ret' + b' ' * (2**20 - 2)]:
        assert run(asm, source, 1) == b'', source[:80]
    assert run(asm, b'ret' + b' ' * (2**20 - 3)) == elf(b'\xc3')
    # Dense output and a final speculatively stored qword at the input limit.
    count = (2**20 - 6) // 5
    assert run(asm, b'dq-1 ' * count + b'db 123') == elf(b'\xff' * (8 * count) + b'{')
    names = b''.join(f':l{i} '.encode() for i in range(65536)) + b'ret'
    assert run(asm, names) == elf(b'\xc3')
    assert run(asm, names + b' :many', 1) == b''
    with open('/dev/null', 'wb') as bad_input, open('/dev/full', 'wb') as bad_output:
        assert subprocess.run([asm], stdin=bad_input, timeout=5).returncode == 1
        assert subprocess.run([asm], input=b'ret', stdout=bad_output, timeout=5).returncode == 1


def signed_arithmetic(asm):
    # Exercise the Lisp arithmetic and tag tests, including signed overflow.
    source = b"""
        mov rax,-37 cqo mov r9,5 idiv r9
        cmp rax,-7 jne fail cmp rdx,-2 jne fail
        test rax,rax jns fail sar rax,1 neg rax
        imul rax,r9 jo fail cmp rax,20 jne fail
        inc rax test rax,1 je fail dec rax not rax
        test rax,rax js negative
        :fail mov rdi,1 jmp exit
        :negative not rax test rax,rax jns positive jmp fail
        :positive mov rax,0x4000000000000000 imul rax,r9 jo overflow jmp fail
        :overflow xor rdi,rdi
        :exit mov rax,60 syscall
    """
    program = write_exe(asm.parent / 'signed', run(asm, source))
    assert run(program, b'') == b''


def fibonacci(asm):
    source = PROGRAM.read_bytes()
    count = sum(line[:1].islower() for line in source.splitlines())
    assert count == 200
    image = run(asm, source)
    assert image == elf(image[120:])
    prog = write_exe(asm.parent / 'fib', image)
    a, b = 0, 1
    for n in range(94):
        for text in (str(n), hex(n) + '\n', hex(n).upper() + '\n'):
            assert run(prog, text.encode()) == f'fib({n}) = {a} ({a:#x})\n'.encode()
        a, b = b, a + b
    for arg in (b'', b'\n', b'94', b'-1', b'0x', b'0x5E', b'0x/', b'0x0x1', b'123foo'):
        assert run(prog, arg, 2, b'expected 0..93\n') == b''
    print(f'test_prog_instructions={count} test_prog_elf_bytes={len(image)}')
    return image[120:]


def benchmark(asm, body):
    # Distinct symbols for each copy. Include process startup and pipe I/O.
    text = PROGRAM.read_text()
    names = re.findall(r'^:(\w+)', text, re.M)
    pattern = re.compile(r'(?<=[ :])(' + '|'.join(names) + r')(?=\s)')
    source = ''.join(pattern.sub(lambda m: m[0] + str(i), text) for i in range(256)).encode()
    expected = elf(body * 256)
    times = []
    for _ in range(31):
        start = perf_counter_ns()
        output = run(asm, source)
        times.append(perf_counter_ns() - start)
        assert output == expected
    rate = len(source) * 1e9 / 1024 / median(times)
    print(f'assemble_throughput_kb_s={rate:.3f} (KiB/s, {len(source)} bytes, median of 31)')


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Run without -O to enable assertions')
    with TemporaryDirectory() as tmp:
        assembler = build(Path(tmp))
        encodings(assembler)
        boundaries(assembler)
        signed_arithmetic(assembler)
        benchmark(assembler, fibonacci(assembler))
