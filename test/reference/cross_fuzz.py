"""Independent byte and scalar models for the generated cross-feature images."""

from itertools import cycle, islice
from struct import pack

from native_cli import ROOT, checked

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


def choices(seed, value, error):
    def edge(kind):
        return 1 if kind == 'bool' else 1 << (int(kind[1:]) - 1)

    result = bytearray()
    inputs = (0, 1, edge(value), edge(error), MASK, next(splitmix(seed)))
    for i, raw in enumerate(inputs):
        x, y = widen(value, raw), widen(value, MASK - raw)
        result += pack('<6Q', x, y, x, y, y if i % 2 else x, widen(error, raw))
    return result


def check_cross_fuzz(tmp, root):
    work = tmp / 'cross-fuzz'
    work.mkdir()
    (work / 'build').symlink_to(root, target_is_directory=True)
    (work / 'src').symlink_to(ROOT / 'src', target_is_directory=True)
    checked(root / 'blade_rel', 'build', '--std', 'test/blade/support.blade',
            'test/runner/process.blade', 'test/property/cross_fuzz.blade',
            '-o', work / 'cross', cwd=ROOT)
    # All nine payload types in both slots, mixed widths, every count edge,
    # both overlaps at once and a replay beyond the native sweep's seed range.
    seeds = (*range(0, 81, 10), 1, 3, 5, 7, 42, 61, MASK)
    for seed in seeds:
        case = work / f'seed-{seed:x}'
        checked('./cross', case.name, '--trial', f'{seed:x}', '7ffff', cwd=work)
        value, error = TYPES[seed % 9], TYPES[(seed // 9) % 9]
        source = (case / 'features.blade').read_text()
        assert f'(instance Maybe Option {value})' in source
        assert f'(instance Outcome Result {value} {error})' in source
        expected = copies(seed) + choices(seed, value, error)
        actual = checked(case / 'features').stdout
        assert actual == expected, (seed, value, error, actual.hex(), expected.hex())
        conflict = checked(root / 'blade_rel', 'audit', '--strict', '--nonfunc', '--std',
                           case / 'alias.blade', cwd=work, status=24, error=None)
        offset = (seed % 7) * 16 + (seed & 8)
        region = f'pairs bytes [{offset}, {offset + 8})'
        assert f'{region} and {region}'.encode() in conflict.stderr, (seed, conflict.stderr)
    print(f'cross_feature_seeds={len(seeds)}')
