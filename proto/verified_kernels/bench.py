from collections import Counter
import json
from pathlib import Path
from statistics import median
import struct
import subprocess as sp

from quicksort import quicksort
from sha256 import sha256, constants

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
REF = ROOT / 'bench/ref_c'
BUILD = ROOT / 'build/verified_kernels'
SHA_SOURCE = (REF / 'sha256.c').read_text()
N = 1_000_000
SIZE = 64 << 20


def dependency(name, commit, files):
    # Prefer the integrated sources. While the prototypes are on sibling
    # branches, read exactly their pinned trees from the local clone.
    src = ROOT / 'proto' / name
    if src.is_dir():
        return src
    target = BUILD / name
    target.mkdir(exist_ok=True)
    for file in files:
        contents = sp.check_output(['git', 'show', f'{commit}:proto/{name}/{file}'], cwd=ROOT)
        (target / file).write_bytes(contents)
    return target


def compile_c(args, out):
    sp.run(['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', *args, '-o', out], check=True)


def setup():
    BUILD.mkdir(parents=True, exist_ok=True)
    solver = dependency('auto_solver', '0c462b77756492e2dbb30c7c59dd12fb4854d90310bcb128525d838a0c3479f4',
                        ['blade.h', 'vc.c', 'solve.c', 'check.c'])
    compile_c(['-O2', '-I', solver, HERE / 'proof.c', solver / 'vc.c', solver / 'solve.c',
               solver / 'check.c'], BUILD / 'proof')
    return dependency('enc_elf64', '1051181f80da97b2aeac689da77f346df5dfb3cc52ddf2f6224813986a682ee1',
                      ['elf64.h', 'x64.h'])


def emit(encoder, kernel, items, sort, fixture=None, test=False):
    path = BUILD / ('quicksort' if sort else 'sha256')
    if test:
        path = path.with_suffix(".test")
    path.mkdir(exist_ok=True)
    exe = path / 'blade'
    exe.unlink(missing_ok=True)
    if kernel.workspace != (items * 8 if sort else items + 352):
        raise ValueError('wrong host allocation for MIR layout')
    (path / 'kernel.mir').write_text('\n'.join(kernel.ir) + '\n')
    for lemma in kernel.lemmas:
        sp.run([BUILD / 'proof', lemma], check=True)
    goals = ''.join(kernel.obligations())
    (path / 'kernel.vc').write_text(goals)
    verdict = sp.check_output([BUILD / 'proof'], input=goals, text=True).strip()
    if verdict != f'replayed_vcs={len(kernel.vcs)}':
        raise ValueError(verdict)
    if not test:
        print(path.name, verdict, sorted(kernel.lemmas), dict(Counter(tag for tag, _ in kernel.vcs)), flush=True)
    labels = ', '.join(label + ' = {0}' for label in sorted(kernel.labels))
    (path / 'config.h').write_text(f'''#define DECLARE_LABELS XLabel {labels};
#define ENTRY {'sort' if sort else 'sha256'}
#define ITEMS {items}
#define WORK {items * 8 if sort else items + 352}
#define SORT {int(sort)}
''')
    if fixture:
        if not sort or not test or len(fixture) != items:
            raise ValueError('bad input fixture')
        words = ','.join(f'UINT64_C({value})' for value in fixture)
        with (path / 'config.h').open('a') as f:
            f.write('#define FIXTURE {' + words + '}\n')
    (path / 'kernel.inc').write_text('\n'.join(kernel.code) + '\n')
    compile_c(['-I', encoder, '-I', path, HERE / 'emit.c'], path / 'emit')
    image = sp.check_output([path / 'emit'])
    # One RX PT_LOAD, no PT_INTERP or PT_DYNAMIC.
    if struct.unpack_from('<H', image, 56) != (1,) or struct.unpack_from('<II', image, 64) != (1, 5):
        raise ValueError('unexpected ELF headers')
    exe.write_bytes(image)
    exe.chmod(0o755)
    return exe


def run(exe, items, expected):
    raw = sp.check_output([exe], timeout=30)
    size = 32 + len(expected)
    if len(raw) != size * 6:
        raise ValueError('short results')
    samples = []
    for offset in range(0, len(raw), size):
        start_s, start_ns, stop_s, stop_ns = struct.unpack_from('<4Q', raw, offset)
        actual = raw[offset+32:offset+size]
        if actual != expected:
            raise ValueError(f'{actual.hex()} != {expected.hex()}')
        elapsed = (stop_s - start_s) * 1_000_000_000 + stop_ns - start_ns
        if elapsed <= 0:
            raise ValueError('invalid timer sample')
        samples.append(elapsed)
    ms = median(samples[1:]) / 1e6
    return dict(runtime_ms=ms, throughput=items * 1000 / ms, binary_bytes=exe.stat().st_size)


def compare(encoder, sort):
    items = N if sort else SIZE
    kernel = quicksort(items) if sort else sha256(items, SHA_SOURCE)
    exe = emit(encoder, kernel, items, sort)
    name = exe.parent.name
    baseline = exe.parent / 'gcc'
    compile_c(['-O3', '-static', '-s', REF / 'main.c', REF / (name + '.c')], baseline)
    reference = json.loads(sp.check_output([baseline, name, 'gcc-O3', '0', '--json']))
    if sort:
        digest = struct.pack('<Q', 0xd6fd6e2255493875)
        checksum = 'd6fd6e2255493875'
    else:
        words = constants(SHA_SOURCE, 'uint32_t expected[]')
        digest = struct.pack('<8I', *words)
        checksum = ''.join(f'{word:08x}' for word in words)
    if reference['checksum'] != checksum[:16] or reference['items'] != items:
        raise ValueError('baseline drift')
    blade = run(exe, items, digest)
    gcc = {key: reference[key] for key in blade}
    print(json.dumps(dict(workload=name, checksum=checksum, unit=reference['unit'], blade=blade, gcc=gcc)))


if __name__ == '__main__':
    encoder = setup()
    compare(encoder, True)
    compare(encoder, False)
