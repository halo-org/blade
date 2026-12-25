"""Run the Blade proof modules through the checked native test lowering."""
from pathlib import Path
from tempfile import TemporaryDirectory
import os
import subprocess
import sys

from test_frontend import ROOT, TOOL, read, translate

MODULES = [ROOT / 'src' / f'{m}.blade' for m in ('kernel', 'solver')]
SHAPES = [ROOT / 'test/proof' / f'{m}.blade' for m in ('mir', 'vc')]


def lower(form):
    # The frontend test adapter accepts value calls, not ignored results.
    if not isinstance(form, list):
        return form
    if form[0] == 'call':
        return ['let', 'unused', form[1:]]
    if form == ['return', 'unit']:
        return ['return', '0']
    if form[0] == 'fn' and form[3] == 'unit':
        form[3] = 'u64'
    return list(map(lower, form))


def check_boot(tmp, boot, corpus):
    from test_lisp0 import build
    vm = build(tmp)
    runner = tmp / 'proof.elf'
    subprocess.run([vm, boot, *SHAPES, *MODULES, ROOT / 'test/proof/run.blade', '-o', runner], check=True, timeout=30)
    count = 0
    with corpus.open('rb') as cases:
        while data := cases.read(1576):
            length = int.from_bytes(cases.read(4), 'little')
            expected = cases.read(8*length)
            got = subprocess.run([runner], input=data, stdout=subprocess.PIPE,
                                 check=True, timeout=3).stdout
            assert got == expected, (count, len(got), len(expected))
            count += 1
    assert count > 0
    print(f'boot_native_matches={count}')


def check(tmp):
    flags = [os.environ.get('CC', 'gcc'), '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Werror']
    s1 = tmp / 's1'
    subprocess.run([*flags, 'parse.c', 'format.c', 'main.c', '-o', s1], cwd=TOOL, check=True)
    subprocess.run([s1, 'core', *MODULES, *SHAPES, ROOT / 'test/proof/run.blade'], check=True)
    programs = [read(path) for path in MODULES]
    specs = 0
    for path, program in zip(MODULES, programs):
        lines = path.read_text().splitlines()
        print(f'{path.stem}_blade_loc={len(lines)}')
        depth = 0
        for line in lines:
            if depth or line.strip().startswith('(spec'):
                specs += 1
                depth += line.count('(') - line.count(')')
        assert depth == 0
        out = tmp / path.name
        out.write_bytes(subprocess.check_output([s1, 'fmt', path]))
        subprocess.run([s1, 'check', out], check=True)
        assert read(out) == program
    programs = [read(path) for path in SHAPES] + programs
    (tmp / 'translated.h').write_text('\n'.join(line for p in programs for line in translate(lower(p))))
    if '--sanitize' in sys.argv:
        flags += ['-fsanitize=address,undefined', '-fno-sanitize-recover=all']
    exe = tmp / 'proof'
    subprocess.run([*flags, '-Wno-unused-variable', '-I', tmp, ROOT / 'test/proof_native.c',
                    '-o', exe], check=True)
    corpus = tmp / 'cases'
    subprocess.run([exe, corpus], check=True, timeout=30)
    boot = os.environ.get('BLADE_BOOT')
    if '--boot' in sys.argv:
        boot = sys.argv[sys.argv.index('--boot')+1]
    if boot:
        check_boot(tmp, Path(boot).resolve(), corpus)
    print(f'spec_lines={specs} core_subset_valid=1')


if __name__ == '__main__':
    with TemporaryDirectory() as name:
        check(Path(name))
