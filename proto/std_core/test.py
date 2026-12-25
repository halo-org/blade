"""Run the actual S1 bodies, invariants and contracts; not a proof checker."""
from array import array
import ctypes as c
from hashlib import sha256
from itertools import product
import os
from pathlib import Path
from random import Random
import struct
import subprocess
import sys
import tempfile

if not __debug__:
    raise RuntimeError('Tests require Python assertions')

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'test'))
from grammar_examples import read, ops, K, IV

MASK = (1 << 64) - 1
modules, functions = {}, {}
constants = {'true': True, 'false': False, 'unit': None}


def check_sources(paths):
    def s1(action, *files):
        return subprocess.check_output([ROOT / 'grammar/tool/s1', action, *files])

    s1('core', *paths)
    s1('check', *paths)
    for path in paths:
        assert s1('fmt', path) == path.read_bytes(), path
        form = read(path)
        module = form[1]
        modules[module] = form
        for decl in form[4:]:
            if decl[0] == 'fn':
                assert decl[-3][0] == 'spec' and decl[-2][0] == 'proof'
                if module in ('Ct', 'Sha256'):
                    assert ['meta', 'ct', 'true'] in decl
                functions[module + '.' + decl[1]] = decl
            if decl[0] == 'const':
                value = decl[-1]
                if isinstance(value, list):
                    assert value[0] == 'u32s'
                    value = tuple(value[1:])
                constants[decl[1]] = value
    assert set(modules) == {'Linux', 'Arena', 'Ct', 'Sort', 'Sha256'}
    assert len(functions) == 20 and 'Sort.swap' in functions
    assert constants['K'] == K
    audit = s1('audit', *paths)
    assert audit.count(b'(fn ') == audit.count(b'(spec') == len(functions)
    assert audit.count(b'(axiom ') == 8 and b'(body' not in audit and b'(proof' not in audit
    print(f'modules_count={len(paths)} core_valid_count={len(paths)} canon_fmt_exact=1')
    print('total_loc=%d spec_audit_lines=%d' %
          (sum(len(p.read_bytes().splitlines()) for p in paths), len(audit.splitlines())))


# Independent round trace for the compression loop invariants. K and IV are
# derived from the fractional cube/square roots of primes in the main tests.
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


def syscall(name, number, *args):
    assert number == numbers[name.split('.')[1]]
    calls.append((number, args))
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


def pool_valid(pool):
    base, capacity = pool['base'], pool['capacity']
    return maps.get(base) == capacity and pool['used'] <= capacity and base + capacity <= MASK


def put(a, i, x):
    assert 0 <= i < len(a)
    a[i] = x


def window(a, start, n):
    assert 0 <= start <= start+n <= len(a)
    return a[start:start+n]


primitives = dict(ops)
primitives.update({
    '>': lambda x, y: x > y, '>=': lambda x, y: x >= y, '/': int.__floordiv__, '%': int.__mod__,
    'sub64': lambda x, y: (x-y) & MASK, 'u8': int, 'zeros8': bytearray, 'u32s': lambda *x: list(x),
    'put': put, 'window': window, 'all_lt': lambda a, i, j, p: all(x < p for x in a[i:j]),
    'all_ge': lambda a, i, j, p: all(x >= p for x in a[i:j]), 'absent': lambda a, x: x not in a,
    'no_index_overflow': lambda n: n+1 <= MASK,
    'sha256.digest': lambda data: sha256(data).digest(), 'disjoint': lambda x, y: x is not y,
    'Ok': lambda x: (0, x), 'Err': lambda x: (1, x), 'payload': lambda r: r[1],
    'is_err': lambda r: r[0] == 1, 'is_ok': lambda r: r[0] == 0,
    'readable': lambda p, n: n <= len(p), 'writable': lambda p, n: n <= len(p),
    'ptr': lambda p: c.addressof(c.c_ubyte.from_buffer(p)) if p else 0,
    'nul_terminated': lambda p: len(p) > 0 and p[-1] == 0,
    'preserved_suffix': lambda old, new, n: old[n:] == new[n:],
    'exclusive_close': fds.__contains__, 'owned_fd': fds.__contains__, 'closed': lambda fd: fd not in fds,
    'mapping': lambda p, n: maps.get(p) == n and p % 4096 == 0,
    'exclusive_mapping': lambda p, n: maps.get(p) == n, 'unmapped': lambda p, n: p not in maps,
    'valid_pool': pool_valid,
})


class Return(Exception):
    pass


