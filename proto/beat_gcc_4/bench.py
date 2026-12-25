"""Run the emitted workloads and the unmodified ref_c harness on one CPU."""
import json
import os
from pathlib import Path
import re
import statistics
import struct
import subprocess

REF = Path('../../bench/ref_c')
WORK = ['byte_scan','simd_dot','sexpr_parse','btree_ops']


def pin():
    available = os.sched_getaffinity(0)
    core = int(os.environ.get('CPU', min(available)))
    os.sched_setaffinity(0, {core})
    assert os.sched_getaffinity(0) == {core}
    print(f'CPU={core}',flush=True)


def checksum(name):
    source = (REF/(name+'.c')).read_text()
    return int(re.search(r'workload = .*UINT64_C\((0x[0-9a-f]+)\)',source).group(1),16)


def blade(name, expected=None):
    if not __debug__:
        raise RuntimeError('benchmark assertions must be enabled')
    expected = checksum(name) if expected is None else expected
    path = Path('build')/(name+'.elf')
    elf = path.read_bytes()
    assert len(elf) <= 8192 and elf.startswith(b'\x7fELF\x02\x01\x01')
    assert struct.unpack_from('<HH',elf,16) == (2,62)
    assert struct.unpack_from('<H',elf,56)[0] == 1
    assert struct.unpack_from('<II',elf,64) == (1,5)  # one RX PT_LOAD, no loader
    assert struct.unpack_from('<Q',elf,96)[0] == len(elf)
    samples = list(struct.iter_unpack('<QQ',subprocess.check_output([path],timeout=60)))
    assert len(samples) == 6
    for ns,h in samples:
        assert ns > 0 and h == expected, (name,hex(h),hex(expected))
    return statistics.median(ns for ns,_ in samples[1:])/1e6


def compare(name):
    result = {'workload':name, 'checksum':f'{checksum(name):016x}'}
    for key,flags in [('gcc_o3',['gcc','-O3']),('gcc_native',['gcc','-O3','-march=native']),
                      ('clang_o3',['clang','-O3'])]:
        path = Path('build')/(name+'.'+key)
        subprocess.run([*flags,'-static','-s','-std=c11','-Wall','-Wextra','-Werror',
                        REF/'main.c',REF/(name+'.c'),'-o',path],check=True)
        stats = json.loads(subprocess.check_output([path,name,key,'0','--json'],timeout=60))
        assert stats['checksum'] == result['checksum']
        result[key+'_ms'] = stats['runtime_ms']
        result[key+'_bytes'] = stats['binary_bytes']
    result['blade_ms'] = blade(name)
    result['blade_elf_bytes'] = (Path('build')/(name+'.elf')).stat().st_size
    result['ratio_vs_gcc'] = round(result['blade_ms']/result['gcc_o3_ms'],6)
    print(json.dumps(result),flush=True)


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('benchmark assertions must be enabled')
    pin()
    for item in WORK:
        compare(item)
