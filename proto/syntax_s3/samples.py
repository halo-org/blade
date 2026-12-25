"""Execute the five fixed fixtures from parsed trees, including dynamic contracts."""
from collections import namedtuple
from copy import deepcopy
from hashlib import sha256
from itertools import product
import operator as op
from random import Random
from struct import pack, unpack


Node = namedtuple('Node', 'kind parts')
OPS = {'+': op.add, '-': op.sub, '*': op.mul, '<<': op.lshift, '>>': op.rshift,
       '<': op.lt, '<=': op.le, '>': op.gt, '>=': op.ge, '==': op.eq, '!=': op.ne,
       '&': op.and_, '|': op.or_, '^': op.xor}
MASK = (1 << 32) - 1
IV = [0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19]
K = [int(s, 16) for s in '''
428a2f98 71374491 b5c0fbcf e9b5dba5 3956c25b 59f111f1 923f82a4 ab1c5ed5
d807aa98 12835b01 243185be 550c7dc3 72be5d74 80deb1fe 9bdc06a7 c19bf174
e49b69c1 efbe4786 0fc19dc6 240ca1cc 2de92c6f 4a7484aa 5cb0a9dc 76f988da
983e5152 a831c66d b00327c8 bf597fc7 c6e00bf3 d5a79147 06ca6351 14292967
27b70a85 2e1b2138 4d2c6dfc 53380d13 650a7354 766a0abb 81c2c92e 92722c85
a2bfe8a1 a81a664b c24b8b70 c76c51a3 d192e819 d6990624 f40e3585 106aa070
19a4c116 1e376c08 2748774c 34b0bcb5 391c0cb3 4ed8aa4a 5b9cca4f 682e6ff3
748f82ee 78a5636f 84c87814 8cc70208 90befffa a4506ceb bef9a3f7 c67178f2
'''.split()]


def digest(initial, block):
    assert initial == IV and len(block) == 64
    n = int.from_bytes(block[-8:], 'big') // 8
    assert block[n:56] == b'\x80' + bytes(55-n)
    return list(unpack('>8I', sha256(block[:n]).digest()))


def elf(entry):
    return list(pack('<16sHHIQQQIHHHHHH', b'\x7fELF\x02\x01\x01', 2, 62, 1,
                     entry, 64, 0, 0, 64, 56, 1, 0, 0, 0))


def derives(forms, hypotheses, lines, n):
    proved = []
    for line in lines[:n]:
        claim, p, q = line['claim'], line['premise'], line['implication']
        if claim >= len(forms):
            return False
        if line['rule'] == 0 and hypotheses[claim]:
            proved.append(claim)
        elif line['rule'] == 1 and max(p, q) < len(proved) and (
                forms[proved[q]] == dict(arrow=True, left=proved[p], right=claim)):
            proved.append(claim)
        else:
            return False
    return bool(proved)


def ordered(a, i, j):
    return a[i:j] == sorted(a[i:j])


BUILTINS = dict(
    true=True, false=False, unit=None, sorted=ordered,
    join_sorted=lambda a, i, p, j: i <= p < j and ordered(a, i, j),
    permutation=lambda a, b, i, j: sorted(a[i:j]) == sorted(b[i:j]),
    unchanged_outside=lambda a, b, i, j: a[:i] == b[:i] and a[j:] == b[j:],
    all_less=lambda a, i, j, p: all(x < p for x in a[i:j]),
    all_at_least=lambda a, i, j, p: all(x >= p for x in a[i:j]),
    full_prefix=lambda mask, i: mask & ((1 << i) - 1) == (1 << i) - 1,
    fill=lambda n, v: [v]*n, add32=lambda *xs: sum(xs) & MASK,
    ror=lambda x, n: ((x >> n) | (x << (32-n))) & MASK,
    be32=lambda b, i: int.from_bytes(b[i:i+4], 'big'), low8=lambda x: x & 255,
    little_endian=lambda b, i, v, n: b[i:i+n] == list(v.to_bytes(8, 'little')[:n]),
    std=dict(k=K, sha256_block=digest, exec_header=elf), derives=derives)


def children(parts, kind):
    return [x.parts for x in parts if isinstance(x, Node) and x.kind == kind]