def run(name, *args, trace=None):
    form = functions[name]
    env = dict(zip((p[0] for p in form[2][1:]), args, strict=True))
    old = {k: v.copy() if isinstance(v, (dict, list)) else list(v) if isinstance(v, memoryview)
           else bytes(v) if isinstance(v, bytearray) else v for k, v in env.items()}
    env.update(constants)
    module = name.split('.')[0]
    if name == 'Sha256.compress':
        schedule, rounds, expected = compression(*args)
    if name == 'Ct.ct_eq_bytes':
        same = next((i for i, (a, b) in enumerate(zip(*args)) if a != b), len(args[0]))

    def expr(x):
        if isinstance(x, int):
            return x
        if isinstance(x, str):
            return env[x]
        op = x[0]
        if op == 'public':
            return x[1] in (['len', 'x'], ['len', 'input'])
        if op == 'old':
            return old[x[1]]
        if op == 'field':
            return expr(x[1])[x[2]]
        if op == 'or':
            return expr(x[1]) or expr(x[2])
        if op == 'and':
            return expr(x[1]) and expr(x[2])
        vals = [expr(e) for e in x[1:]]
        if trace is not None and op in ('at', 'put', 'be32'):
            trace.append((op, x[1], vals[1]))
        if op.startswith('syscall'):
            assert len(vals) == int(op[-1])+1
            return syscall(name, *vals)
        if op == 'sha256.schedule_prefix':
            return vals[0][:vals[2]] == schedule[:vals[2]]
        if op == 'sha256.round_state':
            return tuple(vals[3:]) == rounds[vals[2]]
        if op == 'sha256.compress':
            return expected
        if op == 'prefix_eq':
            return vals[2] <= same
        target = op if '.' in op else module + '.' + op
        if target in functions:
            if target == name:
                assert len(vals[0]) < len(args[0])
            return run(target, *vals, trace=trace)
        if op == '>>':
            assert 0 <= vals[1] < 64
        value = primitives[op.removeprefix('Linux.')](*vals)
        if isinstance(value, int):
            assert 0 <= value <= (255 if op == 'u8' else MASK), x
        return value

    def block(body):
        for op, *a in body[1:]:
            if op == 'return':
                raise Return(expr(a[0]))
            elif op == 'put':
                expr([op, *a])
            elif op == 'set!' and isinstance(a[0], list):
                field, obj, key = a[0]
                assert field == 'field'
                expr(obj)[key] = expr(a[1])
            elif op in ('var', 'let', 'set!'):
                env[a[0]] = expr(a[-1])
            elif op == 'call':
                expr(a)
            elif op == 'assert':
                assert expr(a[0])
            elif op in ('if', 'when'):
                test = expr(a[0])
                if trace is not None:
                    trace.append((op, test))
                if test:
                    block(a[1])
                elif op == 'if':
                    block(a[2])
            elif op == 'for':
                start, end = expr(a[1]), expr(a[2])
                if trace is not None:
                    trace.append((op, start, end))
                for i in range(start, end+1):
                    env[a[0]] = i
                    assert all(map(expr, a[3][1:])), a[3]
                    if i < end:
                        block(a[4])
            elif op == 'while':
                while True:
                    assert all(map(expr, a[1][1:]))
                    if not expr(a[0]):
                        break
                    measure = expr(a[2][1])
                    block(a[3])
                    assert expr(a[2][1]) < measure
            else:
                raise ValueError(op)

    spec = form[-3]
    assert all(map(expr, spec[1][1:])), name
    try:
        block(form[-1])
    except Return as ret:
        env['result'] = ret.args[0]
        assert all(map(expr, spec[2][1:])), name
        return env['result']
    raise AssertionError('missing return: ' + name)


def test_linux():
    assert os.uname().machine == 'x86_64' and os.sysconf('SC_PAGESIZE') == 4096
    axioms = {a[1]: a for a in modules['Linux'][4:] if a[0] == 'axiom'}
    for op, nr in numbers.items():
        assert ['nr', nr] in axioms['sys_' + op]
    for e in range(1, 4096):
        assert run('Linux.decode', (-e) & MASK) == (1, e)
    assert run('Linux.decode', MASK-4095) == (0, MASK-4095)
    assert run('Linux.mmap', 0) == run('Linux.munmap', 1, 1) == (1, 22)
    assert run('Linux.read', MASK, bytearray(1), 2) == (1, 22)
    assert run('Linux.write', MASK, bytearray(1), 2) == (1, 22)
    for p in (bytearray(), bytearray(b'abc')):
        assert run('Linux.openat', MASK, p, 0, 0) == (1, 22)
    assert not calls
    assert run('Linux.read', MASK, bytearray(1), 1) == (1, 9)
    with tempfile.TemporaryDirectory() as tmp:
        path = bytearray(os.fsencode(tmp + '/data') + b'\0')
        source = bytearray(b'blade\x00linux')
        dest = bytearray(b'X' * 32)
        flags = os.O_CREAT | os.O_EXCL | os.O_WRONLY
        err, fd = run('Linux.openat', (-100) & MASK, path, flags, 0o600)
        assert not err and run('Linux.write', fd, source, len(source)) == (0, len(source))
        assert run('Linux.close', fd) == (0, 0)
        err, fd = run('Linux.openat', (-100) & MASK, path, os.O_RDONLY, 0)
        assert not err and run('Linux.read', fd, dest, len(dest)) == (0, len(source))
        assert dest == source + bytearray(b'X' * (len(dest)-len(source)))
        assert run('Linux.read', fd, dest, 1) == (0, 0)
        assert run('Linux.close', fd) == (0, 0) and not fds
    child = os.fork()
    if not child:
        run('Linux.exit_group', 0x12a)
        os._exit(1)
    assert os.waitstatus_to_exitcode(os.waitpid(child, 0)[1]) == 42


