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


if __name__ == '__main__':
    with workspace() as directory:
        compare_tiers(Blade(directory))
