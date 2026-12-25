"""Pin all samples to one CPU. Exclude setup and checking as in ref_c/main.c."""

import json
import os
from pathlib import Path
from statistics import median
import struct
import subprocess
import sys

REF = Path(__file__).resolve().parents[2] / 'bench/ref_c'
SORT = 0xd6fd6e2255493875
DIGEST = bytes.fromhex('281e519df3077b557c6b03f5da83c4e8d397219259615dd7c3308f89cae8f2a6')


def emit(directory, name, mode, *args):
    data = subprocess.check_output([directory / 'emit', name, mode, *map(str, args)])
    assert len(data) <= 4096 and data[:7] == bytes.fromhex('7f454c46020101')
    assert struct.unpack_from('<H', data, 56)[0] == 1
    assert struct.unpack_from('<II', data, 64) == (1, 5)  # one read-only executable load
    assert struct.unpack_from('<QQ', data, 96) == (len(data), len(data))
    path = directory / (name + '.' + mode)
    path.write_bytes(data)
    path.chmod(0o755)
    return path


def timed(exe, name):
    data = subprocess.check_output([exe], timeout=20)
    fmt, expected = ('<QQ', SORT) if name == 'quicksort' else ('<Q32s', DIGEST)
    runs = list(struct.iter_unpack(fmt, data))
    assert len(runs) == 6 and all(t > 0 and result == expected for t, result in runs)
    return median(t for t, _ in runs[1:]) / 1e6


def reference(directory, name, cc):
    out = directory / (name + '.' + cc)
    flags = '-O3 -std=c11 -Wall -Wextra -Werror -static -s'.split()
    subprocess.run([cc, *flags, REF / 'main.c', REF / (name + '.c'), '-o', out], check=True)
    record = json.loads(subprocess.check_output([out, name, cc, '0', '--json'], timeout=20))
    assert record['checksum'] == (f'{SORT:016x}' if name == 'quicksort' else DIGEST.hex()[:16])
    return record['runtime_ms'], record['binary_bytes']


def bench(directory):
    for name in ('quicksort', 'sha256'):
        gcc, gcc_size = reference(directory, name, 'gcc')
        clang, clang_size = reference(directory, name, 'clang')
        exe = directory / name
        blade = timed(exe, name)
        print(f'{name} blade_ms={blade:.6f} gcc_ms={gcc:.6f} clang_ms={clang:.6f} '
              f'ratio_vs_gcc={blade/gcc:.6f} ratio_vs_clang={blade/clang:.6f} '
              f'elf_bytes={exe.stat().st_size} gcc_bytes={gcc_size} clang_bytes={clang_size}')
        if name == 'sha256':
            exe = directory / 'scalar'
            scalar = timed(exe, name)
            print(f'scalar blade_ms={scalar:.6f} ratio_vs_gcc={scalar/gcc:.6f} '
                  f'elf_bytes={exe.stat().st_size}')


def tune(directory):
    results = []
    for block in (0, 16, 32, 40, 48, 64):
        for cutoff in (24, 48, 64, 72):
            exe = emit(directory, 'quicksort', 'bench', cutoff, block)
            ms = timed(exe, 'quicksort')
            results.append((ms, block, cutoff))
            print(f'block={block} cutoff={cutoff} ms={ms:.6f} bytes={exe.stat().st_size}')
    print('best ms,block,cutoff:', min(results))


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Assertions required')
    cpu = int(os.environ.get('CPU', min(os.sched_getaffinity(0))))
    os.sched_setaffinity(0, {cpu})
    print('cpu', cpu)
    {'bench': bench, 'tune': tune}[sys.argv[2]](Path(sys.argv[1]).resolve())
