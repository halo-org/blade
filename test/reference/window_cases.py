"""Run the same bounded, nested-window oracle on the seed and native tiers."""

from itertools import product

from native_cli import checked

WINDOW_SOURCE = '''(module Windows (export main) (import) (checked-slices)
  (fn main () u64 (uses linux) (bounds (stack 2048) (steps 65536))
    (let (mut data) (type (array u8 10)))
    (for i 0 10 (set! (at data i) (u8 (+ i 65))))
    (let (mut pos) (type u64 (len (argv 2))))
    (let (mut size) (type u64 (len (argv 3))))
    (when (== pos 8) (set! pos 0xffffffffffffffff))
    (when (== size 8) (set! size 0xffffffffffffffff))
    (let inner (window (window data 2 (len (argv 1))) pos size))
    (when (> (len inner) 0) (set! (at inner 0) 33))
    (let _ (write 1 inner)) (let _ (write 1 data)) (len inner)))'''


def check_windows(image):
    # The backing array extends past every parent. A child that fits only
    # the backing array must still trap, including empty children past end.
    valid = invalid = 0
    for length in (0, 1, 5):
        sizes = (*range(length + 2), 8)  # 8 encodes UINT64_MAX in the probe
        for pos, size in product(sizes, repeat=2):
            cmd = [image, 'a' * length, 'b' * pos, 'c' * size]
            start = (1 << 64) - 1 if pos == 8 else pos
            count = (1 << 64) - 1 if size == 8 else size
            if start + count > length:
                assert checked(*cmd, status=255).stdout == b''
                invalid += 1
                continue
            data = bytearray(b'ABCDEFGHIJ')
            parent = memoryview(data)[2:2 + length]
            inner = parent[start:start + count]
            if inner:
                inner[0] = ord('!')
            assert checked(*cmd, status=count).stdout == bytes(inner) + data, cmd
            valid += 1
    print(f'window_image={image.name} window_valid={valid} window_trapped={invalid}')
