"""Same pinned core, clock, warmup, sample count and static-link flags as ref_c."""
import hashlib
import json
import os
from pathlib import Path
from statistics import median
import struct
import subprocess
import sys


HERE = Path(__file__).resolve().parent
BUILD = HERE / 'build'
REF = HERE.parents[1] / 'bench' / 'ref_c'
NAMES = ('quicksort', 'byte_scan', 'simd_dot', 'sha256')
MASK = 2**64-1


def command(*args, cwd=HERE):
    return subprocess.run(args, check=True, stdout=subprocess.PIPE, cwd=cwd).stdout


def execute(path, name, expected=None):
    data = command(path)
    width = 72 if name == 'sha256' else 40
    assert len(data) == width * 6
    elapsed = []
    for sample in range(6):
        pos = sample * width
        a, b, c, d, value = struct.unpack_from('<5Q', data, pos)
        ns = (c-a)*10**9 + d-b
        assert ns > 0
        if sample:
            elapsed.append(ns/1e6)
        if sample == 0:
            warmup = value
        assert value == warmup, (name, sample, value)
        if expected is not None:
            assert value == expected, (name, sample, hex(value), hex(expected))
        if name == 'sha256':
            lanes = struct.unpack_from('<8I', data, pos+40)
            digest = struct.pack('>8I', *(lanes[i] for i in (3,2,7,6,1,0,5,4)))
            assert value == int.from_bytes(digest[:8], 'big')
            if sample == 0:
                first = digest
            assert digest == first
    return median(elapsed), first if name == 'sha256' else value


def random64(seed):
    while True:
        seed = (seed + 0x9e3779b97f4a7c15) & MASK
        x = ((seed ^ (seed >> 30)) * 0xbf58476d1ce4e5b9) & MASK
        x = ((x ^ (x >> 27)) * 0x94d049bb133111eb) & MASK
        yield x ^ (x >> 31)


def fold(words):
    h = 0
    for w in words:
        h = ((h ^ w) * 1099511628211) & MASK
    return h


def f32(x):
    return struct.unpack('<f',struct.pack('<f', x))[0]


def oracle(name, n):
    r = random64(NAMES.index(name)+1)
    if name == 'quicksort':
        return fold(sorted(next(r) for _ in range(n)))
    if name == 'byte_scan':
        corpus = (b'fn verify(v: *Node) -> bool {\n'
                  b'\tif (v.len == 0) { return false; } // empty\n'
                  b'\tlog("range: ", [v.start, v.end]);\n'
                  b'\treturn v.end <= max;\n}\n')
        src = bytearray()
        while len(src) < n:
            src.extend(corpus[next(r) % len(corpus):])
        codes = {c: 1 << i for i, group in enumerate([b' \t\n\v\f\r', b'()[]{}', b',:;', b'"'])
                 for c in group}
        return fold(codes.get(c, 0) for c in src[:n])
    if name == 'sha256':
        return hashlib.sha256((bytes(range(256)) * ((n+255)//256))[:n]).digest()
    sums = [0.]*32
    for i in range(n):
        word = next(r)
        sums[i%32] = f32(sums[i%32] + ((word & 255)-128)*(((word >> 32) & 255)-128)/4096.)
    result = 0.
    for x in sums:
        result = f32(result + x)
    return struct.unpack('<I',struct.pack('<f', result))[0]


def check():
    path = BUILD / 'small'
    tests = 0
    for name in NAMES:
        counts = {'quicksort': (1, 2, 19, 20, 21, 27, 2048, 8191),
                  'sha256': (64, 128, 192, 256, 1024, 8192)}.get(name, (32, 64, 96, 4096, 65536))
        for count in counts:
            for vl in ('128', '256') if name in ('byte_scan','simd_dot') else ('256',):
                args = (BUILD/'release', name, path, str(count), vl)
                command(*args)
                elf = path.read_bytes()
                command(*args)
                assert path.read_bytes() == elf
                assert elf[:4] == b'\x7fELF' and struct.unpack_from('<H',elf,56)[0] == 1
                assert struct.unpack_from('<II',elf,64) == (1, 5)  # Sole RX PT_LOAD
                result = execute(path, name)[1]
                assert result == oracle(name,count), (name, count, vl, result)
                tests += 1
    print(f'{tests} independent oracle checks passed; byte-identical static ELFs')


def benchmark(name):
    dst = BUILD / name
    rows = {}
    for cc in ('gcc', 'clang'):
        ms = command(BUILD/'time', cc, '-O3', '-std=c11', '-Wall', '-Wextra', '-Werror',
                     '-static', '-s', 'main.c', name+'.c', '-o', dst, cwd=REF).strip().decode()
        rows[cc] = json.loads(command(dst, name, cc+'-O3', ms, '--json'))
    assert rows['gcc']['checksum'] == rows['clang']['checksum']
    expected = int(rows['gcc']['checksum'],16)
    ms = float(command(BUILD/'time', BUILD/'release', name, dst))
    blade, result = execute(dst,name,expected)
    if name == 'sha256':
        assert result == oracle(name, rows['gcc']['items'])
    record = {'workload': name, 'cpu': next(iter(os.sched_getaffinity(0))),
              'blade_ms': blade, 'blade_elf_bytes': dst.stat().st_size,
              'compile_us': round(ms*1000,3), 'checksum_exact': 1,
              'checksum': rows['gcc']['checksum']}
    for cc, row in rows.items():
        record[cc+'_o3_ms'] = row['runtime_ms']
        record[cc+'_compile_ms'] = row['compile_ms']
        record[cc+'_elf_bytes'] = row['binary_bytes']
        record['ratio_vs_'+cc] = round(blade/row['runtime_ms'], 9)
    print(json.dumps(record), flush=True)


if __name__ == '__main__':
    allowed = os.sched_getaffinity(0)
    cpu = int(os.environ.get('BENCH_CPU', min(allowed)))
    os.sched_setaffinity(0,{cpu})
    if sys.argv[1:] == ['check']:
        check()
    elif sys.argv[1:] == ['bench']:
        for workload in NAMES:
            benchmark(workload)
    else:
        sys.exit('usage: bench.py check|bench')
