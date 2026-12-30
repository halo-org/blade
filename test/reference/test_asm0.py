"""Build with native hex0, test native ELF output, compare two 200-op sources."""

import re
from struct import pack

from native_cli import ROOT, median_ns, elf, workspace
from test_hex0 import annotations, build_hex0, io_errors, run, write_exe


ASM = ROOT / 'bootstrap/assembler/asm0.hex'
PROGRAM = ROOT / 'test/fixtures/fib.asm'
REGS = 'rax rcx rdx rbx rsp rbp rsi rdi r8 r9 r10 r11 r12 r13 r14 r15'.split()


def key(name):
    value = 0
    for ch in name:
        value = value * 39 + 'abcdefghijklmnopqrstuvwxyz0123456789'.index(ch) + 1
    return value


def annotated(source):
    image, labels, entries = annotations(source.decode('ascii').splitlines())
    instructions = {}
    verbs = bytearray()
    width = 1
    indirect = {'call r8': '41ffd0', 'call r9': '41ffd1', 'call r11': '41ffd3',
                'call r13': '41ffd5', 'call r10': '41ffd2'}
    for op, words, pc in entries:
        text = ' '.join(words)
        instructions[text] = op
        if text in indirect:
            assert op.hex() == indirect[text], text
        elif words[0].startswith('j') or words[0] == 'call':
            rel = op[-1:] if len(op) == 2 else op[-4:]
            assert labels[words[1]] == pc + int.from_bytes(rel, 'little', signed=True), text
        elif '[rip+' in text:
            assert labels[words[-1][5:-1]] == pc + int.from_bytes(op[-4:], 'little', signed=True), text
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
    return image


def build(directory):
    hex0 = build_hex0(directory)
    source = ASM.read_bytes()
    image = run(hex0, source)
    assert image == annotated(source)
    print(f'asm0_binary_bytes={len(image)} total_seed_bytes={hex0.stat().st_size + len(image)}')
    print(f'asm0_source_lines={len(source.splitlines())}')
    verbs = source.decode().split(' verbs:')[1]
    names = re.findall(r'"(\w+)"\s+0x', verbs)
    assert len(names) == len(set(names)) == 42
    print(f'ops_supported_count={len(set(names) - {"db", "dd", "dq"})}')
    return write_exe(directory / 'asm0', image)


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
                             [0, 2, 3, 4, 5, 6, 7, 8, 9, 12, 13, 14, 15], strict=True):
        assert run(asm, f'{op} .L :.L ret'.encode()) == elf(bytes([15, 128 + condition, 0, 0, 0, 0, 195]))


def addressing(asm):
    # Check the complete base/register matrix without binutils. The SIB for
    # RSP/R12 has scale 1, no index and the same low bits as the base.
    source, code = [], bytearray()
    for i, base in enumerate(REGS):
        for j, reg in enumerate(REGS):
            for offset in (-2**31, -129, -128, -1, 0, 1, 127, 128, 2**31 - 1):
                short = -128 <= offset <= 127
                disp = pack('b' if short else '<i', offset)
                mem = f'[{base}{offset:+}]'
                modrm = (0x40 if short else 0x80) | ((j & 7) << 3) | (i & 7)
                sib = b'\x24' if i & 7 == 4 else b''
                rex = 0x48 | (4 if j >= 8 else 0) | (1 if i >= 8 else 0)
                # Opcodes for the store and load directions. Unlike the
                # ALU instructions, TEST has no direction bit.
                for name, store, load in [('mov', 0x89, 0x8b), ('movb', 0x88, 0x0fb6),
                                          ('add', 0x01, 0x03), ('or', 0x09, 0x0b),
                                          ('and', 0x21, 0x23), ('sub', 0x29, 0x2b),
                                          ('xor', 0x31, 0x33), ('cmp', 0x39, 0x3b),
                                          ('test', 0x85, 0x85)]:
                    suffix = bytes([modrm]) + sib + disp
                    source.append(f'{name} {reg},{mem}')
                    code.extend(bytes([rex]) + load.to_bytes(1 + (load > 255), 'big') + suffix)
                    source.append(f'{name} {mem},{reg}')
                    code.extend(bytes([rex - 8 if name == 'movb' else rex, store]) + suffix)
    assert run(asm, '\n'.join(source).encode()) == elf(code)
    print(f'asm0_memory_encodings={len(source)}')


