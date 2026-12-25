from hashlib import sha256 as reference
import struct
import subprocess as sp
from bench import BUILD, SHA_SOURCE, setup, emit, run
from mir import MIR, Block, le, lt
from quicksort import quicksort
from sha256 import sha256


def negative_controls():
    # Violations must produce a checked solver countermodel, not an error or timeout.
    bad = []
    m = MIR(56)
    region = m.region(0, 7, 8)
    v = m.const('AX', 7)
    m.load('DX', region, v)
    bad.append(m)
    m = MIR()
    m.advance('CX', m.const('AX', 0), -1)
    bad.append(m)
    m = MIR()
    m.shift('SHR', m.const('AX', 0, 32), 32)
    bad.append(m)
    m = MIR(128)
    m.region(0, 12, 8)
    m.region(64, 4, 8)
    bad.append(m)
    m = MIR()
    loop = Block('loop', ('AX',), lambda x: [le(0, x)])
    x, = m.start(loop)
    m.edge(loop, [x], decreases=[lt(x, x)])
    bad.append(m)
    for kernel in bad:
        r = sp.run([BUILD / 'proof'], input=''.join(kernel.obligations()),
                   capture_output=True, text=True, timeout=5)
        if r.returncode != 1 or 'solver verdict 1' not in r.stderr:
            raise AssertionError(r)
    stale = m.const('CX', 1)
    m.const('CX', 5)
    try:
        m.copy('SI', stale)
    except ValueError as e:
        if 'clobbered operand' not in str(e):
            raise
    else:
        raise AssertionError('accepted stale SSA reference')
    print('negative_controls=6')


def differential(enc):
    mask = (1 << 64) - 1
    cases = [[], [7], [mask, 0], list(range(20)), list(reversed(range(21))),
             [9] * 75, [0, mask, 42, 1 << 63, 0, 99] * 30, list(range(300))]
    for values in cases:
        h = 0
        for x in sorted(values):
            h = ((h ^ x) * 1099511628211) & mask
        n = len(values)
        exe = emit(enc, quicksort(n), n, True, fixture=values, test=True)
        run(exe, n, struct.pack('<Q', h))
    print(f'quicksort_cases={len(cases)}')
    sizes = [0, 64, 128, 65536]
    for n in sizes:
        digest = reference(bytes(i & 255 for i in range(n))).digest()
        expected = struct.pack('<8I', *struct.unpack('>8I', digest))
        exe = emit(enc, sha256(n, SHA_SOURCE), n, False, test=True)
        run(exe, n, expected)
    print(f'sha256_cases={len(sizes)}')


if __name__ == '__main__':
    encoder = setup()
    negative_controls()
    differential(encoder)
