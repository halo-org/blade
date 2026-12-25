"""Run canonical Core library bodies and their contracts against oracles.

Source trace tests compare executed control and symbolic array addresses.
Neither these tests nor the audit gate prove the 'by' hints or CPU timing.
"""
from array import array
from collections import deque
import ctypes as c
from hashlib import sha256
from itertools import product
import os
from pathlib import Path
from random import Random
import struct
import subprocess
import tempfile

from grammar_examples import read, ops, K
from native_cli import Blade

if not __debug__:
    raise RuntimeError('Tests require Python assertions')

STD = Path(__file__).resolve().parents[1] / 'src/std'
MASK = (1 << 64) - 1
functions = {}
constants = {'true': True, 'false': False, 'unit': None}
checks = 0


def expect(ok):
    global checks
    assert ok, f'oracle {checks + 1}'
    checks += 1


def check_sources():
    paths = sorted(STD.glob('*.blade'))
    assert {p.stem for p in paths} == {'linux', 'ct', 'sha256', 'slab', 'ring', 'sort'}
    # Includes byte-exact fmt, Core, public specs, and transitive trust.
    with tempfile.TemporaryDirectory() as tmp:
        blade = Blade(tmp)
        blade.canonical(paths)
        view = blade.run('audit', *paths).decode()
        audit = b''.join(blade.headers(p) for p in paths)
    assert view.count('(axiom ') == 8 and '(external ' not in view
    trust, = [line.split()[2:] for line in view.splitlines() if line.startswith('trust Linux ')]
    assert len(trust) == 8 and 'Linux.linux_x86_64' in trust
    for path in paths:
        _, module, _, _, *decls = read(path)
        assert module.lower() == path.stem
        for decl in decls:
            if decl[0] == 'fn':
                assert [part[0] for part in decl[-3:]] == ['spec', 'proof', 'body']
                if module in ('Ct', 'Sha256'):
                    assert ['meta', 'ct', 'true'] in decl
                functions[module + '.' + decl[1]] = decl
            if decl[0] == 'const':
                value = decl[-1]
                if isinstance(value, list):
                    assert value[0] == 'u32s'
                    value = tuple(value[1:])
                assert decl[1] not in constants
                constants[decl[1]] = value
        if module == 'Linux':
            axioms = {d[1]: d for d in decls if d[0] == 'axiom'}
            for op, nr in numbers.items():
                ax = 'sys_' + op
                assert ['nr', nr] in axioms[ax] and ['depends', 'linux_x86_64'] in axioms[ax]
                assert ['by', 'trust', ax] in functions['Linux.' + op][-2]
                assert f'Linux.{ax}' in trust and f'(axiom {ax} ' in view
    assert constants['K'] == K
    assert audit.count(b'(fn ') == audit.count(b'(spec') == len(functions)
    print(f'std_modules_count={len(paths)} audit_gate_pass=1 '
          f'total_std_loc={sum(len(p.read_bytes().splitlines()) for p in paths)} '
          f'spec_audit_lines={len(audit.splitlines())} public_view_lines={len(view.splitlines())}')


# Independent round trace for the compression loop invariants. K is derived
# from the fractional cube roots of primes in the main tests.
def compression(state, block):
    mask = (1 << 32) - 1

    def rot(x, n):
        return ((x << (32-n)) | (x >> n)) & mask

    w = list(struct.unpack('>16I', block))
    for i in range(16, 64):
        x, y = w[i-15], w[i-2]
        lo = rot(x, 7) ^ rot(x, 18) ^ (x >> 3)
        hi = rot(y, 17) ^ rot(y, 19) ^ (y >> 10)
        w.append((w[i-16] + lo + w[i-7] + hi) & mask)
    rounds = [tuple(state)]
    for k, x in zip(K, w, strict=True):
        a, b, c0, d, e, f, g, h = rounds[-1]
        q = h + (rot(e, 6) ^ rot(e, 11) ^ rot(e, 25)) + ((e & f) | (~e & g)) + k + x
        p = (rot(a, 2) ^ rot(a, 13) ^ rot(a, 22)) + ((a & b) | (c0 & (a | b)))
        rounds.append(((p+q) & mask, a, b, c0, (d+q) & mask, e, f, g))
    return w, rounds, [(a+b) & mask for a, b in zip(state, rounds[-1])]


