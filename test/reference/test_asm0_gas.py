"""Independent GNU as checks. The seed and native tests require no binutils."""

import re

from native_cli import checked, elf, workspace
from test_asm0 import ASM, REGS, build, run


def assemble(directory, source):
    obj, raw = directory / 'check.o', directory / 'check.bin'
    obj.unlink(missing_ok=True)
    raw.unlink(missing_ok=True)
    text = '.intel_syntax noprefix\n.text\n' + source + '\n'
    checked('as', '--64', '-o', obj, data=text.encode(), timeout=10)
    checked('objcopy', '-O', 'binary', '-j', '.text', obj, raw, timeout=10)
    return raw.read_bytes()


def seed_annotations():
    # Reassemble the human-readable column, independently of hex digits,
    # offsets, branch distances and the packed verb keys.
    for line in ASM.read_text().splitlines():
        digits, _, comment = line.partition('#')
        if not digits.strip():
            if comment.startswith(' .set ') or comment == ' end:':
                yield comment
            continue
        _, instruction = comment.split(maxsplit=1)
        entry = re.fullmatch(r'(.*)"(\w+)"\s+(\S+)', instruction)
        if entry:
            label, name, value = entry.groups()
            packed = sum((ord(c) & 31) * 39**i for i, c in enumerate(reversed(name)))
            width = max(1, (packed.bit_length() + 7) // 8)
            key = ', '.join(map(str, packed.to_bytes(width, 'little')))
            yield f'{label} .byte {key}, {value}'
        else:
            yield instruction


def instructions():
    yield 'cqo'
    for dst in REGS:
        for op in ('inc', 'dec', 'neg', 'not', 'idiv'):
            yield f'{op} {dst}'
        for count in range(64):
            yield f'sar {dst}, {count}'
        for immediate in (-2**31, -129, -1, 0, 1, 127, 128, 2**31 - 1):
            yield f'test {dst}, {immediate}'
        for src in REGS:
            yield f'imul {dst}, {src}'
            yield f'test {dst}, {src}'
            for disp in (-2**31, -129, -128, 1, 127, 128, 2**31 - 1):
                yield f'test {dst}, [{src}{disp:+}]'
                yield f'test [{src}{disp:+}], {dst}'


# The seed names a whole register even for byte and zero-extending moves.
LOW = 'al cl dl bl spl bpl sil dil'.split() + [f'r{i}b' for i in range(8, 16)]
DWORD = 'eax ecx edx ebx esp ebp esi edi'.split() + [f'r{i}d' for i in range(8, 16)]
ALU = ('add', 'or', 'and', 'sub', 'xor', 'cmp')


def operands():
    """Pair seed syntax with GAS syntax. Let GAS encode all bytes and offsets."""
    for i, dst in enumerate(REGS):
        for op in ('push', 'pop'):
            yield f'{op} {dst}', f'{op} {dst}'
        for op in ('shl', 'shr'):
            # GAS uses the implicit-one encoding; asm0 uses an explicit byte.
            for count in (0, *range(2, 64)):
                line = f'{op} {dst}, {count}'
                yield line, line
        for value in (-2**63, -2**31 - 1, -2**31, -129, -128, -1, 0, 127, 128,
                      2**31 - 1, 2**31, 2**32 - 1, 2**32, 2**63 - 1, 2**63, 2**64 - 1):
            if 0 <= value < 2**32:
                gas = f'mov {DWORD[i]}, {value}'
            else:
                gas = f'mov {dst}, {value}'
            yield f'mov {dst}, {value}', gas
        for op in ALU:
            for imm in (-2**31, -129, -128, -1, 0, 1, 127, 128, 2**31 - 1):
                # GAS shortens wide RAX immediates to the accumulator form.
                if dst == 'rax' and not -128 <= imm <= 127:
                    continue
                line = f'{op} {dst}, {imm}'
                yield line, line
        for j, src in enumerate(REGS):
            for op in ('mov', *ALU):
                line = f'{op} {dst}, {src}'
                yield line, line
            # Even AL..BL receive the neutral REX prefix from asm0.
            rex = 'rex ' if i < 4 and j < 4 else ''
            yield f'movb {dst}, {src}', f'{rex}mov {LOW[i]}, {LOW[j]}'
            for disp in (-2**31, -129, -128, -1, 0, 1, 127, 128, 2**31 - 1):
                mem = f'[{src}{disp:+}]' if disp else f'[{src}]'
                # asm0 always emits a displacement, including for RSP/R12
                # bases with a mandatory SIB and no explicit offset.
                prefix = '' if disp else '{disp8} '
                for op in ('mov', *ALU):
                    for args in (f'{dst}, {mem}', f'{mem}, {dst}'):
                        line = f'{op} {args}'
                        yield line, prefix + line
                yield f'movb {dst}, {mem}', f'{prefix}movzx {dst}, byte ptr {mem}'
                rex = 'rex ' if i < 4 and j < 8 else ''
                yield f'movb {mem}, {dst}', f'{prefix}{rex}mov {mem}, {LOW[i]}'


def branches():
    # GAS normally relaxes short branches. Force rel32 at and on either
    # side of the rel8 boundary; also compare unforced long branches below.
    jumps = 'jmp jo jb jae je jne jbe ja js jns jl jge jle jg call'.split()
    for i, op in enumerate(jumps):
        for gap in (0, 1, 122, 123, 127, 128, 129, 256):
            here, far = f'here_{i}_{gap}', f'far_{i}_{gap}'
            force = '{disp32} ' if op != 'call' and gap < 128 else ''
            yield f':{here} {op} {far}', f'{here}: {force}{op} {far}'
            if gap:
                yield '"' + 'z' * gap + '"', f'.fill {gap}, 1, 122'
            yield f':{far} {op} {here}', f'{far}: {force}{op} {here}'
    for reg in REGS:
        for label in ('here_0_0', 'finish'):
            yield f'lea {reg}, {label}', f'lea {reg}, [rip+{label}]'
    yield ':finish ret', 'finish: ret'


def cross_check(asm, pairs):
    source, reference = zip(*pairs, strict=True)
    data = '\n'.join(source).encode()
    assert len(data) <= 2**20
    expected = elf(assemble(asm.parent, '\n'.join(reference)))
    actual = run(asm, data)
    if actual != expected:
        # Ignore the file size fields when finding the first bad encoding.
        common = min(len(actual), len(expected))
        pos = next((i for i in range(120, common) if actual[i] != expected[i]), common)
        raise AssertionError((pos - 120, actual[pos:pos+16].hex(), expected[pos:pos+16].hex()))
    return len(source)


def differential(asm):
    directory = asm.parent
    assert assemble(directory, '\n'.join(seed_annotations())) == asm.read_bytes()
    batch = list(instructions())
    text = '\n'.join(batch)
    assert run(asm, text.encode()) == elf(assemble(directory, text))
    # Force near branches in both directions; asm0 always emits rel32.
    for op in ('jo', 'js', 'jns'):
        source = f':back {op} forward "' + 'x' * 128 + f'" :forward {op} back'
        reference = f'back: {op} forward\n.fill 128, 1, 120\nforward: {op} back'
        assert run(asm, source.encode()) == elf(assemble(directory, reference)), op
    extra = cross_check(asm, operands())
    fixups = cross_check(asm, branches())
    print(f'GNU as: exact seed match, {len(batch) + 6 + extra} instructions, '
          f'{fixups} branch, data and RIP-relative lines')


if __name__ == '__main__':
    with workspace() as tmp:
        differential(build(tmp))
