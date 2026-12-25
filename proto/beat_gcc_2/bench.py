"""One warmup plus five timed runs per batch in both the ELF and ref_c."""
import json
import os
from pathlib import Path
import re
import statistics
import struct
import subprocess

REF = Path('../../bench/ref_c')
WORK = ['sat_tiny', 'mini_compile']
VARIANTS = {'gcc': ['gcc', '-O3'], 'gcc_native': ['gcc', '-O3', '-march=native'],
            'clang': ['clang', '-O3']}


def pin():
    if not __debug__:
        raise RuntimeError('assertions must be enabled')
    available = os.sched_getaffinity(0)
    core = int(os.environ.get('CPU', min(available)))
    os.sched_setaffinity(0, {core})
    assert os.sched_getaffinity(0) == {core}
    print(f'CPU={core}', flush=True)


def checksum(name):
    source = (REF / (name + '.c')).read_text()
    return int(re.search(r'workload = .*UINT64_C\((0x[0-9a-f]+)\)', source)[1], 16)


def blade(path, expected):
    elf = path.read_bytes()
    assert len(elf) <= 4096 and elf.startswith(b'\x7fELF\x02\x01\x01')
    assert struct.unpack_from('<HH', elf, 16) == (2, 62)
    assert struct.unpack_from('<H', elf, 56)[0] == 1
    assert struct.unpack_from('<II', elf, 64) == (1, 5)  # one RX PT_LOAD, no loader
    assert struct.unpack_from('<Q', elf, 96)[0] == len(elf)
    samples = list(struct.iter_unpack('<QQ', subprocess.check_output([path], timeout=60)))
    assert len(samples) == 6
    for ns, h in samples:
        assert ns > 0 and h == expected, (path, hex(h), hex(expected))
    return statistics.median(ns for ns, _ in samples[1:]) / 1e6


def compare(name):
    expected = checksum(name)
    result = {'workload': name, 'checksum': f'{expected:016x}'}
    programs = {'blade': Path('build') / (name + '.elf')}
    for key, flags in VARIANTS.items():
        path = Path('build') / (name + '.' + key)
        subprocess.run([*flags, '-static', '-s', '-std=c11', '-Wall', '-Wextra', '-Werror',
                        REF/'main.c', REF/(name+'.c'), '-o', path], check=True)
        programs[key] = path
    times = {key: [] for key in programs}
    order = list(programs)
    for _ in range(5):
        for key in order:
            path = programs[key]
            if key == 'blade':
                times[key].append(blade(path, expected))
            else:
                out = subprocess.check_output([path, name, key, '0', '--json'], timeout=60)
                stats = json.loads(out)
                assert stats['checksum'] == result['checksum']
                times[key].append(stats['runtime_ms'])
        order = order[1:] + order[:1]
    for key in programs:
        result[key + '_ms'] = statistics.median(times[key])
        result[key + '_bytes'] = programs[key].stat().st_size
        if key != 'blade':
            result['ratio_vs_' + key] = round(result['blade_ms'] / result[key + '_ms'], 6)
    print(json.dumps(result), flush=True)


if __name__ == '__main__':
    pin()
    for workload in WORK:
        compare(workload)
