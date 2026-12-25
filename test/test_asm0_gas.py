"""Independent GNU as checks. The seed and native tests require no binutils."""

from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from test_asm0 import ASM, build


def assemble(directory, source):
    obj = directory / 'check.o'
    raw = directory / 'check.bin'
    text = '.intel_syntax noprefix\n.text\n' + source + '\n'
    subprocess.run(['as', '--64', '-o', obj], input=text, text=True, check=True)
    subprocess.run(['objcopy', '-O', 'binary', '-j', '.text', obj, raw], check=True)
    return raw.read_bytes()


def seed_annotations():
    # Reassemble the human-readable column, independently of hex digits,
    # offsets, branch distances and the two dictionary length bytes.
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
            yield f'{label} .byte {len(name)}; .ascii "{name}"; .byte {value}'
        else:
            yield instruction


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Run without -O to enable assertions')
    with TemporaryDirectory() as tmp:
        asm = build(Path(tmp))
        assert assemble(asm.parent, '\n'.join(seed_annotations())) == asm.read_bytes()
        print('GNU as: exact seed match')