def immediate_forms(asm):
    source, code = [], bytearray()
    for i, reg in enumerate(REGS):
        rex, low = 0x48 + (i >> 3), i & 7
        for op, group in [('shl', 4), ('shr', 5), ('sar', 7)]:
            for count in range(64):
                source.append(f'{op} {reg},{count}')
                implicit = op == 'sar' and count == 1
                code.extend([rex, 0xd1 if implicit else 0xc1, 0xc0 | group << 3 | low])
                if not implicit:
                    code.append(count)
        # Group-1 arithmetic always uses the ModRM form, even for RAX.
        for op, group in [('add', 0), ('or', 1), ('and', 4), ('sub', 5), ('xor', 6), ('cmp', 7)]:
            for value in (-2**31, -129, -128, -1, 0, 1, 127, 128, 2**31 - 1):
                source.append(f'{op} {reg},{value}')
                short = -128 <= value <= 127
                code.extend([rex, 0x83 if short else 0x81, 0xc0 | group << 3 | low])
                code.extend(pack('b' if short else '<i', value))
    assert run(asm, ' '.join(source).encode()) == elf(code)
    print(f'asm0_immediate_encodings={len(source)}')


def unary_and_product(asm):
    source, code = [], bytearray()
    # In the unary groups the ModRM reg field selects the operation.
    # In the binary forms that same field extends through REX.R instead.
    for i, reg in enumerate(REGS):
        rex = 0x48 | (i >> 3)
        for name, opcode, group in [('inc', 0xff, 0), ('dec', 0xff, 1),
                                    ('not', 0xf7, 2), ('neg', 0xf7, 3), ('idiv', 0xf7, 7)]:
            source.append(f'{name} {reg}')
            code.extend([rex, opcode, 0xc0 | (group << 3) | (i & 7)])
        for j, other in enumerate(REGS):
            source.append(f'test {reg},{other}')
            code.extend([rex | ((j >> 3) << 2), 0x85, 0xc0 | (j & 7) << 3 | (i & 7)])
            source.append(f'imul {other},{reg}')
            code.extend([rex | ((j >> 3) << 2), 0x0f, 0xaf, 0xc0 | (j & 7) << 3 | (i & 7)])
        for value in (-2**31, -65536, -129, -128, -1, 0, 1, 127, 128, 65536, 2**31 - 1):
            source.append(f'test {reg},{value:#x}')
            if i == 0:
                code.extend([rex, 0xa9])
            else:
                code.extend([rex, 0xf7, 0xc0 | (i & 7)])
            code.extend(pack('<i', value))
    assert len(source) == 768
    assert run(asm, '\n'.join(source).encode()) == elf(code)
    print(f'asm0_unary_test_product={len(source)}')


def relative_fields(asm):
    # Derive the PC for each displacement directly from its instruction
    # length. No forward-reference map or external assembler is involved.
    forms = [('jmp', b'\xe9'), ('call', b'\xe8')]
    for op, condition in zip('jo jb jae je jne jbe ja js jns jl jge jle jg'.split(),
                             (0, 2, 3, 4, 5, 6, 7, 8, 9, 12, 13, 14, 15), strict=True):
        forms.append((op, bytes([0x0f, 0x80 + condition])))
    for i, reg in enumerate(REGS):
        forms.append((f'lea {reg},', bytes([0x48 | (i >> 3) << 2, 0x8d, 5 | (i & 7) << 3])))
    count = 0
    for gap in (0, 1, 117, 118, 119, 120, 121, 122, 126, 127, 128, 129, 255, 256, 257,
                32767, 32768, 65535, 65536):
        # A single data region is shared by all references, so a wide
        # displacement does not require a large source for every opcode.
        size = sum(len(prefix) + 4 for _, prefix in forms)
        source, code = [':left'], bytearray()
        for name, prefix in forms:
            source.append(f'{name} right')
            code.extend(prefix)
            code.extend(pack('<i', size + gap - len(code) - 4))
        if gap:
            source.append('"' + 'X' * gap + '"')
            code.extend(b'X' * gap)
        source.append(':right')
        for name, prefix in reversed(forms):
            source.append(f'{name} left')
            code.extend(prefix)
            code.extend(pack('<i', -len(code) - 4))
        text = '\n'.join(source).encode()
        assert run(asm, text) == elf(code), gap
        for bad in (text.replace(b':right', b':RIGHT'), text + b' :left'):
            assert run(asm, bad, 1) == b'', gap
        count += 2 * len(forms)
    assert count == 1178
    print(f'asm0_relative_fields={count}')


