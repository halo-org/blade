"""Execute the five examples' bodies from the C parser's trees, not their proof scripts."""
import hashlib
from itertools import product
import operator as op
import struct


def children(node, tag):
    return [x for x in node[1:] if isinstance(x, list) and x[0] == tag]


def swap(a, i, j):
    a[i], a[j] = a[j], a[i]


def put(fmt):
    return lambda dest, offset, x: struct.pack_into('<' + fmt, dest, offset, x)


def constants(degree):
    # High 32 fractional bits of prime roots, using integer arithmetic.
    primes = []
    for p in range(2, 312):
        if all(p % q for q in primes):
            primes.append(p)
            value = 0
            for bit in reversed(range(40)):
                trial = value + (1 << bit)
                if trial ** degree <= p << (32 * degree):
                    value = trial
            yield value & 0xffffffff


primitives = {
    'unit': None, 'true': True, 'false': False, 'len': len, 'swap': swap,
    'all_lt': lambda a, i, j, p: all(x < p for x in a[i:j]),
    'all_ge': lambda a, i, j, p: all(x >= p for x in a[i:j]),
    'sorted': lambda a, i, j: a[i:j] == sorted(a[i:j]),
    'permutation': lambda a, b: sorted(a) == sorted(b),
    'unchanged_outside': lambda a, b, i, j: a[:i] == b[:i] and a[j:] == b[j:],
    'Page': lambda i: ('Page', i), 'Full': ('Full',),
    'inv64': lambda x: (1 << 64) - 1 - x, 'ctz64': lambda x: (x & -x).bit_length() - 1,
    'band': op.and_, 'bor': op.or_, 'shl64': op.lshift,
    'put16le': put('H'), 'put32le': put('I'), 'put64le': put('Q'),
    'std': {'K': list(constants(3))}, 'zeros': lambda n: [0] * n,
    'load_be32x4': lambda b, i: struct.unpack_from('>4I', b, i),
    'sum32': lambda *xs: sum(xs) & 0xffffffff, 'inv32': lambda x: 0xffffffff - x,
    'xor': op.xor, 'xor3': lambda a, b, c: a ^ b ^ c, 'shr': op.rshift,
    'ror': lambda x, k: ((x >> k) | (x << (32 - k))) & 0xffffffff,
}
binary = {'<': op.lt, '<=': op.le, '==': op.eq, '>': op.gt, '+': op.add, '-': op.sub, '*': op.mul}


trace = []


def index(node, env):
    i = value(node[2], env)
    trace.append(('index', i))
    return i


def value(node, env):
    tag, *xs = node
    if tag == 'expr':
        a = value(xs[0], env)
        if len(xs) == 1:
            return a
        sign = xs[1][1]
        if sign == '&&':
            return a and value(xs[2], env)
        return binary[sign](a, value(xs[2], env))
    if tag == 'term':
        tok = xs[0][1]
        if tok == '(':
            obj = value(xs[0][2], env)
        else:
            obj = int(tok) if tok.isdecimal() else env[tok]
        for suffix in xs[1:]:
            if suffix[0] == 'call':
                obj = obj(*(value(x, env) for x in children(suffix, 'expr')))
            elif suffix[0] == 'select':
                obj = obj[suffix[2]]
            else:
                obj = obj[index(suffix, env)]
        return obj
    if tag == 'branch':
        test = value(xs[1], env)
        trace.append(('branch', test))
        return value(xs[3] if test else xs[5], env)
    if tag == 'match':
        constructor, *fields = value(xs[1], env)
        for arm in children(node, 'arm'):
            if arm[2] == constructor:
                bindings = dict(zip(arm[3][2:-1:2], fields, strict=True))
                return value(arm[-1], env | bindings)
    if tag == 'block':
        statements(node, env)
        return value(xs[-2], env)
    raise AssertionError(node)