libc = c.CDLL(None, use_errno=True)
libc.syscall.restype = c.c_long
numbers = {'read': 0, 'write': 1, 'openat': 257, 'close': 3, 'mmap': 9,
           'munmap': 11, 'exit_group': 231}
maps, fds, calls = {}, set(), []


def ptr(buffer):
    return c.addressof(c.c_ubyte.from_buffer(buffer)) if buffer else 0


def syscall(name, params, number, *args):
    # Only call the expected kernel operation on the test-owned objects.
    assert number == numbers[name.split('.')[1]]
    if number in (0, 1):
        fd, buffer, n = params
        assert args == (fd, ptr(buffer), n) and n <= len(buffer)
        assert fd == MASK or fd in fds
    elif number == 257:
        fd, path, flags, mode = params
        assert args == (fd, ptr(path), flags, mode) and path[-1] == 0
    elif number == 9:
        assert args == (0, params[0], 3, 0x22, MASK, 0) and 0 < params[0] <= 8193
    else:
        assert args == params
        if number == 11:
            assert maps[args[0]] == args[1]
        if number == 3:
            assert args[0] in fds
    calls.append(number)
    rc = libc.syscall(number, *map(c.c_ulong, args))
    if rc == -1:
        return (-c.get_errno()) & MASK
    if number == 9:
        maps[rc] = args[1]
    if number == 11:
        del maps[args[0]]
    if number == 257:
        fds.add(rc)
    if number == 3:
        fds.remove(args[0])
    return rc


def put(a, i, x):
    assert 0 <= i < len(a)
    a[i] = x


primitives = dict(ops)
primitives.update({
    '>': lambda x, y: x > y, '>=': lambda x, y: x >= y, '/': int.__floordiv__, '%': int.__mod__,
    'sub64': lambda x, y: (x-y) & MASK, 'u8': int, 'zeros8': bytearray, 'u32s': lambda *x: list(x),
    'put': put, 'all_lt': lambda a, i, j, p: all(x < p for x in a[i:j]),
    'all_ge': lambda a, i, j, p: all(x >= p for x in a[i:j]), 'absent': lambda a, x: x not in a,
    'no_index_overflow': lambda n: n+1 <= MASK,
    'sha256.digest': lambda data: sha256(data).digest(), 'disjoint': lambda x, y: x is not y,
    'Ok': lambda x: (0, x), 'Err': lambda x: (1, x), 'payload': lambda r: r[1],
    'is_err': lambda r: r[0] == 1, 'is_ok': lambda r: r[0] == 0,
    'readable': lambda p, n: n <= len(p), 'writable': lambda p, n: n <= len(p),
    'ptr': ptr,
    'nul_terminated': lambda p: len(p) > 0 and p[-1] == 0,
    'preserved_suffix': lambda old, new, n: old[n:] == new[n:],
    'exclusive_close': fds.__contains__, 'owned_fd': fds.__contains__, 'closed': lambda fd: fd not in fds,
    'mapping': lambda p, n: maps.get(p) == n and p % 4096 == 0,
    'exclusive_mapping': lambda p, n: maps.get(p) == n, 'unmapped': lambda p, n: p not in maps,
})


def occupied(used, i):
    return 0 <= i < 64 and bool(used[0] & (1 << i))


def first_free(used):
    return next((('Allocated', i) for i in range(64) if not occupied(used, i)), ('Full',))


def fifo(r):
    return [r[2 + (r[0]+i) % 64] for i in range(r[1])]


def range_permutation(old, a, i, j):
    return old[:i] == a[:i] and old[j:] == a[j:] and sorted(old[i:j]) == sorted(a[i:j])


def sort_window(old, a, start, lo, hi, end):
    return (start <= lo <= hi <= end and range_permutation(old, a, start, end)
            and a[start:lo] + sorted(a[lo:hi]) + a[hi:end] == sorted(old[start:end]))


def partition(a, lo, left, scan, right, hi, pivot):
    return (lo <= left <= scan <= right <= hi <= len(a)
            and pivot in a[lo:hi]
            and all(x < pivot for x in a[lo:left])
            and all(x == pivot for x in a[left:scan])
            and all(x > pivot for x in a[right:hi]))


