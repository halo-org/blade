"""Execute example bodies against independent oracles, not a proof checker."""
from array import array
from hashlib import sha256
from itertools import permutations, product
from math import isqrt
from operator import add, eq, le, lt, mul, ne, or_, sub, and_, not_, lshift, rshift, xor
from random import Random
import struct

from native_cli import Blade, ROOT, checked, forms, header, workspace

FILES = sorted((ROOT / 'grammar/examples').glob('*.blade'))
CHECKED = ROOT / 'grammar/examples/checked'
functions = {}
contracts = {}
constants = {}
for path in FILES:
    module, = forms(path.read_bytes())
    for decl in module[4:]:
        if decl[0] == 'const':
            assert decl[1] == 'K' and decl[3][0] == 'u32s'
            constants[decl[1]] = tuple(int(x, 0) for x in decl[3][1:])
        elif decl[0] == 'contract':
            assert decl[1] not in contracts, decl[1]
            contracts[decl[1]] = {clause[0]: clause[1:] for clause in decl[2:]}
        elif decl[0] == 'fn':
            assert decl[2] == tuple(x[0] for x in contracts[decl[1]]['params'])
            assert decl[1] not in functions, decl[1]
            functions[decl[1]] = decl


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
assert constants == {"K": K}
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


def window(a, start, size):
    # Python slices otherwise clip an overlong subarray silently.
    assert 0 <= start <= len(a) and 0 <= size <= len(a) - start
    return a[start:start+size]


def add32(*xs):
    return sum(xs) & 0xffffffff


