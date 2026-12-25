"""Derive instrumented and optimized VMs in the build tree, not T06."""
from pathlib import Path
import subprocess

HERE = Path(__file__).resolve().parent


def build(root, fast, profile):
    name = 'fast' if fast else 'base'
    if profile:
        name += '-profile'
    out = root / name
    out.mkdir(exist_ok=True)
    src = {p.name: p.read_text() for p in (root/'lisp/lisp0_b').glob('*.s')}

    def patch(file, needle, replacement):
        assert src[file].count(needle) == 1, (file, needle)
        src[file] = src[file].replace(needle, replacement)

    if fast:
        patch('main.s', '    opcode gc, 0, gc', '''    opcode gc, 0, gc
    opcode slot, 1, symbol-slot
    opcode prefix, 2, byte-prefix
    opcode store_le, 4, store-le!''')
        patch('main.s', '.skip 256*8', '.skip 4096*8')
        patch('heap.s', 'offset buckets+2048', 'offset buckets+32768')
        patch('reader.s', 'movzx eax, al', 'and eax, 4095')
        src['main.s'] += (HERE/'intrinsic.s').read_text()
    if profile:
        patch('heap.s', 'collect:\n', 'collect:\n    call before_gc\n')
        patch('heap.s', '    pop rbp\n    pop rbx', '    call after_gc\n    pop rbp\n    pop rbx')
        patch('reader.s', 'intern:\n    push rsi', 'intern:\n    inc qword ptr [interns]\n    push rsi')
        patch('reader.s', '    jz .Lintern\n', '    jz .Lintern\n    inc qword ptr [probes]\n')
        patch('main.s', 'do_end:\n', 'do_end:\n    call report\n')
        src['main.s'] += (HERE/'profile.s').read_text()
    for filename, text in src.items():
        (out/filename).write_text(text)
    subprocess.run(['as','--64','-o','main.o','main.s'], cwd=out, check=True)
    subprocess.run(['ld','-s','-static','-z','noexecstack','-z','noseparate-code',
                    '-z','nosectionheader','-o','vm','main.o'], cwd=out, check=True)
    return out/'vm'