primitives.update({
    '<<': int.__lshift__, 'first_free': first_free, 'allocated': occupied,
    'disjoint_page': lambda s, r: r == ('Full',) or not occupied(s, r[1]),
    'reserve': lambda s, r: s if r == ('Full',) else [s[0] + (1 << r[1])],
    'release': lambda s, p: [s[0] - (1 << p)] if occupied(s, p) else s,
    'occupied_prefix': lambda mask, i: mask % (1 << i) == (1 << i)-1,
    'ring_valid': lambda r: len(r) == 66 and 0 <= r[0] < 64 and 0 <= r[1] <= 64,
    'fifo': fifo, 'first': lambda a: ('Value', a[0]) if a else ('Empty',),
    'take': lambda a, n: a[:n], 'drop': lambda a, n: a[n:], 'append': lambda a, v: a+[v],
    'sorted_range': lambda a, i, j: sorted(a[i:j]) == a[i:j],
    'range_permutation': range_permutation, 'sort_window': sort_window, 'partition': partition,
    'Value': lambda v: ('Value', v), 'Empty': lambda: ('Empty',),
    'Allocated': lambda i: ('Allocated', i), 'Full': lambda: ('Full',),
})

class Return(Exception):
    pass


def run(name, *args, trace=None):
    """Execute the parsed library subset. Ghost checks never enter the trace."""
    form = functions[name]
    env = dict(zip((p[0] for p in form[2][1:]), args, strict=True))
    old = {k: v.copy() if isinstance(v, (list, bytearray)) else v for k, v in env.items()}
    env.update(constants)
    module = name.split('.')[0]
    if name == 'Sha256.compress':
        schedule, rounds, expected = compression(*args)
    if name == 'Ct.ct_eq_bytes':
        same = next((i for i, (a, b) in enumerate(zip(*args)) if a != b), len(args[0]))

    def expr(x, ghost=False):
        if isinstance(x, int):
            return x
        if isinstance(x, str):
            return env[x]
        op = x[0]
        if op == 'public':
            return x[1] in (['len', 'x'], ['len', 'y'], ['len', 'input'])
        if op == 'old':
            assert ghost
            return old[x[1]]
        if op.startswith('sha256.') or op == 'prefix_eq':
            assert ghost, 'oracle invoked by executable code'
        if op in ('or', 'and'):
            left = expr(x[1], ghost)
            if trace is not None and not ghost:
                trace.extend((id(x), left))
            if bool(left) == (op == 'or'):
                return left
            return expr(x[2], ghost)
        vals = [expr(e, ghost) for e in x[1:]]
        # Each AST site has a fixed named base in these CT routines. Pair
        # it with the actual index, not the data read or written there.
        if trace is not None and not ghost and op in ('at', 'put', 'be32'):
            trace.extend((id(x), vals[1]))
        if op.startswith('syscall'):
            assert not ghost and module == 'Linux' and len(vals) == int(op[-1])+1
            return syscall(name, args, *vals)
        if op == 'sha256.schedule_prefix':
            return vals[0][:vals[2]] == schedule[:vals[2]]
        if op == 'sha256.round_state':
            return tuple(vals[3:]) == rounds[vals[2]]
        if op == 'sha256.compress':
            return expected
        if op == 'prefix_eq':
            return vals[2] <= same
        target = module + '.' + op
        if target in functions:
            assert not ghost
            if target == name:
                assert 2 * (vals[2] - vals[1]) < args[2] - args[1]
            if trace is not None:
                assert ['meta', 'ct', 'true'] in functions[target]
            return run(target, *vals, trace=trace)
        if op in ('>>', '<<'):
            assert 0 <= vals[1] < 64
        value = primitives[op](*vals)
        if isinstance(value, int):
            assert 0 <= value <= (255 if op == 'u8' else MASK), x
        return value

    def verify(clause):
        assert all(expr(x, True) for x in clause[1:]), (name, clause)

    def block(body):
        for stmt in body[1:]:
            op, *a = stmt
            if op == 'return':
                raise Return(expr(a[0]))
            if op == 'put':
                expr(stmt)
            elif op in ('var', 'let', 'set!'):
                env[a[0]] = expr(a[-1])
            elif op == 'call':
                expr(a)
            elif op == 'assert':
                verify(stmt)
            elif op in ('if', 'when'):
                test = expr(a[0])
                if trace is not None:
                    trace.extend((id(stmt), test))
                if test:
                    block(a[1])
                elif op == 'if':
                    block(a[2])
            elif op == 'for':
                start, end = expr(a[1]), expr(a[2])
                if trace is not None:
                    trace.extend((id(stmt), start, end))
                for i in range(start, end+1):
                    env[a[0]] = i
                    verify(a[3])
                    if i < end:
                        block(a[4])
            elif op == 'while':
                while True:
                    verify(a[1])
                    test = expr(a[0])
                    if trace is not None:
                        trace.extend((id(stmt), test))
                    if not test:
                        break
                    measure = expr(a[2][1], True)
                    block(a[3])
                    assert expr(a[2][1], True) < measure
            else:
                raise ValueError(op)

    spec = form[-3]
    if len(spec) == 3:
        verify(spec[1])
    try:
        block(form[-1])
    except Return as ret:
        env['result'] = ret.args[0]
        verify(spec[-1])
        return env['result']
    raise AssertionError('missing return: ' + name)


