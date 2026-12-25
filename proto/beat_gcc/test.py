"""Native checks on the benchmark and stdin/stdout forms of each kernel."""

import hashlib
from itertools import product
from pathlib import Path
from random import Random
import struct
import subprocess
import sys

from bench import emit, timed
from bounds import prove


def check_sort(path, values):
    fmt = f'<{len(values)}Q'
    output = subprocess.check_output([path], input=struct.pack(fmt, *values), timeout=5)
    assert output == struct.pack(fmt, *sorted(values)), (len(values), values[:10])


def sort_tests(directory, rng):
    cases = 0
    for cutoff, block in [(3, 1), (3, 2), (20, 0), (72, 40), (128, 96)]:
        exe = emit(directory, 'quicksort', 'filter', cutoff, block)
        p = subprocess.run([exe], input=b'1234567', capture_output=True, timeout=5)
        assert p.returncode == 1 and not p.stdout
        sizes = {0, 1, 2, 3, 4, 255, 512, 4096, 65537}
        for n in (cutoff, block * 2 + 2, block * 4 + 2):
            sizes.update(range(max(n - 2, 0), n + 3))
        for n in sorted(sizes):
            for data in (list(range(n)), list(range(n, 0, -1)), [7] * n,
                         [rng.randrange(4) for _ in range(n)],
                         [rng.getrandbits(64) for _ in range(n)]):
                check_sort(exe, data)
                cases += 1
        if block == 2:
            for values in product([0, 1 << 63, 2**64 - 1], repeat=6):
                check_sort(exe, values)
                cases += 1
    print(f'quicksort: {cases} reference comparisons')


def hash_tests(directory, rng):
    messages = [b'abc', b'a' * 1000000, bytes(range(256)) * 1024]
    for size in list(range(193)) + [511, 512, 4095, 4096, 4097, 65537]:
        messages.append(rng.randbytes(size))
    for name in ('sha256', 'scalar'):
        exe = emit(directory, name, 'filter')
        for data in messages:
            digest = subprocess.check_output([exe], input=data, timeout=5)
            assert digest == hashlib.sha256(data).digest(), (name, len(data))
        print(f'{name}: {len(messages)} full digest comparisons')


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Assertions required')
    build = Path(sys.argv[1]).resolve()
    prove()
    for args in [('2',), ('129',), ('40', '97'), ('40', 'x'), ('4294967310',)]:
        p = subprocess.run([build / 'emit', 'quicksort', 'bench', *args], capture_output=True)
        assert p.returncode == 2 and not p.stdout
    rng = Random(19)
    sort_tests(build, rng)
    hash_tests(build, rng)
    for kernel in ('quicksort', 'sha256', 'scalar'):
        benchmark = emit(build, kernel, 'bench')
        assert (build / kernel).read_bytes() == benchmark.read_bytes()
        timed(benchmark, kernel)
    print('All 18 full-size runs matched the reference outputs')
