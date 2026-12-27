"""Build the raw seed chain, then check Lisp0's compiler and its native results."""

import hashlib
import random
from statistics import median
import struct
from time import perf_counter_ns

from native_cli import ROOT, checked, forms, read_exe, workspace
from test_lisp0 import build

BOOT = ROOT / 'boot' / 'boot.lisp'
PROGRAMS = ROOT / 'test' / 'boot'
FRONTEND = [ROOT / 'src' / f'{name}.blade' for name in ('arena', 'lex', 'parse', 'fmt')]
GHOST = {'spec', 'proof', 'meta', 'ct', 'inv', 'invariant', 'decreases', 'assert', 'by'}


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


def native(images, directory):
    assert run(images['hello']) == b'Hello, Blade!\n'
    assert run(images['echo']) == b''
    assert run(images['echo'], 'argv', '', 'a b', 'λ') == 'argv\n\na b\nλ\n'.encode()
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
            (fn main (params) u64 (uses) (bounds (stack 256) (heap 0) (steps 100))
              (body (let (mut a) (type (array u8 2))) (return {expr}))))''')
        compile_program(vm, [source], image)
        run(image, status=255)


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
    guards(vm, directory)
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
