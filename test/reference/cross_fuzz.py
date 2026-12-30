"""Independent byte and scalar models for the generated cross-feature images."""

from itertools import accumulate, cycle, islice
from pathlib import Path
from shutil import which
from struct import pack
import sys

from native_cli import ROOT, checked, workspace

MASK = (1 << 64) - 1
TYPES = ('bool', 'u8', 'u16', 'u32', 'u64', 'i8', 'i16', 'i32', 'i64')


def splitmix(seed):
    while True:
        seed = (seed + 0x9e3779b97f4a7c15) & MASK
        x = ((seed ^ (seed >> 30)) * 0xbf58476d1ce4e5b9) & MASK
        x = ((x ^ (x >> 27)) * 0x94d049bb133111eb) & MASK
        yield x ^ (x >> 31)


def copies(seed):
    words = splitmix(seed)
    cap, base = 1 + next(words) % 16, 2 + next(words) % 11
    start, count, salt = next(words) % cap, next(words) % 33, next(words) % 256
    n = (0, 1, cap - 1, cap, cap + 1, 32, count, count)[seed % 8]
    src = base - 1 if seed & 8 else 40
    dst = base + 1 if seed & 16 else 76
    data = bytearray(i ^ salt for i in range(112))
    # No snapshot: each read must observe the preceding writes on overlap.
    ring = range(base, base + cap)
    for i, offset in enumerate(islice(cycle(ring), start, start + n)):
        data[offset] = data[src + i]
    start = cap - start - 1
    for i, offset in enumerate(islice(cycle(ring), start, start + n)):
        data[dst + i] = data[offset]
    return data