def statements(suite, env):
    for _, stmt in children(suite, 'statement'):
        tag = stmt[0]
        if tag == 'binding':
            env[stmt[2]] = value(stmt[-2], env)
        elif tag == 'assign':
            x = value(stmt[-2], env)
            if stmt[3] == '<-':
                env[stmt[2]] = x
            else:
                env[stmt[2]][index(stmt[3], env)] = x
        elif tag == 'run':
            value(stmt[2], env)
        elif tag == 'when':
            test = value(stmt[2], env)
            trace.append(('when', test))
            if test:
                statements(stmt[3], env)
        elif tag == 'range':
            start, stop = [value(x, env) for x in children(stmt, 'expr')]
            trace.append(('range', start, stop))
            for i in range(start, stop + 1):
                env[stmt[2]] = i
                if 'old' in env:
                    for inv in children(stmt, 'invariant'):
                        assert value(inv[2], env)
                if i != stop:
                    statements(stmt[-1], env)
        else:
            raise AssertionError(stmt)


def functions(trees):
    runtime = primitives.copy()

    def compile_body(sig, body):
        params, = children(sig, 'params')
        name = sig[sig.index(params) - 1]
        names = [f[1] for f in children(params, 'field')]

        def call(*args):
            env = runtime | dict(zip(names, args, strict=True))
            if name == 'sort':
                old = args[0].copy()
                env['old'] = lambda a: old
                assert all(value(x[2], env) for x in children(sig, 'requires'))
            result = value(body[2], env)
            if name == 'sort':
                assert all(value(x[2], env) for x in children(sig, 'ensures'))
            return result
        runtime[name] = call

    for tree in trees.values():
        for _, decl in children(tree, 'declaration'):
            if decl[0] == 'function':
                compile_body(decl[1], decl[2])
    return runtime


def run_examples(trees):
    f = functions(trees)
    count = 0
    for n in range(7):
        for xs in product(range(3), repeat=n):
            a = [8, *xs, 9]
            f['sort'](a, 1, n + 1)
            assert a == [8, *sorted(xs), 9]
            count += 1

    baseline = None
    for message in (b'', b'abc', b'X'*55, b'X'*56, bytes(range(256))):
        state = list(constants(2))[:8]
        padded = message + b'\x80' + bytes((55 - len(message)) % 64) + struct.pack('>Q', len(message)*8)
        for i in range(0, len(padded), 64):
            trace.clear()
            f['compress'](state, padded[i:i+64])
            if baseline is None:
                baseline = trace.copy()
            assert baseline == trace
        assert struct.pack('>8I', *state) == hashlib.sha256(message).digest()

    used = [0]
    for i in range(64):
        assert f['alloc'](used) == ('Page', i)
    assert f['alloc'](used) == ('Full',)
    for i in reversed(range(64)):
        f['release'](used, i)
        assert f['alloc'](used) == ('Page', i)
    for i in range(64):
        f['release'](used, i)
    assert used == [0]

    for entry in (0, 0x400078, (1 << 64) - 1):
        out = bytearray([255] * 64)
        f['emit'](out, entry)
        assert out == struct.pack('<16sHHIQQQIHHHHHH', b'\x7fELF\x02\x01\x01', 2, 62, 1,
                                  entry, 64, 0, 0, 64, 56, 1, 0, 0, 0)

    pool = [('Atom', 0), ('Atom', 1), ('Implies', 0, 1)]
    lines = [dict(claim=2, reason=('Assume', 0)), dict(claim=0, reason=('Assume', 1))]
    for goal, claim, left, right in product(range(4), repeat=4):
        term = dict(claim=claim, reason=('Apply', left, right))
        ok = f['check'](pool, [2, 0], 2, lines + [term], 3, goal)
        assert ok == ((goal, claim, left, right) == (1, 1, 0, 1))
    print('SHA-256 index and control trace events per block', len(baseline))
    print('body checks passed: sorts', count, 'digests 5, slab lifecycle, ELF 3, kernel 256')
