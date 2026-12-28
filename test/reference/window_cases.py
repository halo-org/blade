"""Run the same bounded, nested-window oracle on the seed and native tiers."""

from itertools import product

from native_cli import Blade, ROOT, checked, workspace

WINDOW_SOURCE = '''(module Windows (export main) (import) (checked-slices)
  (fn main () u64 (uses linux) (bounds (stack 2048) (steps 65536))
    (let (mut data) (type (array u8 10)))
    (for i 0 10 (set! (at data i) (u8 (+ i 65))))
    (let (mut pos) (type u64 (len (argv 2))))
    (let (mut size) (type u64 (len (argv 3))))
    (when (== pos 11) (set! pos 0xffffffffffffffff))
    (when (== size 11) (set! size 0xffffffffffffffff))
    (let inner (window (window data 2 (len (argv 1))) pos size))
    (when (> (len inner) 0) (set! (at inner 0) 33))
    (let _ (write 1 inner)) (let _ (write 1 data)) (len inner)))'''


def check_windows(image):
    # Parent lengths 0..8 leave different amounts of unused tail; length 9
    # fails at the outer window even for an empty inner window. The extra
    # argument length 11 encodes UINT64_MAX without overflowing Python.
    valid = invalid = 0
    sizes = (*range(11), (1 << 64) - 1)
    for length, pos, size in product(range(10), range(12), range(12)):
        cmd = [image, 'a' * length, 'b' * pos, 'c' * size]
        start, count = sizes[pos], sizes[size]
        if length > 8 or start + count > length:
            assert checked(*cmd, status=255).stdout == b'', cmd
            invalid += 1
            continue
        data = bytearray(b'ABCDEFGHIJ')
        parent = memoryview(data)[2:2 + length]
        inner = parent[start:start + count]
        if inner:
            inner[0] = ord('!')
        assert checked(*cmd, status=count).stdout == bytes(inner) + data, cmd
        valid += 1
    assert valid == sum((n + 1) * (n + 2) // 2 for n in range(9))
    assert invalid == 1440 - valid
    print(f'window_image={image.name} window_valid={valid} window_trapped={invalid}')


WORD_SOURCE = '''(module Words (export main) (import) (checked-slices)
  (fn amount ((n u64)) u64 (bounds (stack 128) (steps 128))
    (when (== n 11) (return 0xffffffffffffffff))
    (when (== n 12) (return 0xfffffffffffffffe))
    (when (== n 13) (return 0x8000000000000000))
    (when (== n 14) (return 0x4000000000000000))
    (when (== n 15) (return 0x2000000000000000)) (return n))
  (fn main () u64 (uses linux) (bounds (stack 4096) (steps 65536))
    (let (mut data) (type (array {word} 9)))
    (for i 0 9 (set! (at data i) ({word} (+ 0x1020304050607080 i))))
    (let base (amount (len (argv 1))))
    (let length (amount (len (argv 2))))
    (let pos (amount (len (argv 3))))
    (let size (amount (len (argv 4))))
    (let outer (window data base length))
    (let inner (window outer pos size))
    (when (> size 0)
      (set! (at inner 0) ({word} 0x1122334455667788))
      (set! (at outer (- (+ pos size) 1)) ({word} 0xffeeddccbbaa9988)))
    (let _ (write 1 (view-as u8 inner)))
    (let _ (write 1 (view-as u8 data)))
    (return (len inner))))'''


def word_windows(image, width):
    # An end position exactly equal to the parent length is legal only
    # for an empty window. Include additions that would wrap in u64.
    maximum = 2**64 - 1
    parents = [(0, 0), (0, 9), (1, 8), (3, 3), (4, 5), (8, 1), (9, 0),
               (9, 1), (10, 0), (maximum, 0), (maximum, 2), (1, maximum)]
    valid = trapped = 0
    original = len(parents)
    # Enumerate every legal parent, then exactly one element too many
    # for each base. No host-side index calculation uses wrapping arithmetic.
    extras = [(base, size) for base in range(10) for size in range(11 - base)]
    # An unchecked conversion from elements to bytes could alias index
    # zero at these offsets. Check the outer and inner ranges separately.
    sentinels = [maximum, maximum - 1, 2**63, 2**62, 2**61]
    lengths = {n: 11 + i for i, n in enumerate(sentinels)}
    for high in sentinels[1:]:
        extras.extend([(high, 0), (high, 3), (0, high), (high, high)])
    parents = list(dict.fromkeys(parents + extras))
    for index, (base, length) in enumerate(parents):
        if index == original:
            assert (valid, trapped) == (45, 228)

        end = min(length, 9)
        positions = sorted({0, 1, max(end - 1, 0), end, end + 1, maximum})
        pairs = list(product(positions, repeat=2))
        if index >= original and base + length <= 9:
            for high in sentinels[1:]:
                pairs.extend([(high, 0), (0, high), (high, high), (high, 2), (2, high)])
        for pos, size in pairs:
            args = ['x' * lengths.get(i, i) for i in (base, length, pos, size)]
            if base + length > 9 or pos + size > length:
                assert checked(image, *args, status=255).stdout == b'', args
                trapped += 1
                continue
            words = [0x1020304050607080 + i for i in range(9)]
            start = base + pos
            if size:
                words[start] = 0x1122334455667788
                words[start + size - 1] = 0xffeeddccbbaa9988
            # Check aliasing in both directions, including singleton
            # windows where the parent write must overwrite the child.
            expected = b''.join(x.to_bytes(8, 'little')[:width]
                                for x in words[start:start + size] + words)
            assert checked(image, *args, status=size).stdout == expected, args
            valid += 1
    assert (valid, trapped) == (365, 2913), (valid, trapped)
    return valid, trapped


def compare_tiers(cli):
    work = cli.exe.parent
    source = work / 'windows.blade'
    source.write_text(WINDOW_SOURCE)
    compilers = [('boot', work / 'lisp0', ROOT / 'boot/boot.lisp'),
                 ('dev', work / 'blade1', '--internal-dev'),
                 ('build', cli.exe, 'build'),
                 ('release', cli.exe, '--internal-release')]
    for name, exe, mode in compilers:
        image = work / f'windows-{name}'
        checked(exe, mode, source, '-o', image)
        check_windows(image)
    for width in (1, 2, 4, 8):
        word = f'u{8 * width}'
        source.write_text(WORD_SOURCE.format(word=word))
        for name, exe, mode in compilers:
            image = work / f'windows-{word}-{name}'
            checked(exe, mode, source, '-o', image)
            valid, trapped = word_windows(image, width)
            print(f'window_image={image.name} window_valid={valid} window_trapped={trapped}')


if __name__ == '__main__':
    with workspace() as directory:
        compare_tiers(Blade(directory))