def test_arena():
    pool = dict(base=0, used=0, capacity=0)
    assert run('Arena.create', pool, 0) == (1, 22)
    assert run('Arena.create', pool, MASK)[0] == 1
    for capacity in (1, 4095, 4096, 8193):
        err, base = run('Arena.create', pool, capacity)
        assert not err and c.string_at(base, capacity) == bytes(capacity)
        used = 0
        while used < capacity:
            count = min(1 + (used * 7) % 97, capacity-used)
            assert run('Arena.alloc', pool, count) == (0, base+used)
            c.memset(base+used, 0x5a, count)
            used += count
            assert run('Arena.remaining', pool) == capacity-used
            assert run('Arena.alloc', pool, MASK) == (1, 12)
        assert c.string_at(base, capacity) == b'Z'*capacity
        assert run('Arena.alloc', pool, 1) == (1, 12)
        assert run('Arena.destroy', pool) == (0, 0) and not maps


def test_ct(rng):
    words = [0, 1, MASK, MASK-1, 1 << 63, (1 << 63)-1]
    for x, y in product(words + [rng.getrandbits(64) for _ in range(24)], repeat=2):
        trace = []
        assert run('Ct.ct_min_u64', x, y, trace=trace) == min(x, y)
        assert run('Ct.ct_select_u64', 0, x, y, trace=trace) == y
        assert run('Ct.ct_select_u64', 1, x, y, trace=trace) == x
        assert not trace
    for n in (0, 1, 7, 64, 255, 1024):
        x = rng.randbytes(n)
        trace = []
        assert run('Ct.ct_eq_bytes', x, x, trace=trace) == 1
        for i in {0, n//2, n-1} if n else ():
            y = bytearray(x)
            y[i] ^= 255
            other = []
            assert run('Ct.ct_eq_bytes', x, y, trace=other) == 0 and other == trace
    assert run('Ct.ct_eq_bytes', bytes(65536), bytes(65536)) == 1


def test_sha(rng):
    state = list(IV)
    block = b'abc\x80' + bytes(59) + b'\x18'
    run('Sha256.compress', state, block)
    assert struct.pack('>8I', *state) == sha256(b'abc').digest()
    for n in (0, 1, 3, 55, 56, 57, 63, 64, 65, 119, 120, 127, 128, 129, 257, 4096):
        traces = []
        for data in (rng.randbytes(n), bytes(n)):
            out, trace = bytearray(32), []
            run('Sha256.digest', data, out, trace=trace)
            assert out == sha256(data).digest()
            traces.append(trace)
        assert traces[0] == traces[1]
    full = rng.randbytes(65536)
    run('Sha256.digest', full, out)
    assert out == sha256(full).digest()


def test_sort(rng):
    def case(values):
        a = memoryview(array('I', values))
        run('Sort.quicksort', a)
        expected = sorted(values)
        assert list(a) == expected
        for key in (0, 1, 2, 3, 0xffffffff):
            pos = expected.index(key) if key in expected else len(a)
            assert run('Sort.binary_search', a, key) == pos

    for size in range(7):
        for xs in product(range(3), repeat=size):
            case(xs)
    case(list(range(64)))
    case(list(reversed(range(64))))
    case([3] * 64)
    case([rng.getrandbits(32) for _ in range(1024)])


if __name__ == '__main__':
    check_sources([Path(path) for path in sys.argv[1:]])
    rng = Random(103)
    test_linux()
    test_arena()
    test_ct(rng)
    test_sha(rng)
    test_sort(rng)
    print('PASS: native Linux, mapped arena, branch/index traces, SHA-256, sort and search')