def aligned_fields(asm):
    # The four-byte references, SIB displacement and eight-byte immediate
    # must survive every split across a page, including before the first
    # byte and after the last. The final call targets the start of the pad.
    block = (b'lea r15,tail jne tail mov r10,[r12-129] '
             b'mov r11,0x80ff007f01020304 :tail call head ret')
    encoded = bytes.fromhex('4c8d3d 18000000 0f85 12000000 4d8b9424 7fffffff '
                            '49bb 040302017f00ff80 e8')
    assert len(encoded) == 32
    count = 0
    for edge in (4096, 16384, 65536):
        for offset, width in ((3, 4), (9, 4), (17, 4), (23, 8), (32, 4)):
            for split in range(width + 1):
                pad = b'A' * (edge - len(elf(b'')) - offset - split)
                source = b':head "' + pad + b'" ' + block
                code = pad + encoded + pack('<i', -len(pad) - 36) + b'\xc3'
                assert run(asm, source) == elf(code), (edge, offset, split)
                count += 1
    assert count == 87
    print(f'asm0_aligned_fields={count}')


def wide_moves(asm):
    # A 32-bit destination clears the upper half. A sign-extended imm32
    # and an exact 64-bit literal require different opcodes. Compare both
    # spellings of each negative value with the same unsigned bit pattern.
    source, code = [], bytearray()
    values = {0, 1, -1}
    for bit in (7, 8, 15, 16, 23, 24, 31, 32, 47, 48, 55, 56, 63):
        for delta in (-1, 0, 1):
            values.add((1 << bit) + delta)
            values.add(max(-(1 << 63), -(1 << bit) + delta))
    for i, reg in enumerate(REGS):
        for value in sorted(values):
            word = value % 2**64
            if word < 2**32:
                prefix = b'\x41' if i >= 8 else b''
                insn = prefix + bytes([0xb8 + i % 8]) + pack('<I', word)
            elif word >= 2**64 - 2**31:
                insn = bytes([0x48 + i // 8, 0xc7, 0xc0 + i % 8]) + pack('<i', word - 2**64)
            else:
                insn = bytes([0x48 + i // 8, 0xb8 + i % 8]) + pack('<Q', word)
            for literal in dict.fromkeys((str(value), hex(value), hex(word))):
                source.append(f'mov {reg},{literal}')
                code.extend(insn)
    assert run(asm, '\n'.join(source).encode()) == elf(code)
    print(f'asm0_wide_moves={len(source)}')


def data_fields(asm):
    # Walk each byte position separately. A fixed nonzero background
    # exposes accidental truncation, missing stores and byte reversal.
    lines, expected = [], bytearray()
    for op, width in (('db', 1), ('dd', 4), ('dq', 8)):
        for offset in range(width):
            block = bytearray(range(0xa0, 0xa0 + width))
            for byte in range(256):
                block[offset] = byte
                value = int.from_bytes(block, 'little')
                for literal in (str(value), hex(value)):
                    lines.append(f'{op} {literal}')
                    expected.extend(block)
                if width == 8 and block[-1] >= 128:
                    lines.append(f'{op} {value - 2**64}')
                    expected.extend(block)
    assert len(lines) == 8576
    data = b'\n'.join(line.encode() for line in lines)
    assert run(asm, data) == elf(expected)
    # Late invalid fields must not publish the valid prefix.
    for op, limit in (('db', 256), ('dd', 2**32), ('dq', 2**64)):
        for delta in (0, 1, 127, 255):
            for literal in (str(limit + delta), hex(limit + delta)):
                assert run(asm, data + f'\n{op} {literal}'.encode(), 1) == b''
    print(f'asm0_data_fields={len(lines)}')


def fixups(asm):
    # Interleave patch chains, including names with identical folded keys.
    # Labels are resolved in reverse order; only the end PC sets rel32.
    names = ['loop', 'Loop', 'LOOP', '.loop', '_loop', 'loop0', 'loop00']
    source, code, holes, labels = [':start'], bytearray(), [], {'start': 0}
    for i in range(4096):
        label = names[i % len(names)]
        op, prefix = [('jmp', b'\xe9'), ('call', b'\xe8'), ('je', b'\x0f\x84'),
                      ('lea r15,', b'\x4c\x8d\x3d')][i % 4]
        source.append(f'{op} {label}')
        code.extend(prefix)
        holes.append((len(code), label))
        code.extend(bytes(4))
    for label in reversed(names):
        labels[label] = len(code)
        source.append(f':{label} lea r8,start')
        code.extend(b'\x4c\x8d\x05')
        code.extend(pack('<i', -len(code) - 4))
    for pos, name in holes:
        code[pos:pos+4] = pack('<i', labels[name] - pos - 4)
    data = '\n'.join(source).encode()
    assert run(asm, data) == elf(code)
    # An unresolved final chain or late duplicate must discard all output.
    for suffix in (b' call absent', b' :Loop'):
        assert run(asm, data + suffix, 1) == b''
    print(f'asm0_forward_fixups={len(holes)}')


def mixed_fixups(asm):
    # Two forward users straddle a variable-length store. A backward jump
    # crosses all prior records, so a wrong local length also changes its PC.
    source, code = [':origin'], bytearray()
    count = 0
    for i, reg in enumerate(REGS):
        for j, base in enumerate(REGS):
            for disp in (-0x7fffff80, -129, -128, 127, 128, 0x7fffff7f):
                name = f'end{count}'
                source.extend((f'call {name}', f'movb [{base}{disp:+#x}],{reg}',
                               f'lea {reg},{name}', f':{name} jne origin'))
                short = -128 <= disp <= 127
                rex = 0x40 | (i >> 3) << 2 | (j >> 3)
                mode = (0x40 if short else 0x80) | (i & 7) << 3 | (j & 7)
                sib = b'\x24' if (j & 7) == 4 else b''
                store = bytes([rex, 0x88, mode]) + sib + pack('b' if short else '<i', disp)
                code.extend(b'\xe8' + pack('<i', len(store) + 7) + store)
                code.extend(bytes([0x48 | (i >> 3) << 2, 0x8d, 5 | (i & 7) << 3]) + bytes(4))
                code.extend(b'\x0f\x85' + pack('<i', -len(code) - 6))
                count += 1
    text = '\n'.join(source).encode()
    assert count == 1536 and run(asm, text) == elf(code)
    for bad in (text.replace(b':end0 ', b':End0 '), text + b' :origin',
                text + b' lea r15,missing', text + b' call end1536'):
        assert run(asm, bad, 1) == b''
    print(f'asm0_mixed_fixups={3 * count}')


def symbol_limit(asm):
    # Fill the symbol table with outstanding references. Resolve them in
    # reverse order, with two labels at each RET and exactly 1 MiB of input.
    count = 65536
    uses = ''.join(f'jo {i:04x} ' for i in range(count))
    definitions = ''.join(f':{i:04x} :{i-1:04x} ret ' for i in range(count - 1, 0, -2))
    source = (uses + definitions).encode()
    assert len(source) == 2**20
    branches = bytearray()
    for after in range(count - 1, -1, -1):
        branches.extend(b'\x0f\x80' + pack('<i', 6 * after + after // 2))
    assert run(asm, source) == elf(branches + b'\xc3' * (count // 2))
    # Separate byte and symbol limits, unresolved references and late
    # duplicates. None may publish a partially patched executable.
    for bad in (source + b' ', source[:-4] + b':x', source[:-10], source[:-10] + b':0001'):
        assert run(asm, bad, 1) == b''
    print(f'asm0_live_forward_symbols={count}')


def malformed_operands(asm):
    cases = []
    for reg in REGS:
        for op in ('mov', 'movb', 'test', 'and', 'xor', 'sub'):
            cases.extend([f'{op} [{reg}],[rbx]', f'{op} r8,[{reg}+12', f'{op} [{reg}]'])
        for op in ('inc', 'dec', 'neg', 'not', 'idiv'):
            cases.append(f'{op} [{reg}]')
        for disp in ('+2147483648', '-2147483649', '+0x80000000', '-0x80000001',
                     '+', '-', '+0x', '+12q', '+r9', '*2'):
            cases.extend([f'mov r15,[{reg}{disp}]', f'movb [{reg}{disp}],rdx'])
        for op in ('add', 'or', 'and', 'sub', 'xor', 'cmp', 'test'):
            for value in ('-2147483649', '2147483648'):
                cases.append(f'{op} {reg},{value}')
        # A low byte in the short range must not hide high bits outside
        # the signed displacement or immediate field.
        for value in (-0x100000080, -0xffffff81, 0xffffff80, 0x10000007f):
            cases.extend([f'movb [{reg}{value:+#x}],r15', f'cmp r8,[{reg}{value:+}]',
                          f'test {reg},{value:#x}', f'xor {reg},{value}'])
        for op in ('shl', 'shr', 'sar'):
            for count in ('64', '-1', '0x100'):
                cases.append(f'{op} {reg},{count}')
    for decl, bad in [('db', (256, 2**32)), ('dd', (2**32, 2**63)),
                      ('dq', (2**64, -2**63 - 1))]:
        for value in bad:
            cases.extend([f'{decl} {value}', f'{decl} {value:#x}'])
    # The low word would fit if the scanner silently wrapped or stopped
    # early. Include leading zeroes and both radices for each width.
    for value in (2**64, 2**64 + 127, 2**128, -2**63 - 1, -(2**64) - 1):
        sign = '-' if value < 0 else ''
        for digits in (f'{abs(value):040}', f'0x{abs(value):040x}'):
            for op in ('dq', 'mov r15,', 'cmp rax,', 'test r8,', 'sar r13,'):
                cases.append(f'{op} {sign}{digits}')
    for incomplete in ('mov rax,', 'mov rax,[r12+', 'mov [rbp],', 'call', 'lea r9,', 'db'):
        cases.append(incomplete + ' # 1 ] ret')
    for text in cases:
        assert run(asm, b'ret ' + text.encode(), 1) == b'', text
    print(f'asm0_operand_rejections={len(cases)}')


def boundaries(asm):
    # Equal low bytes or words are not equal keys. Case folding is only for probing symbols.
    assert key('jx') == key('db') + 256
    assert key('avh9') == key('ret') + 65536
    assert key('avea') == key('rax') + 65536
    for source in [b'jx 1', b'avh9', b'push avea', b'push rAx', b'push raX', b'push R15',
                   b'rEt', b'reT', b'ret_', b'ret.', b'sysCall', b'syscall0',
                   b'', b'#', b'mov rax', b'mov r16,rax', b'push ra', b'push rax0',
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
    io_errors(asm, b'ret')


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


def arithmetic_flags(asm):
    # Compare carry and signed overflow before inspecting the result.
    # For two-operand IMUL both flags indicate signed truncation; zero
    # and sign are undefined, so only test them for ADD and SUB.
    edges = (-2**63, -2**63 + 1, -2**32, -1, 0, 1, 2**32, 2**63 - 1)
    mask = 2**64 - 1
    lines = []
    for dst, src in zip(REGS, reversed(REGS), strict=True):
        if 'rsp' in (dst, src):
            continue
        for x in edges:
            for y in edges:
                for op, value in (('add', x + y), ('sub', x - y), ('imul', x * y)):
                    overflow = not -2**63 <= value < 2**63
                    low = value & mask
                    carry = overflow
                    if op == 'add':
                        carry = (x & mask) + (y & mask) > mask
                    elif op == 'sub':
                        carry = (x & mask) < (y & mask)
                    check = [f'mov {dst},{x} mov {src},{y} {op} {dst},{src}']
                    if overflow:
                        label = f'overflow_{len(lines)}'
                        check.append(f'jo {label} jmp fail :{label}')
                    else:
                        check.append('jo fail')
                    check.append('jae fail' if carry else 'jb fail')
                    if op != 'imul':
                        check.append('jne fail' if not low else 'je fail')
                        check.append('jns fail' if low >> 63 else 'js fail')
                    check.append(f'mov {src},{low:#x} cmp {dst},{src} jne fail')
                    lines.append(' '.join(check))
    assert len(lines) == 2688
    source = '\n'.join(lines) + '\nmov rdi,0 jmp done :fail mov rdi,1 :done mov rax,60 syscall'
    program = write_exe(asm.parent / 'flags', run(asm, source.encode()))
    assert run(program, b'') == b''
    print(f'asm0_native_flags={len(lines)}')


def division_results(asm):
    # IDIV truncates toward zero. Check both output registers against
    # Python integers before multiplying back and adding the remainder.
    # Keep the divisor out of RDX:RAX and preserve the stack pointer.
    lines = []
    for reg in REGS:
        if reg in ('rax', 'rdx', 'rsp'):
            continue
        tmp = 'r8' if reg != 'r8' else 'rcx'
        for n in (-2**63, -2**63 + 1, -2**32 - 1, -7, -1, 0, 1, 7, 2**32 + 1, 2**63 - 1):
            for d in (-2**63, -2**32, -3, -1, 1, 3, 2**32, 2**63 - 1):
                if n == -2**63 and d == -1:
                    continue  # The quotient must fit in a signed register.
                q = abs(n) // abs(d) * (-1 if (n < 0) != (d < 0) else 1)
                r = n - d * q
                lines.append(f'mov rax,{n} cqo mov {reg},{d} idiv {reg} '
                             f'mov {tmp},{q} cmp rax,{tmp} jne fail '
                             f'mov {tmp},{r} cmp rdx,{tmp} jne fail '
                             f'imul rax,{reg} jo fail add rax,rdx jo fail '
                             f'mov {tmp},{n} cmp rax,{tmp} jne fail')
    assert len(lines) == 1027
    source = '\n'.join(lines) + '\nmov rdi,0 jmp done :fail mov rdi,1 :done mov rax,60 syscall'
    program = write_exe(asm.parent / 'division', run(asm, source.encode()))
    assert run(program, b'') == b''
    print(f'asm0_native_divisions={len(lines)}')


def shift_results(asm):
    # Check the CPU result, not just the encoding. Use the same bit pattern
    # on either side of the sign boundary and exercise every legal count.
    # Skip RSP so the program always retains a valid stack.
    lines = []
    mask = 2**64 - 1
    for reg in REGS:
        if reg == 'rsp':
            continue
        other = 'r8' if reg == 'rax' else 'rax'
        for value in (0x6123456789abcdef, 0xe123456789abcdef):
            signed = value if value < 2**63 else value - 2**64
            for count in range(64):
                for op, result in (('shl', value << count), ('shr', value >> count),
                                   ('sar', signed >> count)):
                    # A zero count preserves CMP's flags. Otherwise check
                    # the last bit shifted out, the sign and the zero flag.
                    # OF has a defined new value only at count one.
                    low = result & mask
                    carry = 0
                    if count:
                        bit = 64 - count if op == 'shl' else count - 1
                        carry = (value >> bit) & 1
                    checks = ['jae fail' if carry else 'jb fail',
                              'jne fail' if count == 0 or low == 0 else 'je fail',
                              'jns fail' if count and low >> 63 else 'js fail']
                    if count <= 1:
                        overflow = count and op != 'sar' and (value ^ low) >> 63
                        if overflow:
                            label = f'sign_{len(lines)}'
                            checks.append(f'jo {label} jmp fail :{label}')
                        else:
                            checks.append('jo fail')
                    flags = ' '.join(checks)
                    lines.append(f'mov {reg},{value:#x} cmp {reg},{reg} {op} {reg},{count} '
                                 f'{flags} mov {other},{low:#x} cmp {reg},{other} jne fail')
    assert len(lines) == 5760
    source = '\n'.join(lines) + '\nmov rdi,0 jmp done :fail mov rdi,1 :done mov rax,60 syscall'
    program = write_exe(asm.parent / 'shifts', run(asm, source.encode()))
    assert run(program, b'') == b''
    print(f'asm0_native_shifts={len(lines)}')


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
    ns = median_ns(31, expected, run, asm, source)
    rate = len(source) * 1e9 / 1024 / ns
    print(f'assemble_throughput_kb_s={rate:.3f} (KiB/s, {len(source)} bytes, median of 31)')


if __name__ == '__main__':
    with workspace() as tmp:
        assembler = build(tmp)
        encodings(assembler)
        addressing(assembler)
        immediate_forms(assembler)
        unary_and_product(assembler)
        relative_fields(assembler)
        aligned_fields(assembler)
        wide_moves(assembler)
        data_fields(assembler)
        fixups(assembler)
        mixed_fixups(assembler)
        symbol_limit(assembler)
        malformed_operands(assembler)
        boundaries(assembler)
        signed_arithmetic(assembler)
        arithmetic_flags(assembler)
        division_results(assembler)
        shift_results(assembler)
        benchmark(assembler, fibonacci(assembler))
