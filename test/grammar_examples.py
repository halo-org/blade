"""Execute example bodies against independent oracles, not a proof checker."""
from array import array
from hashlib import sha256
from itertools import product
from math import isqrt
from operator import add, eq, le, lt, mul, ne, or_, sub, and_, not_, rshift, xor
from pathlib import Path
from random import Random
import re
import struct


def read(path):
    stack = [[]]
    for token in re.findall(r'"[^"]*"|[^()\s]+|[()]', path.read_text()):
        if token == '(':
            stack.append([])
        elif token == ')':
            form = stack.pop()
            stack[-1].append(form)
        else:
            stack[-1].append(int(token, 0) if token[0].isdigit() else token)
    return stack[0][0]


functions = {fn[1]: fn for p in (Path(__file__).resolve().parents[1]/'grammar/examples').glob('*.blade')
             for fn in read(p)[4:] if fn[0] == 'fn'}


def cube_fraction(p):
    x, y = 0, 1 << 36
    while y > x + 1:
        m = (x + y) // 2
        if m**3 <= p << 96:
            x = m
        else:
            y = m
    return x & 0xffffffff


primes = [i for i in range(2, 312) if all(i % j for j in range(2, isqrt(i) + 1))]
K = tuple(map(cube_fraction, primes[:64]))
IV = [isqrt(p << 64) & 0xffffffff for p in primes[:8]]


def swap(a, i, j):
    a[i], a[j] = a[j], a[i]


def store(n):
    def write(a, offset, value):
        assert 0 <= offset <= len(a) - n
        a[offset:offset+n] = value.to_bytes(n, 'little')
    return write


def bit(i):
    assert 0 <= i < 64
    return 1 << i


def access(a, i):
    assert 0 <= i < len(a)
    return a[i]


def add32(*xs):
    return sum(xs) & 0xffffffff


ops = {
    'len': len, '==': eq, '<': lt, '<=': le, '!=': ne, 'or': or_,
    '+': add, '-': sub, '*': mul, 'not': not_, 'swap': swap, 'at': access,
    'sorted': lambda a: list(a) == sorted(a),
    'permutation': lambda a, b: sorted(a) == sorted(b),
    'all_le': lambda a, i, j, p: all(x <= p for x in a[i:j]),
    'all_gt': lambda a, i, j, p: all(x > p for x in a[i:j]),
    'window': lambda a, i, n: a[i:i+n], 'put8': store(1), 'put16le': store(2),
    'put32le': store(4), 'put64le': store(8), 'bit64': bit, '|': or_,
    '&': and_, 'not64': lambda a: a ^ ((1 << 64) - 1),
    'ctz64': lambda a: (a & -a).bit_length() - 1 if a else 64,
    'zeros32': lambda n: [0]*n, 'be32': lambda b, i: struct.unpack_from('>I', b, i)[0],
    'put': lambda a, i, x: a.__setitem__(i, x), '>>': rshift,
    'add32': add32, '^': xor, 'not32': lambda a: a ^ 0xffffffff,
    'ror32': lambda x, k: ((x >> k) | (x << (32-k))) & 0xffffffff,
    'vec.load4': lambda a, i: a[i:i+4], 'vec.u32x4': lambda *a: a,
    'vec.add32': lambda a, b: list(map(add32, a, b)),
    'vec.store4': lambda a, i, v: a.__setitem__(slice(i, i+4), v),
}


class Return(Exception):
    pass


