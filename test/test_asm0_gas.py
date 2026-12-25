"""Independent GNU as checks. The seed and native tests require no binutils."""

from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from test_asm0 import ASM, build, elf, run


def assemble(directory, source):
    obj = directory / 'check.o'
    raw = directory / 'check.bin'
    text = '.intel_syntax noprefix\n.text\n' + source + '\n'
    subprocess.run(['as', '--64', '-o', obj], input=text, text=True, check=True)
    subprocess.run(['objcopy', '-O', 'binary', '-j', '.text', obj, raw], check=True)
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
            width = max(2, (packed.bit_length() + 7) // 8)
            key = ', '.join(map(str, packed.to_bytes(width, 'little')))
            yield f'{label} .byte {key}, {value}'
        else:
            yield instruction


def instructions():
    regs = 'rax rcx rdx rbx rsp rbp rsi rdi r8 r9 r10 r11 r12 r13 r14 r15'.split()
    yield 'cqo'
    for dst in regs:
        for op in ('inc', 'dec', 'neg', 'not', 'idiv'):
            yield f'{op} {dst}'
        for count in range(64):
            yield f'sar {dst}, {count}'
        for immediate in (-2**31, -129, -1, 0, 1, 127, 128, 2**31 - 1):
            yield f'test {dst}, {immediate}'
        for src in regs:
            yield f'imul {dst}, {src}'
            yield f'test {dst}, {src}'
            for disp in (-2**31, -129, -128, 1, 127, 128, 2**31 - 1):
                yield f'test {dst}, [{src}{disp:+}]'
                yield f'test [{src}{disp:+}], {dst}'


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
    print(f'GNU as: exact seed match and {len(batch) + 6} instruction encodings')


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Run without -O to enable assertions')
    with TemporaryDirectory() as tmp:
        differential(build(Path(tmp)))
