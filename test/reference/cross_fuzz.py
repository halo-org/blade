"""Independent byte and scalar models for the generated cross-feature images."""

from itertools import cycle, islice
from struct import pack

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


def flow(seed, value, error):
    a, b = edge(value), edge(error)
    raw = (0, 1, a - 1, a, a + 1, b - 1, b, b + 1,
           2 * a - 1, 2 * b - 1, MASK, next(splitmix(seed)))
    # Each word goes through None/Err, Some/Err, then Some/Ok. Preserve
    # both canaries and all zero padding outside the returned subwindow.
    words = [37] + [0] * 38 + [83]
    pos = 1 + seed % 3
    state = seed
    for word in raw:
        ok, err = widen(value, word), widen(error, word)
        for delta in (err, ok ^ err, ok):
            left = state + delta
            state = (left + (delta ^ (17 * left))) & MASK
            words[pos] = state
            pos += 1
    return pack('<40Q', *words)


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


def check_reduction(work, root):
    # An error in the final image must not keep earlier, unrelated features
    # alive just because they produced progress messages before the failure.
    source = (ROOT / 'test/property/cross_fuzz.blade').read_text()
    site = '(flow-model seed)'
    assert source.count(site) == 1
    stale = work / 'stale.blade'
    stale.write_text(source.replace(site, '(flow-model (+ seed 1))'))
    checked(root / 'blade_rel', 'build', '--std', 'test/blade/support.blade',
            'test/runner/process.blade', stale, '-o', work / 'stale', cwd=ROOT)
    result = checked('./stale', 'reduce', '--replay', '2a', cwd=work,
                     status=1, error=None, timeout=30)
    assert b'minimal --trial 2a 80000' in result.stderr.splitlines(), result.stderr
    assert (work / 'reduce/flow.blade').read_bytes() == (work / 'seed-2a/flow.blade').read_bytes()
    assert not (work / 'reduce/features.blade').exists()


def check_cross_fuzz(tmp, root):
    work = tmp / 'cross-fuzz'
    work.mkdir()
    (work / 'build').symlink_to(root, target_is_directory=True)
    (work / 'src').symlink_to(ROOT / 'src', target_is_directory=True)
    checked(root / 'blade_rel', 'build', '--std', 'test/blade/support.blade',
            'test/runner/process.blade', 'test/property/cross_fuzz.blade',
            '-o', work / 'cross', cwd=ROOT)
    # Every ordered pair of payload types plus a replay beyond the native sweep.
    seeds = (*range(len(TYPES) ** 2), MASK)
    for seed in seeds:
        case = work / f'seed-{seed:x}'
        checked('./cross', case.name, '--trial', f'{seed:x}', 'fffff', cwd=work)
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
        if value == error and value not in ('bool', 'u64'):
            check_literals(case, source, value, root)
        conflict = checked(root / 'blade_rel', 'audit', '--strict', '--nonfunc', '--std',
                           case / 'alias.blade', cwd=work, status=24, error=None)
        offset = (seed % 7) * 16 + (seed & 8)
        region = f'pairs bytes [{offset}, {offset + 8})'
        assert f'{region} and {region}'.encode() in conflict.stderr, (seed, conflict.stderr)
    check_reduction(work, root)
    print(f'cross_feature_seeds={len(seeds)}')


if __name__ == '__main__':
    with workspace() as tmp:
        check_cross_fuzz(tmp, ROOT / 'build')