def execute(funcs, trace, name, *values):
    fn = funcs[name]
    params = [f[0] for f in children(fn[1].parts, 'field')]
    env = dict(zip(params, values, strict=True))
    snapshot = {id(x): deepcopy(x) for x in values}
    env.update(BUILTINS, old=lambda x: snapshot[id(x)])

    def key(access):
        if access[0] == '.':
            return access[1]
        index = expr(access[1])
        assert index >= 0
        trace.append(index)
        return index

    def operand(node):
        primary, = children(node.parts, 'primary')
        x = primary[0]
        if x == '(':
            value = expr(primary[1])
        else:
            value = int(x, 0) if x[0].isdigit() else env[x]
        for part in node.parts:
            if not isinstance(part, Node):
                continue
            if part.kind == 'access':
                value = value[key(part.parts)]
            if part.kind == 'arguments':
                value = value(*(expr(arg) for arg in part.parts[1:-1:2]))
        return ~value if node.parts[0] == '~' else value

    def expr(node):
        p = node.parts
        left = operand(p[0])
        if len(p) == 1:
            return left
        operator = p[1].parts[0]
        if operator == '&&':
            return left and operand(p[2])
        if operator == '||':
            return left or operand(p[2])
        return OPS[operator](left, operand(p[2]))

    def body(parts):
        for (stmt,) in children(parts, 'stmt'):
            p = stmt.parts
            if stmt.kind == 'binding':
                env[p[1]] = expr(p[-2])
            elif stmt.kind == 'assign':
                target, field = env, p[1]
                for access in children(p, 'access'):
                    target, field = target[field], key(access)
                target[field] = expr(p[-2])
            elif stmt.kind == 'branch':
                condition = expr(p[1])
                trace.append(condition)
                if condition or len(p) > 3:
                    body(p[2 if condition else 4].parts)
            elif stmt.kind == 'loop':
                previous = None
                while True:
                    assert all(expr(inv) for inv in p[3:-3:2])
                    variant = expr(p[-2])
                    assert variant >= 0 and (previous is None or variant < previous)
                    previous = variant
                    test = expr(p[1])
                    trace.append(test)
                    if not test:
                        break
                    body(p[-1].parts)
            elif stmt.kind == 'call':
                execute(funcs, trace, p[1], *(expr(x) for x in p[2].parts[1:-1:2]))
            elif stmt.kind == 'step':
                assert expr(p[1])
            else:
                raise ValueError(stmt.kind)

    contract, = children(fn, 'contract')
    for phase in ('require', 'ensure'):
        for i in range(2, len(contract)-1, 3):
            if contract[i] == phase:
                assert expr(contract[i+1]), (name, phase, i)
        if phase == 'require':
            body(fn)
            result, = children(fn, 'result')
            env['result'] = expr(result[1])
            for proof in children(fn, 'proof'):
                for step in children(proof, 'step'):
                    assert expr(step[1])
    return env['result']


def test_samples(modules):
    funcs = {func[1].parts[0]: func for root in modules
             for item in children(root.parts, 'item') for func in children(item, 'function')}
    rng = Random(513)
    sorts = 0
    for n in range(7):
        for xs in product(range(3), repeat=n):
            sorts += 1
            a = [77] + list(xs) + [88]*(63-n)
            execute(funcs, [], 'quicksort', a, 1, n+1)
            assert a == [77] + sorted(xs) + [88]*(63-n)
    for a in (list(range(64)), list(range(63, -1, -1)), [1]*64, rng.sample(range(256), 64)):
        execute(funcs, [], 'quicksort', a, 0, 64)
    previous = None
    messages = (b'', b'abc', bytes(range(16)), rng.randbytes(38), rng.randbytes(55))
    for msg in messages:
        block = msg + b'\x80' + bytes(55-len(msg)) + pack('>Q', 8*len(msg))
        trace = []
        execute(funcs, trace, 'compress', IV.copy(), block)
        assert previous is None or trace == previous
        previous = trace
    pool = dict(used=0)
    capacity = 0
    for i in range(65):
        before = pool['used']
        assert execute(funcs, [], 'alloc', pool) == i
        capacity += before != pool['used']
    assert capacity == 64
    for i in rng.sample(range(64), 64):
        execute(funcs, [], 'free', pool, i)
        assert execute(funcs, [], 'alloc', pool) == i
    for i in range(64):
        execute(funcs, [], 'free', pool, i)
    assert pool['used'] == 0
    entries = (0, 0x400078, 2**64 - 1)
    for entry in entries:
        execute(funcs, [], 'emit', [255]*64, entry)
    forms = [dict(arrow=False, left=0, right=0)]*64
    forms[2] = dict(arrow=True, left=0, right=1)
    hypotheses = [i in (0, 2) for i in range(64)]
    lines = [dict(rule=0, claim=i, premise=0, implication=0) for i in (0, 2)]
    lines += [dict(rule=1, claim=1, premise=0, implication=1)]*62
    for n in (0, 1, 2, 3, 64):
        assert execute(funcs, [], 'check', forms, hypotheses, lines, n) == bool(n)
    for key, bad in [('premise', 2), ('implication', 0), ('claim', 64), ('claim', 0),
                     ('rule', 2), ('rule', 0)]:
        test = lines.copy()
        test[2] = {**lines[2], key: bad}
        assert not execute(funcs, [], 'check', forms, hypotheses, test, 3)
    cases = 0
    for claim, rule, premise, implication in product(range(4), repeat=4):
        test = lines.copy()
        test[2] = dict(claim=claim, rule=rule, premise=premise, implication=implication)
        actual = execute(funcs, [], 'check', forms, hypotheses, test, 3)
        assert actual == derives(forms, hypotheses, test, 3)
        cases += 1
    print('sort_exhaustive', sorts, 'sha256_vectors', len(messages), 'sha256_trace_length', len(previous),
          'slab_capacity', capacity, 'elf_cases', len(entries), 'kernel_cases', cases)