def check_linux():
    assert os.uname().machine == 'x86_64' and os.sysconf('SC_PAGESIZE') == 4096
    for e in range(1, 4096):
        expect(run('Linux.decode', (-e) & MASK) == (1, e))
    expect(run('Linux.decode', MASK-4095) == (0, MASK-4095))
    expect(run('Linux.mmap', 0) == run('Linux.munmap', 1, 1) == (1, 22))
    expect(run('Linux.read', MASK, bytearray(1), 2) == (1, 22))
    expect(run('Linux.write', MASK, bytearray(1), 2) == (1, 22))
    for p in (bytearray(), bytearray(b'abc')):
        expect(run('Linux.openat', MASK, p, 0, 0) == (1, 22))
    expect(not calls)
    expect(run('Linux.read', MASK, bytearray(1), 1) == (1, 9))
    with tempfile.TemporaryDirectory() as tmp:
        path = bytearray(os.fsencode(tmp + '/data') + b'\0')
        source = bytearray(b'blade\x00linux')
        dest = bytearray(b'X' * 32)
        flags = os.O_CREAT | os.O_EXCL | os.O_WRONLY
        err, fd = run('Linux.openat', (-100) & MASK, path, flags, 0o600)
        expect(not err and run('Linux.write', fd, source, len(source)) == (0, len(source)))
        expect(run('Linux.close', fd) == (0, 0))
        err, fd = run('Linux.openat', (-100) & MASK, path, os.O_RDONLY, 0)
        expect(not err and run('Linux.read', fd, dest, len(dest)) == (0, len(source)))
        expect(dest == source + bytearray(b'X' * (len(dest)-len(source))))
        expect(run('Linux.read', fd, dest, 1) == (0, 0))
        expect(run('Linux.close', fd) == (0, 0) and not fds)
    child = os.fork()
    if not child:
        run('Linux.exit_group', 0x12a)
        os._exit(1)
    expect(os.waitstatus_to_exitcode(os.waitpid(child, 0)[1]) == 42)
    for n in (1, 4095, 4096, 8193):
        err, address = run('Linux.mmap', n)
        expect(not err and c.string_at(address, n) == bytes(n))
        c.memset(address, 0x5a, n)
        expect(run('Linux.munmap', address, n) == (0, 0) and not maps)


VECTORS = {
    b'': 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855',
    b'abc': 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad',
    b'abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq':
        '248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1',
    (b'abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmno'
     b'ijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu'):
        'cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1',
}


def check_slab(rng):
    used = [0]
    for i in range(64):
        expect(run('Slab.slab_alloc', used) == ('Allocated', i) and used == [(2 << i) - 1])
    expect(run('Slab.slab_alloc', used) == ('Full',) and used == [MASK])
    pages = list(range(64))
    rng.shuffle(pages)
    for i in pages:
        expect(run('Slab.slab_free', used, i))
        expect(not run('Slab.slab_free', used, i))
    expect(used == [0])
    for i in range(64):
        expect(run('Slab.slab_alloc', used) == ('Allocated', i))
    for i in (64, 65, MASK):
        expect(not run('Slab.slab_free', used, i) and used == [MASK])
    for _ in range(128):
        i = rng.randrange(64)
        expect(run('Slab.slab_free', used, i) and used == [MASK ^ (1 << i)])
        expect(run('Slab.slab_alloc', used) == ('Allocated', i) and used == [MASK])