def widen(kind, value):
    if kind == 'bool':
        return bool(value)
    low = pack('<Q', value)[:int(kind[1:]) // 8]
    return int.from_bytes(low, 'little', signed=kind.startswith('i')) & MASK


def edge(kind):
    return 1 if kind == 'bool' else 1 << (int(kind[1:]) - 1)


def choices(seed, value, error):
    result = bytearray()
    inputs = (0, 1, edge(value), edge(error), MASK, next(splitmix(seed)))
    for i, raw in enumerate(inputs):
        x, y = widen(value, raw), widen(value, MASK - raw)
        result += pack('<6Q', x, y, x, y, y if i % 2 else x, widen(error, raw))
    return result


def boundaries(seed, value, error):
    a, b = edge(value), edge(error)
    return (0, 1, a - 1, a, a + 1, b - 1, b, b + 1,
            2 * a - 1, 2 * b - 1, MASK, next(splitmix(seed)))


def flow(seed, value, error):
    # Each word goes through None/Err, Some/Err, then Some/Ok. Preserve
    # both canaries and all zero padding outside the returned subwindow.
    words = [37] + [0] * 38 + [83]
    pos = 1 + seed % 3
    state = seed
    for word in boundaries(seed, value, error):
        ok, err = widen(value, word), widen(error, word)
        for delta in (err, ok ^ err, ok):
            left = state + delta
            state = (left + (delta ^ (17 * left))) & MASK
            words[pos] = state
            pos += 1
    return pack('<40Q', *words)


def spin(seed, value, error):
    # Observe the exclusive neighbor on both sides of the middle pair,
    # including the untouched canaries and the separate returned snapshot.
    shift = seed % 64
    out = bytearray()
    for raw in boundaries(seed, value, error):
        x = ((raw ^ seed) + (raw << shift)) & MASK
        y = (~raw - (x >> (63 - shift))) & MASK
        frame = [37, raw, x, y, raw, 83, x ^ raw, x ^ y]
        frame[4 if seed & 64 else 1] ^= x ^ y
        out += pack('<8Q', *frame)
    return out


def division(seed):
    # divmod on magnitudes avoids Python's floor rounding for negative quotients.
    raw = next(splitmix(seed))
    signed = int.from_bytes(pack('<Q', raw), 'little', signed=True)
    least = -(1 << 63)
    pairs = bytearray()
    for x in (least, ~least, -7, signed):
        for y in (1, least if x == least else -1, 3, -3):
            q, r = divmod(abs(x), abs(y))
            if (x < 0) != (y < 0):
                q = -q
            if x < 0:
                r = -r
            assert x == q * y + r
            pairs += pack('<qq', q, r)
    return pairs


def orbit(seed):
    words = [next(splitmix(seed + i)) for i in range(16)]
    start, count = 3 + (seed // 9) % 5, seed % 9
    n = seed % 64
    state = words[0]
    for i, x in enumerate(words[start:start + count]):
        value = (state ^ x, state + (x & 255), state - widen('i16', x), state)[i % 4] & MASK
        state = (((value << n) | (value >> (64 - n))) ^ (value >> 17)) & MASK
        words[start + i] = state
    return pack('<16Q', *words)


NATIVE = (('blade1', '--internal-dev'), ('blade_rel', '--internal-release'),
          ('blade_rel', 'build'), ('blade_rel', 'trace'))


def check_arithmetic_errors(case, root):
    specs = ROOT / 'test/blade/negative/arithmetic.cases'
    rows = specs.read_text().splitlines()
    assert len(rows) == 8
    path, image = case / 'invalid.blade', case / 'invalid'
    for row in rows:
        name, status, reason, before, after = row.split('|', 4)
        text = (case / f'{name}.blade').read_text()
        assert text.count(before) == 1
        path.write_text(text.replace(before, after))
        for compiler, tier in NATIVE:
            p = checked(root / compiler, tier, '--nonfunc', path, '-o', image,
                        status=int(status), error=None)
            assert not image.exists() and not p.stdout
            assert reason.encode() in p.stderr, (row, tier, p.stderr)


def cascade_rows(shift):
    rng = splitmix(shift)
    data = [next(rng) & 0xffffffff for _ in range(16)]
    data[:4] = [0, 8, 0, 8]
    # Force all five variants, with nonzero quotient and remainder divisors.
    for i, tag in enumerate((1, 2, 3, 4, 0, 1, 2, 1), 4):
        data[i] = (data[i] & ~7) | tag
    data[6] = 8 * (shift + 1) + 3
    data[7] = 8 * (shift + 2) + 4
    data[12] = 5
    data[14] = (data[14] & ~31) | shift
    yield 'ok', data
    start = shift % 9
    size = 8 - start
    inner = size if shift % 2 else size // 2
    yield 'ok', [start, size, inner, size - inner, *data[4:12], 8, *data[13:]]
    yield 'bounds', [start, size, inner, size - inner + 1, *data[4:]]
    yield 'tag', [*data[:12], 1, *data[13:]]
    for divisor in (3, 4):
        yield 'zero', [*data[:11], divisor, *data[12:]]


def cascade_result(words):
    # Flatten both windows only in the reference. Mutations outside the
    # selected region will differ from the saved input in the final image.
    mask = (1 << 32) - 1
    outer, width, inner, count = words[:4]
    assert outer + width <= 8 and inner + count <= width
    start = 4 + outer + inner
    strict, state, shift = words[12:15]
    shift %= 32
    out = words.copy()
    for i, x in enumerate(words[start:start + count]):
        kind = x & 7
        if i == strict:
            assert kind == 1
            state = (state + x) & mask
        if kind == 1:
            v = state ^ x
            state = ((v << shift) | (v >> (32 - shift))) & mask
        elif kind == 2:
            state = (state + (x & 255)) & mask
        elif kind in (3, 4):
            state = divmod(state, x >> 3)[kind - 3]
        else:
            state = 1 << 31
        out[start + i] = (state ^ (state << 1) ^ (state >> 31) ^ (state >> 5)) & mask
    return pack('<17I', state, *out)


def kernel_commands(work, root, sim, name, *native):
    base = ROOT / 'test/blade/fuzz'
    suffix = 'fixture' if name in ('conveyor', 'ratchet', 'carousel', 'pivot') else 'blade'
    src = base / f'{name}.{suffix}'
    commands = []
    files = native or (src,)
    modes = NATIVE
    if name in ('carousel', 'pivot'):
        modes += (('blade0', '--internal-dev'),)
    for compiler, tier in modes:
        exe = work / f'{name}-{compiler}-{tier}'
        checked(root / compiler, tier, '--nonfunc', *files,
                base / f'run_{name}.blade', '-o', exe)
        commands.append(('native', (exe,)))
    for target in ('arm64', 'wasm32'):
        checked(root / 'blade_rel', 'build', f'--target={target}', src, '-o', work / target)
    arm = work / f'{name}-arm'
    checked(sim, work / 'arm64', arm)
    commands.append(('arm64', (arm,)))
    node = which('node')
    if node:
        runner = ROOT / 'test/runner/fixtures/targets/target.mjs'
        if name == 'pivot':
            runner = base / 'batch.mjs'
        commands.append(('wasm32', (node, runner, work / 'wasm32')))
    return commands


def check_cascade(work, root, sim):
    commands = kernel_commands(work, root, sim, 'cascade')
    runs = traps = 0
    for shift in range(32):
        for outcome, words in cascade_rows(shift):
            data = pack('<16I', *words)
            header = pack('<6I', 32768, 16, words[14], 64, 32768, 64)
            expected = cascade_result(words) if outcome == 'ok' else b''
            for target, command in commands:
                packet = data if target == 'native' else header + data
                if expected:
                    status = 0
                    runs += 1
                else:
                    status = {'native': 255, 'arm64': 67 if outcome == 'bounds' else 65,
                              'wasm32': 67}[target]
                    traps += 1
                assert checked(*command, data=packet, status=status).stdout == expected, (
                    target, outcome, shift, words)
    assert (runs, traps) == (64 * len(commands), 128 * len(commands))
    print(f'cascade_runs={runs} cascade_traps={traps}')


def lattice_rows(seed):
    words = [n & 0xffffffff for n in islice(splitmix(seed), 30)]
    keys = [1, 0, 2, 3, 1, 3, 0, 1]
    offset = seed % len(keys)
    keys = keys[offset:] + keys[:offset]
    words[10:26:2] = [(k & ~3) | tag for k, tag in zip(words[10:26:2], keys)]
    words[2:8] = [0, 8] * 3
    words[8] = keys.index(1)
    yield 'ok', words
    yield 'tag', [*words[:8], keys.index(seed % 2 * 2), *words[9:]]
    # Tight suffixes, including a zero-length final window at the end.
    x, y = seed % 4, (seed // 4) % 4
    z = (seed // 2) % (9 - x - y)
    n = 8 - x - y - z
    sizes = [x, 8 - x, y, 8 - x - y, z, n]
    yield 'ok', [*words[:2], *sizes, n, *words[9:]]
    yield 'ok', [*words[:2], *sizes[:-2], z + n, 0, 0, *words[9:]]
    for level in range(3):
        bad = sizes.copy()
        if seed & 1:
            bad[2 * level:2 * level + 2] = [0xffffffff, 1]
        else:
            bad[2 * level + 1] += 1
        yield 'bounds', [*words[:2], *bad, n, *words[9:]]


def lattice_result(words):
    mask = 0xffffffff
    out = words.copy()
    # Work with Python record indices, not byte offsets or slice aliases.
    active = list(range(4, 12))
    for pos in (2, 4, 6):
        start, width = words[pos:pos + 2]
        assert start + width <= len(active)
        active = active[start:start + width]
    state, carry = words[0] ^ words[1], 17
    for i, record in enumerate(active):
        j = 2 + 2 * record
        key, value = words[j:j + 2]
        tag = key & 3
        payload = value
        if i == words[8]:
            assert tag == 1
            payload = (value + carry) & mask
        step = (17, payload ^ 0x80000001, 257 + (value & 255), -key)[tag] & mask
        k = key ^ (((state ^ carry) + step) & mask)
        v = (value + 2 * k) & mask
        out[j:j + 2] = k, v
        state, carry = v ^ (k >> 3), step
    final = (state + carry) & mask
    out[0] = out[10] ^ final
    out[1] = (out[11] + 2 * out[0]) & mask
    return pack('<31I', final ^ out[1], *out)


def check_lattice(work, root, sim):
    src = (ROOT / 'test/blade/fuzz/lattice.blade').read_text()
    native = work / 'records.blade'
    native.write_text(src.replace('(export run)', '(export run Record peek)'))
    commands = kernel_commands(work, root, sim, 'lattice', native)
    runs = traps = 0
    for seed in range(32):
        for outcome, words in lattice_rows(seed):
            data = pack('<30I', *words)
            header = pack('<6I', 32768, 32776, 14, 120, 32768, 120)
            expected = lattice_result(words) if outcome == 'ok' else b''
            for target, command in commands:
                packet = data if target == 'native' else header + data
                status = 0
                if not expected:
                    status = {'native': 255, 'arm64': 65 if outcome == 'tag' else 67,
                              'wasm32': 67}[target]
                actual = checked(*command, data=packet, status=status).stdout
                assert actual == expected, (target, outcome, seed, words, actual.hex())
                runs += status == 0
                traps += status != 0
    assert (runs, traps) == (96 * len(commands), 128 * len(commands))
    print(f'lattice_runs={runs} lattice_traps={traps}')


def conveyor_rows(seed):
    data = [n & 0xffffffff for n in islice(splitmix(seed), 33)]
    data[3:9] = 0, 8, 8, 0, 8, seed % 3 + 1
    kinds = [0, 1, 2, 1, 3, 1, 0, 2]
    pivot = seed % 8
    kinds = kinds[pivot:] + kinds[:pivot]
    for i, tag in enumerate(kinds):
        k = 9 + 3 * i
        data[k] = (data[k] & ~15) | tag
    yield 'ok', data
    data[5] = kinds.index(1)
    yield 'ok', data
    bad = kinds.index(0)
    yield 'tag', [*data[:5], bad, *data[6:]]
    for flag in (4, 8):
        override = data.copy()
        override[9 + 3 * (seed % 8)] |= flag
        yield 'ok', override
    # An escape in the first row bypasses the failing payload in the second.
    halted = data.copy()
    halted[5] = 1
    halted[9] |= 8
    halted[12] &= ~3
    yield 'ok', halted
    start = seed % 5
    size = 8 - start
    offset = (seed // 5) % (size + 1)
    cropped = data.copy()
    cropped[3:8] = start, size, 8, offset, size - offset
    yield 'ok', cropped
    yield 'ok', [*cropped[:6], size, 0, *data[8:]]
    yield 'bounds', [*cropped[:4], size + 1, *cropped[5:]]
    yield 'bounds', [*cropped[:6], 0xffffffff, 1, *data[8:]]


def conveyor_result(words):
    mask = 0xffffffff
    calls, state, resumed = words[:3]
    start, size, strict, offset, width, rounds = words[3:9]
    active = list(range(8))[start:start + size][offset:offset + width]
    assert len(active) == width
    data = words.copy()

    def finish(value):
        data[:3] = calls, state, resumed
        return pack('<34I', (value + calls) & mask, *data)

    acc = state
    prior, last = 0, 0
    for _ in range(rounds):
        for i, slot in enumerate(active):
            j = 9 + 3 * slot
            key, x, salt = data[j:j + 3]
            kind = key & 3
            even = (x ^ salt, x ^ salt, x + (last & 255), x - last)[prior]
            value = (salt, x + salt if x & 1 else even, 257 + (x & 255), x ^ salt)[kind]
            if i == strict:
                assert kind == 1
                value += x
            amount = (value & mask) ^ acc
            if key & 4:
                bill = (amount + 19) & mask
            else:
                calls = (calls + 1) & mask
                state = ((state ^ amount) + key) & mask
                if key & 8:
                    return finish(state ^ 0x80000001)
                resumed = (resumed + 1) & mask
                bill = (state + 9) & mask
            data[j + 1] = (x + 2 * bill) & mask
            data[j + 2] = salt ^ bill
            acc = data[j + 1] ^ key
            prior, last = kind, x
    return finish(acc)


def ratchet_rows(shift):
    words = [n & 0xffffffff for n in islice(splitmix(shift), 21)]
    words[2:5] = (words[2] & ~31) | shift, 8, 3
    tags = [0, 1, 3, 1, 1, 0, 3, 1]
    pivot = shift % 8
    tags = tags[pivot:] + tags[:pivot]
    for i, kind in enumerate(tags, 13):
        words[i] = (words[i] & ~15) | kind
    yield 'ok', words
    for tag, outcome in ((1, 'ok'), (0, 'tag'), (3, 'tag')):
        yield outcome, [*words[:3], tags.index(tag), *words[4:]]
    for flag in (4, 8, 12):
        flagged = words.copy()
        flagged[13 + pivot] |= flag
        yield 'ok', flagged
    # Both the signed comparison and arithmetic shift cross the sign bit.
    edges = [0, 1, 0x7fffffff, 0x80000000, 0x80000001, 0xffffffef, 0xffffffff, 16]
    yield 'ok', [*words[:5], *edges[pivot:], *edges[:pivot], *words[13:]]
    halted = words.copy()
    halted[3] = 1
    halted[13] |= 8
    halted[14] &= ~3
    yield 'ok', halted
    for offset in (4, 0xffffffff):
        yield 'bounds', [*words[:4], offset, *words[5:]]


def ratchet_result(words):
    mask = 0xffffffff

    def signed(x):
        return int.from_bytes(pack('<I', x), 'little', signed=True)

    calls, balance, shift, strict, offset = words[:5]
    shift %= 32
    assert offset == 3
    out = words.copy()
    low, high = balance, balance ^ 0x80000000
    prior = last = 0
    for i, (x, key) in enumerate(zip(words[5:13], words[13:])):
        kind = key & 3
        change = high
        if kind == 3:
            change = x - high
        elif kind == 1:
            change = x + high
            if signed(x) < signed(high):
                change = {0: high - x, 1: last + x, 3: last ^ x}[prior]
        arithmetic = signed(x) >> shift
        base = arithmetic ^ low
        if i == strict:
            assert kind == 1
            base += x
        amount = base + change
        if key & 4:
            fee = amount - 19
        else:
            calls = (calls + 1) & mask
            balance = ((balance + amount) ^ key) & mask
            if key & 8:
                result = key - balance
                break
            fee = (balance + 5) ^ 0x80000003
        p = x >> shift if not (x & 16) or ((x - high) & mask) < 17 else arithmetic
        q = high << shift if x < high and signed(x) < signed(low) else x + change
        lo = (high + fee) ^ p ^ low ^ key
        hi = (low ^ fee) + q + base + high
        low, high = lo & mask, hi & mask
        out[5 + i] = low ^ high
        prior, last = kind, x
    else:
        result = low - high
    out[:2] = calls, balance
    return pack('<22I', (result + calls) & mask, *out)


def carousel_rows(seed):
    # Cross every count in 0..31 with two independent payloads per scenario.
    words = [v & 0xffffffff for v in islice(splitmix(seed), 22)]
    slot = (seed // 2) % 8
    index = 6 + slot * 2
    trial = (seed // 32) % 16
    words[2:6] = 0, 8, 8, seed % 32
    for i in range(8):
        k = 6 + 2 * i
        words[k] = (words[k] & ~15) | 16 | ((seed + i) % 4)
    outcome = 'ok'
    if trial == 1:
        words[4] = slot
        words[index] = (words[index] & ~3) | 1
    elif trial in (2, 3, 4):
        words[index] |= (trial - 1) * 4
    elif trial == 5:
        words[2:4] = slot, 8 - slot
        words[6::2] = [2] * 8
        words[7::2] = [127, 128, 0, 255, 256, 0xffffff80, 0x7fffffff, 0x80000000]
    elif trial == 6:
        words[2:4] = 8, 0
        words[6] = 3
    elif trial == 7:
        words[:2] = 0xffffffff, 0x80000000
        words[6::2] = [19, 2, 35, 1, 0, 51, 1, 2]
    elif trial == 8:
        # Outer escape must skip the second row's zero divisor and tag check.
        words[4] = 1
        words[6], words[8] = 8, 3
    elif trial == 9:
        words[3] = slot
    elif trial == 10:
        words[4], words[index] = slot, 2
        outcome = 'tag'
    elif trial == 11:
        words[index] = 3
        outcome = 'zero'
    elif 12 <= trial < 14:
        words[2] = 1 if trial == 12 else 0xffffffff
        outcome = 'bounds'
    elif trial >= 14:
        words[5] = 32 if trial == 14 else 0xffffffff
        words[6] = 1
        outcome = 'shift'
    yield outcome, words


def carousel_result(words):
    mask = 0xffffffff
    calls, balance, start, count, strict, shift = words[:6]
    assert start + count <= 8 and shift < 32
    keys, data = words[6::2], words[7::2]
    a, b = balance, balance ^ mask
    order = list(range(start, start + count))
    for i in order + order[::-1] + order:
        key, x = keys[i], data[i]
        kind = key % 4
        if kind == 0:
            left, right = b, a
        elif kind == 1:
            left, right = x << shift, (x ^ b) >> shift
        elif kind == 2:
            byte = x % 256
            left, right = a + (byte if byte < 128 else byte - 256), b - byte
        else:
            divisor = key // 16
            left, right = a // divisor, b % divisor
        k, w = a ^ right, b + left
        amount = k ^ w ^ key
        if i - start == strict:
            assert kind == 1
            amount += x
        if key & 4:
            fee = amount - 23
        else:
            calls = (calls + 1) & mask
            balance = ((balance ^ key) + amount) & mask
            if key & 8:
                result = balance - calls
                break
            fee = (balance + 7) ^ 0x40000001
        change = w ^ fee
        data[i] = (x + change) & mask
        a, b = (k + 2 * fee + w) & mask, (change ^ data[i] ^ k) & mask
    else:
        result = a - b
    out = words.copy()
    out[7::2] = data
    out[:2] = calls, balance
    return pack('<23I', (result ^ calls) & mask, *out)


def pivot_rows(seed):
    words = [v & 0xffffffff for v in islice(splitmix(seed), 29)]
    slot = seed % 8
    row = 5 + 3 * slot
    trial = seed // 48 % 16
    words[2:5] = 0, 8, 8
    for i in range(8):
        j = 5 + 3 * i
        kind = (i + seed // 8) % 4
        words[j] = (words[j] & ~15) | kind
        if kind == 3:
            words[j + 2] = (seed + i) % 32
        else:
            words[j + 2] = (words[j + 2] & ~3) | 2
    outcome = 'ok'
    if trial == 1:
        words[2:4] = slot, 8 - slot
    elif trial == 2:
        words[2:4] = 8, 0
        words[5:8] = 1, 0x80000000, 0xffffffff
    elif trial == 3:
        words[4], words[row], words[row + 2] = slot, 1, 0xfffffffd
    elif trial in (4, 5):
        words[row] |= 4 if trial == 4 else 8
    elif trial == 6:
        # Never evaluate a division after the outer handler exits.
        words[5:11] = 8, 1, 0, 2, 0xffffffff, 0
    elif trial == 7:
        words[3] = 1 + slot
        words[:2] = 0xffffffff, 0x80000000
        for i in range(8):
            j = 5 + 3 * i
            words[j:j + 3] = 3, 0x80000000 ^ i, (seed + 13 * i) % 32
    elif trial == 8:
        for i in range(8):
            j = 5 + 3 * i
            words[j:j + 3] = 1 + i % 2, 0x80000000 + i, (3, 0xfffffffd)[i // 2 % 2]
    elif trial == 9:
        words[3] = 1 + slot
        words[row] |= 12
    elif trial == 10:
        words[row], words[row + 2] = 1 + seed % 2, 0
        outcome = 'zero'
    elif trial == 11:
        words[5:8] = 1 + seed % 2, 0x80000000, 0xffffffff
        outcome = 'overflow'
    elif trial == 12:
        words[row], words[row + 2] = 3, (32, 0xffffffff)[seed % 2]
        outcome = 'shift'
    elif trial in (13, 14):
        words[2] = 1 if trial == 13 else 0xffffffff
        outcome = 'bounds'
    elif trial == 15:
        words[4], words[row] = slot, 0
        outcome = 'tag'
    bank = seed // 768
    words[4] |= bank << 4
    if bank & 1:
        # The signed minimum divided by -1 traps only in the signed bank.
        if trial == 11:
            outcome = 'ok'
    yield outcome, words


def pivot_result(words):
    mask = 0xffffffff
    calls, balance, start, count, strict = words[:5]
    assert start + count <= 8
    rows = [words[j:j + 3] for j in range(5, len(words), 3)]
    active = rows[start:start + count]
    bank = strict >> 4
    state = balance
    for i, (key, x, d) in enumerate(active):
        kind = key & 3
        sx = (x ^ 0x80000000) - 0x80000000
        if bank & 1:
            if kind == 1:
                x //= d
            elif kind == 2:
                x %= d
            elif kind == 3:
                x <<= d
        elif kind in (1, 2):
            sd = (d ^ 0x80000000) - 0x80000000
            q, r = divmod(abs(sx), abs(sd))
            if (sx < 0) != (sd < 0):
                q = -q
            if sx < 0:
                r = -r
            x = q if kind == 1 else r
        elif kind == 3:
            assert d < 32
            x = sx >> d
        amount = (state + x) & mask
        if i == (strict & 15):
            assert kind == 1
            amount ^= d
        if key & 4:
            fee = amount ^ 23
        else:
            calls = (calls + 1) & mask
            balance = ((balance + key) ^ (amount + 1)) & mask
            if key & 8:
                state = balance + calls
                break
            fee = balance + 2
        mirror = active[-1 - i]
        prior = mirror[1]
        mirror[1] = ((prior ^ amount) + 2 * fee) & mask
        state = (prior ^ (amount + fee)) & mask
        if bank:
            # Only word fields change. Use the pre-operation snapshot so
            # the model need not reproduce the kernel's update order.
            snapshot = [r[1] for r in active]
            if bank == 1:
                moved = snapshot[1:] + snapshot[:1] if key & 16 else snapshot[-1:] + snapshot[:-1]
            elif bank >= 8:
                reverse = not key & 16
                ordered = snapshot[::-1] if reverse else snapshot
                sums = list(accumulate(ordered, initial=fee))
                moved = [x & mask for x in (sums[:-1] if key & 32 else sums[1:])]
                if reverse:
                    moved.reverse()
            elif bank >= 6:
                bit = 1 << (key >> 5 & 31)
                moved = sorted(snapshot, key=lambda word: word & bit, reverse=not key & 16)
            elif bank >= 4:
                # Each write feeds a later read, toggling the fee on alternate blocks.
                step = 1 + (key >> 5) % count
                back = not key & 16
                head = snapshot[::-1][:step] if back else snapshot[:step]
                pattern = head + [(word ^ fee) & mask for word in head]
                moved = list(islice(cycle(pattern), count))
                if back:
                    moved.reverse()
            else:
                gap = (key >> 5) % (count + 1)
                pad = [fee & mask] * gap
                moved = snapshot[gap:] + pad if key & 16 else pad + snapshot[:count - gap]
            for row, value in zip(active, moved, strict=True):
                row[1] = value
    return pack('<30I', (state - calls) & mask, calls, balance, start, count, strict,
                *(v for row in rows for v in row))


def check_forwarding(work, root, sim, name, rows, model, width, header, counts, limit=32):
    # The portable ABI takes one module. Split the same code at the effect
    # declaration for native builds so forwarding crosses an import boundary.
    src = (ROOT / f'test/blade/fuzz/{name}.fixture').read_text()
    first = src.index('  (effect Ticket')
    end = src.index('  (struct Meter')
    sender, consumer = work / 'sender.blade', work / 'consumer.blade'
    sender.write_text('(module Sender (export Ticket charge) (import) (checked-slices)\n'
                      + src[first:end] + ')\n')
    client = (src[:first] + src[end:]).replace('(import)', '(import Sender)')
    exports = '(export run Meter Parcel)'
    if name == 'ratchet':
        # Portable Core has only unsigned words. Exercise the actual signed
        # instructions on native builds, not the portable bias/fill idioms.
        exports = '(export run Meter)'
        client = client.replace('(< (^ a 0x80000000) (^ b 0x80000000))', '(< (i32 a) (i32 b))')
        client = client.replace('(^ pad (>> (^ n pad) count))', '(u32 (>> (i32 n) count))')
        assert client.count('(i32 ') == 3
    if name == 'carousel':
        exports = '(export run Meter Cell)'
        # Native shifts check their counts. Keep the explicit check only in
        # the portable module, where shift counts otherwise wrap modulo 32.
        client = client.replace('(assert (< shift 32))', '')
        client = client.replace('(- (^ (u32 x) 128) 128)', '(u32 (i8 x))')
    if name == 'pivot':
        exports = '(export run Meter Item)'
        # The portable kernel uses unsigned magnitudes. Native variants use
        # signed operations with the same explicit overflow guard.
        client = client.replace('(divide x d false)', '(u32 (/ (i32 x) (i32 d)))')
        client = client.replace('(divide x d true)', '(u32 (% (i32 x) (i32 d)))')
        client = client.replace('(slide x n)', '(u32 (>> (i32 x) n))')
        assert client.count('(i32 ') == 5
    consumer.write_text(client.replace('(export run)', exports))
    commands = kernel_commands(work, root, sim, name, sender, consumer)
    runs = traps = 0
    packets, replies = bytearray(), bytearray()
    for seed in range(limit):
        for outcome, words in rows(seed):
            data = pack(f'<{width}I', *words)
            expected = model(words) if outcome == 'ok' else b''
            for target, command in commands:
                packet = data if target == 'native' else header + data
                status = 0
                if not expected:
                    status = {'native': 255, 'arm64': 67 if outcome == 'bounds' else 65,
                              'wasm32': 67}[target]
                if name == 'pivot' and target == 'wasm32':
                    packets += packet
                    replies.append(status)
                    replies += expected
                    batch = command
                else:
                    actual = checked(*command, data=packet, status=status).stdout
                    assert actual == expected, (name, target, outcome, seed, words,
                                                actual.hex(), expected.hex())
                runs += status == 0
                traps += status != 0
    if packets:
        assert checked(*batch, data=packets).stdout == replies, name
    assert (runs, traps) == tuple(n * len(commands) for n in counts)
    print(f'{name}_runs={runs} {name}_traps={traps}')


def check_conveyor(work, root, sim):
    header = pack('<6I', 32768, 32780, 10, 132, 32768, 132)
    check_forwarding(work, root, sim, 'conveyor', conveyor_rows, conveyor_result,
                     33, header, (224, 96))


def check_ratchet(work, root, sim):
    header = pack('<6I', 32768, 32776, 19, 84, 32768, 84)
    check_forwarding(work, root, sim, 'ratchet', ratchet_rows, ratchet_result,
                     21, header, (224, 128))


def check_carousel(work, root, sim):
    header = pack('<6I', 32768, 32776, 10, 88, 32768, 88)
    check_forwarding(work, root, sim, 'carousel', carousel_rows, carousel_result,
                     22, header, (640, 384), limit=1024)


def check_pivot(work, root, sim):
    header = pack('<6I', 32768, 32776, 9, 116, 32768, 116)
    check_forwarding(work, root, sim, 'pivot', pivot_rows, pivot_result,
                     29, header, (5040, 2640), limit=7680)


def checkpoint(seed):
    # Each item can leave the inner handler, the outer handler, or neither.
    # Record effects before and after each possible exit separately.
    base = next(splitmix(seed)) & 0x7ffffffffffffff8
    salt = next(splitmix(seed + 1)) & 255
    inner = seed // 8 % 4
    outer = (inner + 1) % 4
    values = []
    balance = edge_sum = edge_done = host_done = calls = 0
    for i in range(8):
        key = (seed + i) % 8
        if key == 0:
            values.append(1024 + 17)
            continue
        calls += 1
        if key == 1:
            values.append(29)
            continue
        balance = (balance + base + key) & MASK
        edge_sum = (edge_sum + balance) & MASK
        charge = balance ^ salt
        edge_done += 1
        host_done += 1
        if charge % 4 == outer:
            values.append(43)
            continue
        edge_done += 2
        result = 37 if charge % 4 == inner else 513 + ((charge ^ seed) & 255)
        values.append(1024 + result)
    return pack('<14Q', *values, 8, edge_sum, edge_done, calls, balance, host_done)


def caravan(seed):
    salt = next(splitmix(seed))
    acc = next(splitmix(seed + 1))
    rows = [(seed // 16 % 4 + i, salt ^ (257 * i), 16 + seed // 36 % 16 - i)
            for i in range(10)]
    outer = seed // 4 % 3
    inner = seed // 12 % 3
    slots = list(range(1, 9))[outer:outer + 6][inner:inner + 1 + seed % 4]
    prior = last = 0
    for turn in range(3):
        for index in slots:
            key, word, total = rows[index]
            tag = (key + turn) % 4
            if tag == 0:
                change = acc
            elif tag == 1:
                change = (word + acc) ^ (word if total & 1 else 0)
            elif tag == 2:
                change = acc - (word & 65535)
            elif word & 1:
                change = word ^ acc
            elif prior == 1:
                change = word + last
            elif prior == 2:
                change = word ^ (last & 65535)
            else:
                change = word - acc
            new_total = (total + change) & MASK
            rows[index] = key + 3, word ^ (change & MASK), new_total
            acc ^= new_total
            prior, last = tag, word
    return b''.join(pack('<3Q', *row) for row in rows)


def ribbon(seed):
    words = [next(splitmix(seed + i)) for i in range(16)]
    count = 1 + seed % 8
    # Collapse the three base adjustments to one index into the original.
    start = 1 + sum(seed // radix % 3 for radix in (8, 24, 72))
    prior = seed ^ 37
    for i in range(count):
        x = words[start + i] ^ prior
        kind = (i + seed // 16) % 4
        signed = (x & 0x7fff) - (x & 0x8000)
        step = (x ^ 37, -signed, (x & 255) * 257, (1 << 63) + 1)[kind]
        if i == count // 2:
            step = (step + prior) ^ 37
        prior = step & MASK
        words[start + i] = (words[start + i] + prior) & MASK
    return pack('<16Q', *words)


def hinge(seed):
    bits = seed % 64
    rounds = 1 << (seed // 64 % 6)
    x, y = (next(splitmix(seed + i)) for i in range(2))
    out = bytearray(512)
    for i in range(rounds):
        sx = int.from_bytes(pack('<Q', x), 'little', signed=True)
        sy = int.from_bytes(pack('<Q', y), 'little', signed=True)
        active = not (y & (1 << bits))
        right = sx >> bits
        left = y << ((bits + i) % 64)
        a = (y ^ (right + (x >> bits) if sx < sy or active else left)) & MASK
        b = (x + (left if x < y and active else right)) & MASK
        x, y = a, b
        out[16 * i:16 * (i + 1)] = pack('<QQ', a, b)
    return out


def shuttle(seed):
    base, salt = (next(splitmix(seed + i)) for i in range(2))
    cells = []
    for i in range(4):
        cells.append(((base + i) & MASK, salt ^ (257 * i)))
        cells.append(((base - i) & MASK, (salt + 65535 * i) & MASK))
    first = seed % 8
    second = (first + 1 + seed // 8 % 7) % 8
    lo, hi = salt, base
    for lap in range(1 + seed // 64 % 8):
        divisor = (lap + seed // 8 % 257) | 1
        shift = (seed + lap) % 64
        for dst, src in ((first, second), (second, first)):
            a, b = cells[dst]
            c, d = cells[src]
            narrow = int.from_bytes(pack('<Q', c)[:2], 'little', signed=True)
            x, y = a ^ hi, (d + lo) & MASK
            sx = int.from_bytes(pack('<Q', x), 'little', signed=True)
            rem = y % divisor
            left = (((b ^ y) << shift) + rem) & MASK
            right = ((sx >> shift) ^ (x // divisor)) & MASK
            cells[dst] = (x ^ narrow) & MASK, left
            cells[src] = right, (y + rem) & MASK
            lo = (left + right) & MASK
            hi = cells[src][1] ^ cells[dst][0]
    return pack('<18Q', *(word for pair in cells for word in pair), lo, hi)


def abacus(seed):
    divisor = (3 + seed // 128 % 127) * (-1 if seed & 64 else 1)
    a = next(splitmix(seed))
    b = a ^ (divisor & MASK)
    words = bytearray(320)
    for i in range(8):
        x = (a + (b ^ (i * 65537))) & MASK
        sx = (x ^ (1 << 63)) - (1 << 63)
        n = (seed + i) % 64
        if n % 4 == 0:
            left, right = divisor, n
        elif n % 4 == 1:
            q, r = divmod(abs(sx), abs(divisor))
            left = -q if (sx < 0) != (divisor < 0) else q
            right = -r if sx < 0 else r
        elif n % 4 == 2:
            left, right = ((x & 255) ^ 128) - 128, x & 255
        else:
            left, right = sx >> n, x << n
        a, b = (b + left) & MASK, (a ^ right) & MASK
        at = (i + seed % 3) * 32
        words[at:at + 32] = pack('<4Q', left & MASK, right & MASK, a, b)
    return words


def splice(seed):
    x = next(splitmix(seed))
    buf = bytearray()
    for i in range(6):
        y = (x + 257 * i) & MASK
        buf.extend(pack('<4Q', y, y ^ x, *divmod(x, i + 1)))
    start = 32 + seed // 8 % 32
    length = seed % 65 + 1
    buf[start:start + length] = bytes([x & 255]) * length
    # Slice assignment snapshots the entire source before the write.
    # The generated loop instead walks back to front for right shifts.
    n = seed % 129
    src, dst = 32, 160 - n
    if seed % 2:
        src, dst = dst, src
    buf[dst:dst + n] = buf[src:src + n]
    return buf


def weave(seed):
    x = next(splitmix(seed))
    buf = bytearray()
    shift = seed % 64
    for j in range(4):
        y = (x + 65537 * j) & MASK
        signed = (y ^ (1 << 63)) - (1 << 63)
        buf.extend(pack('<QqQQ', (y << shift) & MASK, signed >> shift, *divmod(y, j + 3)))
    # Unlike splice, each write can supply a later read. The initial
    # bytes at the leading or trailing edge repeat across the window.
    period = 1 + seed // 2 % 96
    if seed & 1:
        buf[16:112] = (buf[112 - period:112] * 96)[-96:]
    else:
        buf[16:112] = (buf[16:16 + period] * 96)[:96]
    return buf


def braid(seed):
    x = next(splitmix(seed))
    buf = bytearray()
    shift = seed % 64
    for i in range(3):
        y = x ^ (65537 * i)
        signed = (y ^ (1 << 63)) - (1 << 63)
        q, r = divmod(abs(signed), 3 + i)
        buf += pack('<QqqQ', (y << shift) & MASK, -q if signed >= 0 else q,
                    -r if signed < 0 else r, y >> shift)
    width = seed % 81
    first = 8 + x % (81 - width)
    buf[first:first + width] = bytes([x & 255]) * width
    # Swapping overlapping windows rotates each residue class separately.
    # Some chains have one more byte than others when the gap doesn't divide 80.
    gap = 1 + seed // 2 % 80
    for start in range(8, 8 + gap):
        chain = buf[start:88:gap]
        pivot = -1 if seed & 1 else 1
        buf[start:88:gap] = chain[pivot:] + chain[:pivot]
    return buf


def check_shuttle(case, seed, root):
    # Only the second call in the loop gets two exclusive loans to one
    # cell. Its first call still has disjoint, simultaneously live loans.
    first = seed % 8
    second = (first + 1 + seed // 8 % 7) % 8

    def loan(i):
        side = ('left', 'right')[i % 2]
        return f'(mut-ref (at pairs {i // 2} {side}))'

    source = (case / 'shuttle.blade').read_text()
    site = f'{loan(second)} {loan(first)}'
    assert source.count(site) == 1
    path, image = case / 'exclusive.blade', case / 'exclusive'
    path.write_text(source.replace(site, f'{loan(second)} {loan(second)}'))
    region = f'pairs bytes [{16 * second}, {16 * second + 16})'
    for compiler, tier in NATIVE[:2]:
        denial = checked(root / compiler, tier, '--nonfunc', path, '-o', image,
                         status=24, error=None)
        assert not image.exists() and not denial.stdout
        assert b'overlapping call loans' in denial.stderr
        assert f'{region} and {region}'.encode() in denial.stderr, (seed, denial.stderr)


def tandem(seed):
    words = [next(splitmix(seed + i)) for i in range(16)]
    cells = [words[i:i + 2] for i in range(0, len(words), 2)]
    first = seed % 8
    second = (first + 1 + seed // 8 % 7) % 8
    salt = seed
    for dst, src in ((first, second), (second, first)):
        a, b = cells[dst]
        x, y = cells[src]
        low = a ^ y ^ salt
        high = (b | x) ^ low
        salt = (low ^ high) & 255
        cells[dst] = low, high
    return pack('<17Q', *(word for cell in cells for word in cell), salt)


def check_tandem(case, seed, root):
    assert checked(case / 'tandem').stdout == tandem(seed), seed
    assert not checked(case / 'tandem', 'trap', status=255).stdout
    # Turn the first shared loan into an exact overlap. The second call
    # deliberately exchanges the roles of these two disjoint cells.
    dst = seed % 8
    src = (dst + 1 + seed // 8 % 7) % 8

    def shared(i):
        side = ('left', 'right')[i % 2]
        return f'(ref (at pairs {i // 2} {side}))'

    src_text = (case / 'tandem.blade').read_text()
    assert src_text.count(shared(src)) == src_text.count(shared(dst)) == 1
    bad = case / 'overlap.blade'
    bad.write_text(src_text.replace(shared(src), shared(dst)))
    image = case / 'overlap'
    region = f'pairs bytes [{16 * dst}, {16 * dst + 16})'
    for compiler, tier in (NATIVE[0], NATIVE[2]):
        denial = checked(root / compiler, tier, '--nonfunc', case / 'move.blade', bad,
                         '-o', image, status=24, error=None)
        assert not denial.stdout and not image.exists()
        assert b'error[E024]: overlapping call loans' in denial.stderr
        assert f'{region} and {region}'.encode() in denial.stderr, (seed, denial.stderr)
    return dst, src, bool(seed & 64)


def check_neighbor(case, seed, root):
    # Move the adjacent loan one cell toward the pair. The two regions
    # now overlap by exactly eight bytes, at the near endpoint.
    source = (case / 'spin.blade').read_text()
    old, new, start = ('2 left', '1 right', 24) if seed & 64 else ('0 right', '1 left', 16)
    site = f'(mut-ref (at pairs {old}))'
    assert source.count(site) == 1
    path, image = case / 'contained.blade', case / 'contained'
    path.write_text(source.replace(site, f'(mut-ref (at pairs {new}))'))
    conflict = f'pairs bytes [{start}, {start + 8}) and pairs bytes [16, 32)'.encode()
    for compiler, tier in (('blade1', '--internal-dev'), ('blade_rel', 'build')):
        denied = checked(root / compiler, tier, '--nonfunc', path, '-o', image,
                         cwd=ROOT, status=24, error=None)
        assert not image.exists() and not denied.stdout
        assert b'overlapping call loans' in denied.stderr and conflict in denied.stderr


def lane_result(words, shift):
    # Independent scalar model: the first two words are the exclusive
    # destination, followed by the entire checked slice, including gaps.
    lo, hi, start, size, *cells, strict = words
    mask = (1 << 32) - 1
    carry = hi >> 31
    for i in range(start, start + size):
        word = cells[i]
        if i - start == strict:
            assert word and word % 2 == 0
            lo = word
        if not word:
            lo, hi = hi, lo
        elif word & 1:
            lo -= word >> shift
            hi ^= word << shift
        else:
            lo += word << shift
            hi ^= word >> shift
        hi &= mask
        lo &= mask
        cells[i] = (lo ^ (hi << 1)) & mask
    lo ^= carry
    hi = (hi + 2 * lo) & mask
    return pack('<14I', hi ^ (lo >> 31), lo, hi, start, size, *cells, strict)


def check_lanes(work, root, sim):
    # Sweep every immediate, including the two endpoints. The freestanding
    # simulator takes the same six metadata words as the Wasm32 runner.
    base = ROOT / 'test/blade/fuzz'
    template = (base / 'lanes.blade').read_text()
    src = work / 'lanes.blade'
    header = pack('<6I', 32768, 32776, 11, 52, 32768, 52)
    for shift in range(32):
        prog = template.replace(' n 1)', f' n {shift})').replace(' n 31)', f' n {shift})')
        assert all(prog.count(f'({op} n {shift})') == 2 for op in ('<<', '>>'))
        src.write_text(prog)
        image, arm = work / 'image', work / 'arm'
        checked(root / 'blade_rel', 'build', '--target=arm64', src, '-o', image)
        checked(sim, image, arm)
        src.write_text(prog.replace('(export run)', '(export run Pair)'))
        dev, rel = work / 'dev', work / 'rel'
        for compiler, tier, exe in (('blade1', '--internal-dev', dev), ('blade_rel', 'build', rel)):
            checked(root / compiler, tier, '--nonfunc', src, base / 'run_lanes.blade', '-o', exe)
        rng = splitmix(shift)
        for index in range(8):
            words = [next(rng) & 0xffffffff for _ in range(13)]
            start = shift % (8 - index)
            words[2:4] = [start, 8 - start]
            words[12] = index
            slot = 4 + start + index
            words[4 + start] = 0
            words[slot] = (words[slot] & ~1) or 2
            expected = lane_result(words, shift)
            for exe, prefix, trap in ((arm, header, 65), (dev, b'', 255), (rel, b'', 255)):
                data = prefix + pack('<13I', *words)
                assert checked(exe, data=data).stdout == expected, (exe, shift, index)
                bad = bytearray(data)
                bad[len(prefix) + 4 * slot] |= 1
                assert not checked(exe, data=bad, status=trap).stdout


def check_literals(case, source, kind, root):
    # An explicit narrowing cast is legal. A payload literal must fit as is.
    limit = 1 << (int(kind[1:]) - kind.startswith('i'))
    path = case / 'literal.blade'
    image = case / 'literal'
    for ctor in ('Item.Some', 'Reply.Err'):
        site = f'({ctor} ({kind} raw))'
        assert source.count(site) == 1
        for compiler, tier in (('blade1', '--internal-dev'), ('blade_rel', 'build')):
            cmd = root / compiler, tier, '--nonfunc', '--std', path, '-o', image
            path.write_text(source.replace(site, f'({ctor} {limit - 1})'))
            checked(*cmd, cwd=ROOT)
            image.unlink()
            path.write_text(source.replace(site, f'({ctor} {limit})'))
            denial = checked(*cmd, cwd=ROOT, status=21, error=None)
            assert not denial.stdout and not image.exists()
            assert f"enum payload literal out of range: expected '{kind}'".encode() in denial.stderr


def check_reduction(work, root, name, mask):
    # An error in the final image must not keep earlier, unrelated features
    # alive just because they produced progress messages before the failure.
    source = (ROOT / 'test/property/cross_fuzz.blade').read_text()
    site = f'({name}-model seed)'
    assert source.count(site) == 1
    stale = work / 'stale.blade'
    stale.write_text(source.replace(site, f'({name}-model (+ seed 1))'))
    checked(root / 'blade_rel', 'build', '--std', 'test/blade/support.blade',
            'test/runner/process.blade', stale, '-o', work / 'stale', cwd=ROOT)
    directory = f'reduce-{name}'
    result = checked('./stale', directory, '--replay', '2a', cwd=work,
                     status=1, error=None, timeout=30)
    assert f'minimal --trial 2a {mask:x}'.encode() in result.stderr.splitlines(), result.stderr
    file = f'{name}.blade'
    assert (work / directory / file).read_bytes() == (work / 'seed-2a' / file).read_bytes()
    if name == 'tandem':
        provider = work / directory / 'move.blade'
        assert provider.read_bytes() == (work / 'seed-2a/move.blade').read_bytes()
    else:
        assert not (work / directory / 'move.blade').exists()
    if name == 'checkpoint':
        issuer = work / directory / 'issuer.blade'
        assert issuer.read_bytes() == (work / 'seed-2a/issuer.blade').read_bytes()
    else:
        assert not (work / directory / 'issuer.blade').exists()
    phases = {'features', 'flow', 'spin', 'division', 'orbit', 'tandem', 'ribbon',
              'checkpoint', 'caravan', 'hinge', 'shuttle', 'abacus', 'splice', 'weave', 'braid'}
    for other in phases - {name}:
        assert not (work / directory / f'{other}.blade').exists()


def check_cross_fuzz(tmp, root):
    work = tmp / 'cross-fuzz'
    work.mkdir()
    (work / 'build').symlink_to(root, target_is_directory=True)
    (work / 'src').symlink_to(ROOT / 'src', target_is_directory=True)
    checked(root / 'blade_rel', 'build', '--std', 'test/blade/support.blade',
            'test/runner/process.blade', 'test/property/cross_fuzz.blade',
            '-o', work / 'cross', cwd=ROOT)
    # Cover every ordered payload pair and all 64 shifts on both sides.
    seeds = (*range(3072), *(MASK - i for i in range(129, 1, -1)), 1 << 63, MASK - 1, MASK)
    loans = set()
    for seed in seeds:
        case = work / f'seed-{seed:x}'
        checked('./cross', case.name, '--trial', f'{seed:x}', '1ffffffff', cwd=work)
        value, error = TYPES[seed % 9], TYPES[(seed // 9) % 9]
        source = (case / 'features.blade').read_text()
        assert f'(instance Maybe Option {value})' in source
        assert f'(instance Outcome Result {value} {error})' in source
        expected = copies(seed) + choices(seed, value, error)
        actual = checked(case / 'features').stdout
        assert actual == expected, (seed, value, error, actual.hex(), expected.hex())
        source = (case / 'flow.blade').read_text()
        assert f'(instance Item Option {value})' in source
        assert f'(instance Reply Result {value} {error})' in source
        expected = flow(seed, value, error)
        actual = checked(case / 'flow').stdout
        assert actual == expected, (seed, value, error, actual.hex(), expected.hex())
        assert not checked(case / 'flow', 'trap', status=255).stdout
        expected = spin(seed, value, error)
        actual = checked(case / 'spin').stdout
        assert actual == expected, (seed, actual.hex(), expected.hex())
        assert not checked(case / 'spin', 'trap', status=255).stdout
        for name, model, traps in (('division', division, 4), ('orbit', orbit, 3),
                                   ('ribbon', ribbon, 6), ('checkpoint', checkpoint, 2),
                                   ('caravan', caravan, 4), ('hinge', hinge, 2),
                                   ('shuttle', shuttle, 3), ('abacus', abacus, 4),
                                   ('splice', splice, 4), ('weave', weave, 4),
                                   ('braid', braid, 4)):
            assert checked(case / name).stdout == model(seed), (name, seed)
            for n in range(1, traps + 1):
                assert not checked(case / name, *(['trap'] * n), status=255).stdout
        if seed in (0, 1, 8, MASK):
            check_arithmetic_errors(case, root)
        check_shuttle(case, seed, root)
        check_neighbor(case, seed, root)
        loans.add(check_tandem(case, seed, root))
        if value == error and value not in ('bool', 'u64'):
            check_literals(case, source, value, root)
        conflict = checked(root / 'blade_rel', 'audit', '--strict', '--nonfunc', '--std',
                           case / 'alias.blade', cwd=work, status=24, error=None)
        offset = (seed % 7) * 16 + (seed & 8)
        region = f'pairs bytes [{offset}, {offset + 8})'
        assert f'{region} and {region}'.encode() in conflict.stderr, (seed, conflict.stderr)
    # The first 25 feature bits still select exactly the old cases.
    checked('./cross', 'legacy', '--trial', '2a', '1ffffff', cwd=work)
    legacy = work / 'legacy'
    current = work / 'seed-2a'
    for name in ('case', 'features', 'alias', 'flow', 'spin', 'division', 'orbit',
                 'move', 'tandem', 'ribbon'):
        file = f'{name}.blade'
        assert (current / file).read_bytes() == (legacy / file).read_bytes()
    for name in ('issuer', 'checkpoint', 'caravan'):
        assert not (legacy / f'{name}.blade').exists()
    checked('./cross', 'previous', '--trial', '2a', '7ffffff', cwd=work)
    previous = work / 'previous'
    assert not (previous / 'hinge.blade').exists()
    for name in ('case', 'features', 'alias', 'flow', 'spin', 'division', 'orbit',
                 'move', 'tandem', 'ribbon', 'issuer', 'checkpoint', 'caravan'):
        file = f'{name}.blade'
        assert (previous / file).read_bytes() == (current / file).read_bytes()
    checked('./cross', 'pre-shuttle', '--trial', '2a', 'fffffff', cwd=work)
    old = work / 'pre-shuttle'
    assert not (old / 'shuttle.blade').exists()
    for file in old.glob('*.blade'):
        if file.name != 'formatted.blade':
            assert file.read_bytes() == (current / file.name).read_bytes(), file.name
    checked('./cross', 'pre-abacus', '--trial', '2a', '1fffffff', cwd=work)
    old = work / 'pre-abacus'
    assert not (old / 'abacus.blade').exists()
    for file in old.glob('*.blade'):
        if file.name != 'formatted.blade':
            assert file.read_bytes() == (current / file.name).read_bytes(), file.name
    checked('./cross', 'pre-splice', '--trial', '2a', '3fffffff', cwd=work)
    old = work / 'pre-splice'
    assert not (old / 'splice.blade').exists()
    for file in old.glob('*.blade'):
        if file.name != 'formatted.blade':
            assert file.read_bytes() == (current / file.name).read_bytes(), file.name
    checked('./cross', 'pre-weave', '--trial', '2a', '7fffffff', cwd=work)
    old = work / 'pre-weave'
    assert not (old / 'weave.blade').exists()
    for file in old.glob('*.blade'):
        if file.name != 'formatted.blade':
            assert file.read_bytes() == (current / file.name).read_bytes(), file.name
    checked('./cross', 'pre-braid', '--trial', '2a', 'ffffffff', cwd=work)
    old = work / 'pre-braid'
    assert not (old / 'braid.blade').exists()
    for file in old.glob('*.blade'):
        if file.name != 'formatted.blade':
            assert file.read_bytes() == (current / file.name).read_bytes(), file.name
    assert len(loans) == 8 * 7 * 2  # Every disjoint pair in both argument orders.
    sim = work / 'sim'
    checked(root / 'blade_rel', '--internal-dev', ROOT / 'test/arm64/sim.blade', '-o', sim)
    check_lanes(work, root, sim)
    check_cascade(work, root, sim)
    check_lattice(work, root, sim)
    check_conveyor(work, root, sim)
    check_ratchet(work, root, sim)
    check_carousel(work, root, sim)
    check_pivot(work, root, sim)
    check_reduction(work, root, 'flow', 1 << 19)
    check_reduction(work, root, 'spin', 1 << 20)
    check_reduction(work, root, 'division', 1 << 21)
    check_reduction(work, root, 'orbit', 1 << 22)
    check_reduction(work, root, 'tandem', 1 << 23)
    check_reduction(work, root, 'ribbon', 1 << 24)
    check_reduction(work, root, 'checkpoint', 1 << 25)
    check_reduction(work, root, 'caravan', 1 << 26)
    check_reduction(work, root, 'hinge', 1 << 27)
    check_reduction(work, root, 'shuttle', 1 << 28)
    check_reduction(work, root, 'abacus', 1 << 29)
    check_reduction(work, root, 'splice', 1 << 30)
    check_reduction(work, root, 'weave', 1 << 31)
    check_reduction(work, root, 'braid', 1 << 32)
    print(f'cross_feature_seeds={len(seeds)}')


if __name__ == '__main__':
    if len(sys.argv) > 2:
        raise SystemExit('usage: cross_fuzz.py [path/to/blade_rel]')
    compiler = Path(sys.argv[1]).resolve() if len(sys.argv) == 2 else ROOT / 'build/blade_rel'
    if compiler.name != 'blade_rel':
        raise SystemExit('expected path to blade_rel')
    with workspace() as tmp:
        check_cross_fuzz(tmp, compiler.parent)
