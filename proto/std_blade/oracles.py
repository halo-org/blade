"""Exercise the parsed functions, including every pre/postcondition and loop invariant."""
from hashlib import sha256
from itertools import product, combinations_with_replacement
from random import Random

from contracts import compress
from ctcheck import constant_time

VECTORS = {
    b'': 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855',
    b'abc': 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad',
    b'abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq':
        '248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1',
    (b'abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmno'
     b'ijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu'):
        'cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1',
}


def test(p):
    from validate import Frame, MAX, check, parse
    rng = Random(123)
    passed = 0

    def expect(cond):
        nonlocal passed
        check(cond, f'oracle {passed+1}')
        passed += 1

    def reject(fn, *args):
        try:
            fn(*args)
        except ValueError:
            return
        raise ValueError('invalid input accepted')

    for bad in ['(module x', '(module x))', '()','(module x ; comment)',
                '(module x // comment)', '(module x (* text *)) #', '(module x 01)']:
        reject(parse, bad)
    for leak in [['when', 'flag', ['body']], ['put', 'mem', 'yes', 0],
                 ['let', 'x', ['at', 'mem', 'no']], ['let', 'x', ['>>', 1, 'yes']]]:
        changed = dict(p.functions)
        changed['ct_select'] = p.functions['ct_select'][:-1] + [['body', leak]]
        reject(constant_time, changed, 'ct_select')
    for n in [4097, 5000]:
        reject(p.run, 'sha256', [0]*n, [0]*32)
    reject(p.run, 'sha256', [0], [0]*31)
    reject(p.run, 'compress', [0]*8, [0]*63)
    reject(p.run, 'compress', [1 << 32]*8, [0]*64)
    reject(p.run, 'binary_search', [2, 1], 1)
    reject(p.run, 'quicksort', [1]*129)
    reject(p.run, 'push', [65] + [0]*65, 0)
    reject(p.run, 'slab_free', [], 1)
    alias = [0]*8
    reject(p.run, 'checked_copy', alias, alias)

    edges = [0, 1, 2**32-1, 2**32, 2**63-1, 2**63, MAX-1, MAX]
    for a, b in product(edges, repeat=2):
        traces = [[], []]
        for flag in (False, True):
            expect(p.run('ct_select', flag, a, b, trace=traces[flag]) == (a if flag else b))
        expect(traces[0] == traces[1])
        expect(p.run('ct_min', a, b) == min(a, b))
        expect(p.run('ct_max', a, b) == max(a, b))
    for n in (0, 1, 16, 63, 64, 4096):
        data = list(rng.randbytes(n))
        trace = []
        expect(p.run('ct_memeq', data, data, trace=trace))
        expect(not p.run('ct_memeq', data, data[:-1] if n else [0]))
        for pos in (range(n) if n < 128 else [0, n//2, n-1]):
            other, mismatch = data.copy(), []
            other[pos] ^= 255
            expect(not p.run('ct_memeq', data, other, trace=mismatch) and trace == mismatch)

    for msg, digest in VECTORS.items():
        out = [0]*32
        p.run('sha256', list(msg), out)
        expect(bytes(out).hex() == digest)
    for size in [1, 7, 55, 56, 57, 63, 64, 65, 119, 120, 127, 128, 129, 4087, 4088, 4096]:
        traces = []
        for msg in [rng.randbytes(size), bytes(size)]:
            out, trace = [0]*32, []
            call = Frame(p, 'sha256', (list(msg), out), trace)
            call.run()
            traces.append(trace)
            expect(bytes(out) == sha256(msg).digest())
            expect(call.steps == 875 + 17864*((size+72)//64) - 8*size)
        expect(traces[0] == traces[1])
    for _ in range(8):
        state = [rng.getrandbits(32) for _ in range(8)]
        block = list(rng.randbytes(64))
        expected = compress(state, block)
        p.run('compress', state, block)
        expect(state == expected)
    expect(p.peak['sha256'] == (1129331, 1368) and p.peak['compress'] == (16256, 1176))

    used = [0]
    for page in range(64):
        expect(p.run('slab_alloc', used) == ('Allocated', page) and used == [(2 << page)-1])
    expect(p.run('slab_alloc', used) == ('Full',) and used == [MAX])
    for page in range(64):
        expect(p.run('slab_free', used, page) and used == [MAX ^ (1 << page)])
        expect(not p.run('slab_free', used, page))
        expect(p.run('slab_alloc', used) == ('Allocated', page) and used == [MAX])
    for page in [64, 65, MAX]:
        expect(not p.run('slab_free', used, page) and used == [MAX])

    ring = [MAX]*66
    p.run('ring_init', ring)
    expect(ring[:2] == [0, 0])
    for head, count in product(range(64), range(65)):
        data = [head, count] + list(range(64))
        ring = data.copy()
        expect(p.run('push', ring, MAX) == (count != 64))
        if count == 64:
            expect(ring == data)
        else:
            expect(ring[2 + (head+count)%64] == MAX)
        ring = data.copy()
        expect(p.run('pop', ring) == (('Value', head) if count else ('Empty',)))
        expect(ring[:2] == ([(head+1)%64, count-1] if count else data[:2]))

    for n, m in product([0, 1, 7, 8, 4096], repeat=2):
        source, dest = list(rng.randbytes(n)), [42]*m
        expect(p.run('checked_copy', dest, source) == (n <= m))
        expect(dest == (source + [42]*(m-n) if n <= m else [42]*m))
    for n in range(7):
        for xs in combinations_with_replacement([0, 1, 3, MAX], n):
            for key in [0, 1, 2, 3, MAX]:
                r = p.run('binary_search', list(xs), key)
                expect((r[0] == 'Found' and xs[r[1]] == key) if key in xs else r == ('Missing',))
        for xs in product([0, 1, MAX], repeat=n):
            a = list(xs)
            p.run('quicksort', a)
            expect(a == sorted(xs))
    def balanced(lo, hi):
        if lo == hi:
            return []
        pivot = (lo+hi)//2
        right = balanced(pivot+1, hi)
        return balanced(lo, pivot) + right[-1:] + right[:-1] + [pivot]

    for a in [balanced(0, 127), list(range(128)), list(reversed(range(128))), [1]*128,
              [rng.getrandbits(64) for _ in range(128)], edges]:
        before = a.copy()
        p.run('quicksort', a)
        expect(a == sorted(before))
    check(all(steps and stack for steps, stack in p.peak.values()), 'unexecuted function')
    return passed