def execute(fn, *args, trace=None):
    form = functions[fn]
    params = [x[0] for x in form[2][1:]]
    env = dict(zip(params, args, strict=True))
    env.update({'true': True, 'false': False, 'unit': None, 'std.K': K})

    check_sort = fn == 'quicksort'
    if check_sort:
        old = {'a': list(env['a'])}

    def expr(x):
        if isinstance(x, int):
            return x
        if isinstance(x, str):
            if '.' in x and x not in env:
                return expr(['field', *x.split('.')])
            return env[x]
        op = x[0]
        if op == 'field':
            return expr(x[1])[x[2]]
        if op == 'old':
            return old[x[1]]
        vals = [expr(arg) for arg in x[1:]]
        if trace is not None and op in ('at', 'be32', 'put', 'vec.load4', 'vec.store4'):
            trace.append((op, x[1], vals[1]))
        if op in functions:
            if check_sort and op == fn:
                assert len(vals[0]) < len(env['a'])
            return execute(op, *vals)
        return ops[op](*vals)

    def block(body):
        for op, *a in body[1:]:
            if op == 'return':
                raise Return(expr(a[0]))
            elif op == 'put':
                expr(['put', *a])
            elif op == 'set!' and (isinstance(a[0], list) or '.' in a[0]):
                field, obj, key = a[0] if isinstance(a[0], list) else ['field', *a[0].split('.')]
                assert field == 'field'
                expr(obj)[key] = expr(a[1])
            elif op in ('var', 'let', 'set!'):
                env[a[0]] = expr(a[-1])
            elif op == 'call':
                expr(a)
            elif op in ('when', 'if'):
                cond = expr(a[0])
                if trace is not None:
                    trace.append((op, cond))
                if cond:
                    block(a[1])
                elif op == 'if':
                    block(a[2])
            elif op == 'for':
                start, end = expr(a[1]), expr(a[2])
                if trace is not None:
                    trace.append((op, start, end))
                for i in range(start, end + 1):
                    env[a[0]] = i
                    if check_sort:
                        assert all(expr(e) for e in a[3][1:]), 'partition invariant'
                    if i < end:
                        block(a[4])
            else:
                raise ValueError(op)

    if check_sort:
        assert all(expr(e) for e in form[-3][1][1:]), 'precondition'
    try:
        block(form[-1])
    except Return as value:
        if check_sort:
            assert all(expr(e) for e in form[-3][2][1:]), 'postcondition'
        return value.args[0]
    raise AssertionError(fn + ' did not return')


def check_sort():
    count = 0
    for n in range(7):
        for seq in product((0, 1, 0xffffffff), repeat=n):
            a = memoryview(array('I', seq))
            execute('quicksort', a)
            assert list(a) == sorted(seq)
            count += 1
    print(f'quicksort: {count} permutations, invariants and contracts')


def check_sha():
    reference = None
    for msg in [b'', b'abc', bytes(range(55)), bytes(range(56)), bytes(range(256))]:
        padded = msg + b'\x80' + bytes((55 - len(msg)) % 64) + struct.pack('>Q', 8 * len(msg))
        state = IV.copy()
        for i in range(0, len(padded), 64):
            trace = []
            execute('compress', state, padded[i:i+64], trace=trace)
            if reference is None:
                reference = trace
            assert trace == reference
        assert struct.pack('>8I', *state) == sha256(msg).digest()
    print(f'sha256: 5 hashlib matches, equal {len(reference)}-event control/address traces')


def check_pool():
    pool = {'used': 0}
    rng = Random(13)
    for _ in range(5):
        free = set(range(64))
        while free:
            page = execute('take', pool)
            assert page == min(free)
            free.remove(page)
        assert execute('take', pool) == 64 and pool['used'] == (1 << 64)-1
        pages = list(range(64))
        rng.shuffle(pages)
        for page in pages:
            execute('release', pool, page)
            free.add(page)
            assert pool['used'] == sum(bit(i) for i in range(64) if i not in free)
    print('slab: 5 full allocation/exhaustion/shuffled release cycles')


def check_elf():
    for entry in (0x400078, 0x401000, 0x123456789abc):
        header = bytearray([255] * 64)
        execute('header', header, entry)
        assert header == struct.pack('<16sHHIQQQIHHHHHH', b'\x7fELF\x02\x01\x01', 2, 62,
                                     1, entry, 64, 0, 0, 64, 56, 1, 0, 0, 0)
    print('ELF64: 3 byte-exact headers')


def check_kernel():
    terms = [dict(tag=0, lhs=0, rhs=0), dict(tag=0, lhs=1, rhs=0), dict(tag=1, lhs=0, rhs=1)]
    hyps = [True, False, True]
    prefix = [dict(rule=0, claim=i, major=0, minor=0) for i in [2, 0]]
    assert not execute('check', terms, hyps, [], 0)
    count = 0
    for rule, claim, j, k, goal in product(range(3), range(4), range(4), range(4), range(4)):
        line = dict(rule=rule, claim=claim, major=j, minor=k)
        expected = goal == claim and ((rule == 0 and claim in (0, 2)) or
                                      (rule == 1 and (claim, j, k) == (1, 0, 1)))
        assert execute('check', terms, hyps, prefix + [line], goal) == expected
        count += 1
    print(f'kernel: empty derivation and {count} assumption/MP variations')


def run():
    check_sort()
    check_sha()
    check_pool()
    check_elf()
    check_kernel()


if __name__ == '__main__':
    run()