def check_ring(rng):
    # Every valid head/occupancy combination, including all wrap points.
    for head, count in product(range(64), range(65)):
        ring = [head, count, *range(64)]
        before = ring.copy()
        expect(run('Ring.push', ring, MASK) == (count < 64))
        if count == 64:
            expect(ring == before)
        else:
            expect(ring[2 + (head+count) % 64] == MASK)
        expect(run('Ring.pop', before) == (('Value', head) if count else ('Empty',)))
        expect(before[:2] == ([(head+1) % 64, count-1] if count else [head, 0]))
    ring = [MASK] * 66
    run('Ring.ring_init', ring)
    reference = deque()
    for _ in range(1024):
        if rng.randrange(2):
            value = rng.getrandbits(64)
            expect(run('Ring.push', ring, value) == (len(reference) < 64))
            if len(reference) < 64:
                reference.append(value)
        else:
            expect(run('Ring.pop', ring) == (('Value', reference.popleft()) if reference else ('Empty',)))
    expect(fifo(ring) == list(reference))


def check_rejections():
    # Bad calls must fail their preconditions, not accidentally return a
    # plausible result or reach a failing operation in the body.
    for name, args in (
        ('Slab.slab_free', ([], 0)),
        ('Ring.push', ([64, 0] + [0]*64, 1)),
        ('Ring.pop', ([0, 65] + [0]*64,)),
        ('Ct.ct_select_u64', (2, 10, 12)),
        ('Ct.ct_eq_bytes', (b'123', b'12')),
        ('Sha256.digest', (bytes(65537), bytearray(32))),
        ('Sort.binary_search', ([2, 1], 1)),
        ('Sort.quicksort', ([0] * 1025,)),
    ):
        try:
            run(name, *args)
        except AssertionError as exc:
            expect(exc.args == ((name, functions[name][-3][1]),))
        else:
            raise AssertionError('accepted invalid call: ' + name)


def check_ct(rng):
    words = [0, 1, MASK, MASK-1, 1 << 63, (1 << 63)-1]
    for x, y in product(words + [rng.getrandbits(64) for _ in range(24)], repeat=2):
        trace = array('Q')
        expect(run('Ct.ct_min_u64', x, y, trace=trace) == min(x, y))
        expect(run('Ct.ct_max_u64', x, y, trace=trace) == max(x, y))
        expect(run('Ct.ct_select_u64', 0, x, y, trace=trace) == y)
        expect(run('Ct.ct_select_u64', 1, x, y, trace=trace) == x)
        expect(not trace)
    for n in (0, 1, 7, 64, 255, 1024, 65536):
        x = rng.randbytes(n)
        trace = array('Q')
        expect(run('Ct.ct_eq_bytes', x, x, trace=trace) == 1)
        for i in {0, n//2, n-1} if n else ():
            y = bytearray(x)
            y[i] ^= 255
            other = array('Q')
            expect(run('Ct.ct_eq_bytes', x, y, trace=other) == 0 and other == trace)


def check_sha(rng):
    for msg, digest in VECTORS.items():
        out = bytearray(32)
        run('Sha256.digest', msg, out)
        expect(out.hex() == digest)
    for _ in range(8):
        state, block = [rng.getrandbits(32) for _ in range(8)], rng.randbytes(64)
        expected = compression(state, block)[2]
        run('Sha256.compress', state, block)
        expect(state == expected)
    for n in (0, 1, 3, 55, 56, 57, 63, 64, 65, 119, 120, 127, 128, 129, 257, 4096, 65536):
        traces = []
        for data in (rng.randbytes(n), bytes(n)):
            out, trace = bytearray(32), array('Q')
            run('Sha256.digest', data, out, trace=trace)
            expect(out == sha256(data).digest())
            traces.append(trace)
        expect(traces[0] == traces[1] and len(traces[0]) > 0)


def check_sort(rng):
    def case(values):
        a = list(values)
        run('Sort.quicksort', a)
        expected = sorted(values)
        expect(a == expected)
        for key in (0, 1, 2, 3, 0xffffffff):
            pos = expected.index(key) if key in expected else len(a)
            expect(run('Sort.binary_search', a, key) == pos)

    for size in range(7):
        for xs in product(range(3), repeat=size):
            case(xs)
    case(range(128))
    case(range(128, 0, -1))
    case([3] * 1024)
    case([rng.getrandbits(32) for _ in range(1024)])


if __name__ == '__main__':
    check_sources()
    rng = Random(103)
    check_linux()
    check_rejections()
    check_ct(rng)
    check_slab(rng)
    check_ring(rng)
    check_sort(rng)
    check_sha(rng)
    print(f'oracle_checks_passed={checks}')