ops = {
    'len': len, '==': eq, '<': lt, '<=': le, '!=': ne, 'or': or_,
    '+': add, '-': sub, '*': mul, 'not': not_, 'swap': swap, 'at': access,
    'sorted': lambda a: list(a) == sorted(a),
    'permutation': lambda a, b: sorted(a) == sorted(b),
    'all_le': lambda a, i, j, p: all(x <= p for x in a[i:j]),
    'all_gt': lambda a, i, j, p: all(x > p for x in a[i:j]),
    'window': window, 'put8': store(1), 'put16le': store(2),
    'put32le': store(4), 'put64le': store(8), 'bit64': bit, '|': or_,
    '&': and_, 'not64': lambda a: a ^ ((1 << 64) - 1),
    'ctz64': lambda a: (a & -a).bit_length() - 1 if a else 64,
    'u8': lambda x: x & 255, 'u32': lambda x: x & 0xffffffff,
    'u64': lambda x: x & 0xffffffffffffffff, '<<': lshift,
    'be32': lambda b, i: struct.unpack_from('>I', b, i)[0],
    '>>': rshift,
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
    env = dict(zip(form[2], args, strict=True))
    assert len(env) == len(args), fn
    env.update({'true': True, 'false': False, 'unit': None, **constants})

    sorting = fn == 'quicksort'
    old = {'a': list(env['a'])} if sorting else {}

    def expr(x):
        if isinstance(x, str):
            if x[0].isdigit():
                return int(x, 0)
            if '.' in x and x not in env:
                obj, key = x.rsplit('.', 1)
                return expr(obj)[key]
            return env[x]
        op = x[0]
        if op == 'at' and len(x) == 4:
            return expr(x[:3])[x[3]]
        if op == 'old':
            return old[x[1]]
        vals = [expr(arg) for arg in x[1:]]
        if trace is not None and op in ('at', 'be32', 'vec.load4', 'vec.store4'):
            trace.append((op, x[1], vals[1]))
        if op in functions:
            if sorting and op == fn:
                assert len(vals[0]) < len(env['a'])
            # These primitives are now implemented in the examples themselves.
            # Keep the independent checks as well as running the actual bodies.
            if op == 'swap' or op.startswith('put'):
                expected = list(vals[0]) if op == 'swap' else bytearray(vals[0])
                ops[op](expected, *vals[1:])
                result = execute(op, *vals)
                assert list(vals[0]) == list(expected)
                return result
            result = execute(op, *vals)
            if op in ('ctz64', 'bit64'):
                assert result == ops[op](*vals)
            return result
        return ops[op](*vals)

    def block(body):
        for op, *a in body:
            if op == 'return':
                raise Return(expr(a[0]))
            if op == 'let' and isinstance(a[0], tuple):
                (mut, name), (typed, ty, *init) = a
                assert mut == 'mut' and typed == 'type'
                if init:
                    value, = init
                    env[name] = expr(value)
                else:
                    assert ty == ('array', 'u32', '64')
                    env[name] = [0] * 64
            elif op == 'set!' and isinstance(a[0], tuple):
                (at, base, offset), value = a
                assert at == 'at'
                array, index = expr(base), expr(offset)
                array[index] = expr(value)
                if trace is not None:
                    trace.append((op, base, index))
            elif op == 'set!' and '.' in a[0]:
                obj, key = a[0].rsplit('.', 1)
                expr(obj)[key] = expr(a[1])
            elif op in ('let', 'set!'):
                env[a[0]] = expr(a[1])
            elif op in ('when', 'if'):
                cond = expr(a[0])
                if trace is not None:
                    trace.append((op, cond))
                if cond or op == 'if':
                    block(a[1:] if op == 'when' else a[1 if cond else 2][1:])
            elif op == 'for':
                start, end = expr(a[1]), expr(a[2])
                if trace is not None:
                    trace.append((op, start, end))
                for i in range(start, end + 1):
                    env[a[0]] = i
                    if sorting:
                        assert all(expr(e) for e in a[3][1:]), 'partition invariant'
                    if i < end:
                        block(a[4:])
            else:
                result = expr((op, *a))
                assert result is None, f'unused result of {op}'

    if sorting:
        contract = contracts[fn]
        assert all(expr(e) for e in contract['requires']), 'precondition'
    try:
        body = form[3:]
        tail = body[-1]
        if isinstance(tail, str) or tail[0] != 'return':
            body = (*body[:-1], ('return', tail))
        block(body)
    except Return as value:
        if sorting:
            assert all(expr(e) for e in contract['ensures']), 'postcondition'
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
    # Sort views with nonzero offsets in both directions and across ties.
    # The interpreter checks each partition and the old-value contract.
    rng = Random(97)
    for n in (7, 8, 15, 16, 31, 32, 63):
        values = [rng.getrandbits(32) for _ in range(n)]
        for seq in (values, sorted(values), sorted(values, reverse=True),
                    [0xffffffff] * n, [i % 3 for i in range(n)]):
            data = array('I', [0xdeadbeef, *seq, 0xcafebabe])
            execute('quicksort', memoryview(data)[1:-1])
            assert list(data) == [0xdeadbeef, *sorted(seq), 0xcafebabe]
            count += 1
    # Two nonzero offsets must compose, not reset to the backing array.
    # Empty slices at the right edge still have to preserve both guards.
    original = [rng.getrandbits(32) for _ in range(20)]
    for start in range(17):
        for length in range(17 - start):
            data = array('I', original)
            outer = window(memoryview(data), 2, 16)
            execute('quicksort', window(outer, start, length))
            expected = original.copy()
            lo, hi = start + 2, start + 2 + length
            expected[lo:hi] = sorted(original[lo:hi])
            assert list(data) == expected
            count += 1
    # Every pivot position around the signed boundary, bracketed by
    # guards that must not participate in partitioning.
    for seq in permutations((0, 1, 0x7fffffff, 0x80000000, 0xffffffff)):
        data = array('I', [42, *seq, 17])
        execute('quicksort', memoryview(data)[1:-1])
        assert list(data) == [42, *sorted(seq), 17]
        count += 1
    too_long = array('I', range(1025))
    try:
        execute('quicksort', memoryview(too_long))
    except AssertionError as error:
        assert str(error) == 'precondition', error
    else:
        raise AssertionError('accepted oversized quicksort input')
    print(f'quicksort: {count} inputs, partition invariants and contracts')


def check_sha():
    reference = None
    lengths = (0, 1, 54, 55, 56, 57, 63, 64, 65, 119, 120, 127, 128, 129, 255, 256)
    messages = [b'abc', *(bytes(range(n)) for n in lengths)]
    for msg in messages:
        padded = msg + b'\x80' + bytes((55 - len(msg)) % 64) + struct.pack('>Q', 8 * len(msg))
        state = IV.copy()
        for i in range(0, len(padded), 64):
            trace = []
            execute('compress', state, padded[i:i+64], trace=trace)
            reference = trace if reference is None else reference
            assert trace == reference
        assert struct.pack('>8I', *state) == sha256(msg).digest()
    assert reference, 'missing control/address trace'
    print(f'sha256: {len(messages)} hashlib matches, equal {len(reference)}-event control/address traces')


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
    # Interleave releases and reacquisitions; pages must be reused in
    # index order even when several nonadjacent holes are available.
    owned = set()
    for _ in range(2048):
        if owned and (len(owned) == 64 or rng.randrange(3) == 0):
            page = rng.choice(sorted(owned))
            execute('release', pool, page)
            owned.remove(page)
        else:
            page = execute('take', pool)
            assert page == min(set(range(64)) - owned)
            owned.add(page)
        assert pool['used'] == sum(1 << i for i in owned)
    print('slab: 5 exhaustion cycles and 2048 interleaved operations')


def check_holes():
    # Release two distinct pages in either order. The allocator must
    # reuse the lower one first, then become full without losing a bit.
    full = (1 << 64) - 1
    pool = {'used': full}
    count = 0
    for first, second in permutations(range(64), 2):
        execute('release', pool, first)
        assert pool['used'] == full ^ (1 << first)
        execute('release', pool, second)
        assert pool['used'] == full ^ (1 << first) ^ (1 << second)
        low, high = sorted((first, second))
        assert execute('take', pool) == low and pool['used'] == full ^ (1 << high)
        assert execute('take', pool) == high and pool['used'] == full
        assert execute('take', pool) == 64 and pool['used'] == full
        count += 1
    assert count == 4032
    print(f'slab_ordered_releases={count}')


def check_elf():
    entries = (0x400078, 0x401000, 0x123456789abc, 2**32 - 1, 2**32, 2**63, 2**64 - 1)
    carries = {2**bit + delta for bit in range(64) for delta in (-1, 0, 1)}
    entries = sorted(carries.union(entries))
    for entry in entries:
        for fill in (0, 0x55, 0xff):
            data = bytearray([fill] * 66)
            execute('header', memoryview(data)[1:-1], entry)
            assert data == bytes([fill]) + header(entry) + bytes([fill])
    print(f'ELF64: {3 * len(entries)} byte-exact headers in guarded views')


def check_kernel():
    terms = [dict(tag=0, lhs=0, rhs=0), dict(tag=0, lhs=1, rhs=0), dict(tag=1, lhs=0, rhs=1)]
    hyps = [True, False, True]
    prefix = [dict(rule=0, claim=i, major=0, minor=0) for i in [2, 0]]
    assert not execute('check', terms, hyps, [], 0)
    variants = product(range(3), range(4), range(4), range(4), range(4))
    for count, (rule, claim, j, k, goal) in enumerate(variants, 1):
        line = dict(rule=rule, claim=claim, major=j, minor=k)
        expected = goal == claim and ((rule == 0 and claim in (0, 2)) or
                                      (rule == 1 and (claim, j, k) == (1, 0, 1)))
        assert execute('check', terms, hyps, prefix + [line], goal) == expected
    # Chain A -> B and B -> C. The derived B exists as a line, not as an
    # assumption; confusing indices of terms and lines must fail here.
    terms = [dict(tag=0, lhs=i, rhs=0) for i in range(3)]
    terms.extend([dict(tag=1, lhs=0, rhs=1), dict(tag=1, lhs=1, rhs=2)])
    hyps = [True, False, False, True, True]
    lines = [dict(rule=0, claim=i, major=0, minor=0) for i in (3, 0, 4)]
    lines.append(dict(rule=1, claim=1, major=0, minor=1))
    for j, k, goal in product(range(6), range(6), range(6)):
        line = dict(rule=1, claim=2, major=j, minor=k)
        assert execute('check', terms, hyps, lines + [line], goal) == ((j, k, goal) == (2, 3, 2))
        count += 1
    chain = lines + [dict(rule=1, claim=2, major=2, minor=3)]
    for i, line in enumerate(chain):
        for field in ('claim', 'rule'):
            broken = chain.copy()
            broken[i] = line | {field: 255}
            assert not execute('check', terms, hyps, broken, 2)
            count += 1
    # Reorder initial proof lines without renumbering the terms. The
    # chain requires exactly the three assumptions, independently of
    # whether either derived proposition is also a hypothesis.
    for order in permutations((0, 3, 4)):
        assumptions = [dict(rule=0, claim=i, major=0, minor=0) for i in order]
        first = dict(rule=1, claim=1, major=order.index(3), minor=order.index(0))
        last = dict(rule=1, claim=2, major=order.index(4), minor=3)
        proof = assumptions + [first, last]
        for flags in product((False, True), repeat=len(terms)):
            expected = all(flags[i] for i in order)
            assert execute('check', terms, flags, proof, 2) == expected
            count += 1
        for row in (3, 4):
            for key in ('major', 'minor'):
                for index in (row, row + 1, 65535):
                    broken = proof.copy()
                    broken[row] = proof[row] | {key: index}
                    assert not execute('check', terms, hyps, broken, 2)
                    count += 1
    print(f'kernel: empty derivation and {count} assumption/MP variations')


def check_nested_implications():
    # A, A->B, (A->B)->(B->C), C->D. Both the implication and its
    # premise for the third MP are derived, in either topological order.
    terms = [dict(tag=0, lhs=i, rhs=0) for i in range(4)]
    terms += [dict(tag=1, lhs=a, rhs=b) for a, b in [(0, 1), (1, 2), (4, 5), (2, 3)]]
    hypotheses = (0, 4, 6, 7)
    flags = [i in hypotheses for i in range(len(terms))]
    rules = {5: (6, 4), 1: (4, 0), 2: (5, 1), 3: (7, 2)}
    goals = (*range(8), 65535)
    count = 0
    for order in permutations(hypotheses):
        for middle in ((1, 5), (5, 1)):
            claims = order + middle + (2, 3)
            proof = [dict(rule=0, claim=i, major=65535, minor=65535) for i in order]
            for claim in claims[4:]:
                major, minor = rules[claim]
                proof.append(dict(rule=1, claim=claim, major=claims.index(major),
                                  minor=claims.index(minor)))
            for end, expected in enumerate(claims, 1):
                for goal in goals:
                    assert execute('check', terms, flags, proof[:end], goal) == (goal == expected)
                    count += 1
            for row in range(4, 8):
                for field in ('major', 'minor', 'claim'):
                    for index in goals:
                        altered = proof.copy()
                        altered[row] = proof[row] | {field: index}
                        ok = execute('check', terms, flags, altered, 3)
                        assert ok == (index == proof[row][field]), (claims, row, field, index)
                        count += 1
    assert count == 8640
    print(f'kernel_nested_implications={count}')


def vectors(name):
    # Derive expected answers outside the compiler. Replace only main in
    # private copies, so the actual example declarations perform the work.
    if name == 'pixels':
        for byte in range(256):
            yield f'(let n{byte} (popcount 8 {byte}))'
            yield f'(assert (== n{byte} {byte.bit_count()}))'
        for level, visible in product(range(16), range(2)):
            selected = level if visible else 15 - level
            pair = f'(Swatch (Layers {level} {15 - level}) {visible})'
            yield f'(let v{level}_{visible} (duplicate (render {pair})))'
            yield f'(assert (== v{level}_{visible} {17 * selected}))'
    elif name == 'samples':
        edges = (0, 1, 8, 9, 10, 11, 2**32, 2**63, 2**64 - 1)
        for i, (a, b) in enumerate(product(edges, repeat=2)):
            bucket = 1 if a == b else 2 if abs(a - b) < 10 else 3
            yield f'(let r{i} (type Reading (Reading.Ready (Range {a} {b}))))'
            yield f'(assert (== (bucket r{i}) {bucket}))'
    elif name == 'words':
        for used in range(5):
            yield f'(let (mut c{used}) (type Cursor (Cursor {used})))'
            yield f'(let (mut w{used}) (type (array u16 4)))'
            yield f'(let ok{used} (append (mut-ref c{used}) w{used} 65535))'
            yield f'(assert (== ok{used} {str(used < 4).lower()}))'
            yield f'(assert (== c{used}.used {min(used + 1, 4)}))'
            for i in range(4):
                yield f'(assert (== (at w{used} {i}) {65535 if i == used else 0}))'
    else:
        assert name in ('table', 'stream')
        for i, chars in enumerate(product('/059:', repeat=3)):
            text = ''.join(chars)
            value = sum(map(int, text)) if text.isdigit() else 255
            if name == 'table':
                yield f'(assert (== (sum "{text}") {value}))'
            else:
                # An escape preserves the last digit before the first
                # invalid byte, not any digit later in the input.
                last = 99
                for ch in text:
                    if not ch.isdigit():
                        break
                    last = ord(ch)
                yield f'(let (mut r{i}) (type Reader (Reader 99)))'
                yield f'(assert (== (parse "{text}" (mut-ref r{i})) {value}))'
                yield f'(assert (== r{i}.last {last}))'


def check_examples(cli):
    work = cli.exe.parent
    image = work / 'example'
    count = batches = 0
    for name in ('pixels', 'samples', 'words', 'table', 'stream'):
        suffix = 'fixture' if name in ('table', 'stream') else 'blade'
        path = CHECKED / f'{name}.{suffix}'
        prefix, original = path.read_text().split('(contract main ')
        assert original.strip().endswith('))')
        steps = list(vectors(name))
        # A batch holds the entire words test or 16 complete stream probes.
        size = 96 if name in ('pixels', 'samples') else 48
        for start in range(0, len(steps), size):
            body = ' '.join(steps[start:start + size])
            probe = (prefix + '(contract main (params) (returns u64) (uses) '
                     '(bounds (stack 65536) (steps 1048576))) (fn main () ')
            cli.input.write_text(probe + body + ' 0))')
            image.unlink(missing_ok=True)
            checked(cli.exe, 'build', '--nonfunc', cli.input, '-o', image)
            for compiler in (work / 'blade1', cli.exe):
                checked(compiler, 'verify', image)
            assert not checked(image).stdout
            # Reverse one oracle answer to ensure a mismatch reaches the
            # executable's trap rather than disappearing with the spec.
            cli.input.write_text(probe + body.replace('(assert (==', '(assert (!=', 1) + ' 0))')
            image.unlink()
            checked(cli.exe, 'build', '--nonfunc', cli.input, '-o', image)
            assert not checked(image, status=255).stdout
            batches += 1
        count += sum(step.startswith('(assert ') for step in steps)
    assert count == 774, count
    print(f'checked_example_assertions={count} verified_images={batches} mismatch_traps={batches}')


def run():
    check_sort()
    check_sha()
    check_pool()
    check_holes()
    check_elf()
    check_kernel()
    check_nested_implications()


if __name__ == '__main__':
    run()
    with workspace() as tmp:
        check_examples(Blade(tmp))
