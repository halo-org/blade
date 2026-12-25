"""Finite domains: x is argc - 1. Oracles do not use either compiler."""
from dataclasses import dataclass
from functools import reduce
from math import factorial, gcd
from operator import xor


@dataclass(frozen=True)
class Case:
    name: str
    source: str
    results: tuple


def program(name, n, body, result, helpers='', uses=''):
    src = f'''(module {name} (export main) (import) {helpers}
      (fn main (params (x u64)) u64 (uses {uses})
        (bounds (stack 65536) (heap 0) (steps 80000))
        (spec (requires (< x {n})) (ensures (< result 256)))
        (body {body})))'''
    return Case(name, src, tuple(result(i) for i in range(n)))


def baseline(examples):
    def sorted_sum(x):
        return sum(i * val for i, val in enumerate(sorted([x, *range(1, 8)]), 1))

    for name, expected in {
        'double': range(0, 24, 2),
        'fib': (0, 1, 1, 2, 3, 5, 8, 13, 21, 34, 55, 89),
        'gcd': map(lambda i: gcd(i, 24), range(15, 25)),
        'quicksort': map(sorted_sum, range(4)),
        "scan": [reduce(xor, b"Blade!\n")],
        'slab': [1],
    }.items():
        yield Case(name, (examples / (name + '.blade')).read_text(), tuple(expected))

    yield program('Square', 16, '(return (* x x))', lambda x: x*x)
    yield program('Distance', 16, '''
        (if (< x 7) (body (return (- 7 x))) (body (return (- x 7))))''',
        lambda x: abs(7-x))
    yield program('Clamp', 16, '''
        (var a u64 x)
        (when (< a 3) (body (set! a 3)))
        (when (> a 12) (body (set! a 12)))
        (return a)''', lambda x: max(3, min(12, x)))
    yield program('Wide', 16, '''
        (let big (+ 9223372036854775808 x))
        (if (< big 9223372036854775816)
            (body (return (^ big 9223372036854775823)))
            (body (return (- big 9223372036854775808))))''',
        lambda x: 15-x if x < 8 else x)
    yield program('Swap', 16, '''
        (var a u64 x) (var b u64 15)
        (set! a (^ a b)) (set! b (^ a b)) (set! a (^ a b))
        (return (+ (* a 16) b))''', lambda x: 240+x)
    yield program('Gray', 16, '''
        (var q u64 0) (var r u64 x)
        (while (>= r 2) (body (set! r (- r 2)) (set! q (+ q 1))))
        (return (^ q x))''', lambda x: x ^ (x >> 1))
    yield program('Series', 16, '''
        (var s u64 0)
        (for i 0 x (invariant (<= i x)) (body (set! s (+ s i))))
        (return s)''', lambda x: sum(range(x)))
    yield program('Power', 8, '''
        (var p u64 1) (for i 0 x (body (set! p (* p 2)))) (return p)''',
        lambda x: 1 << x)
    yield program('Triangular', 16, '''
        (var count u64 0)
        (for i 0 x (body (for j 0 i (body (set! count (+ count 1))))))
        (return count)''', lambda x: x*(x-1)//2)
    yield program('Squares', 9, '''
        (var s u64 0) (var i u64 x)
        (while (> i 0) (body (set! s (+ s (* i i))) (set! i (- i 1))))
        (return s)''', lambda x: sum(i*i for i in range(x+1)))
    yield program('Factorial', 6, '(return (fac x))', factorial, '''
      (fn fac (params (n u64)) u64 (uses)
        (bounds (stack 32768) (heap 0) (steps 1024))
        (body (when (== n 0) (body (return 1)))
              (return (* n (fac (- n 1))))))''')
    yield program('Tail', 16, '(return (sum x 0))', lambda x: x*(x+1)//2, '''
      (fn sum (params (n u64) (acc u64)) u64 (uses)
        (bounds (stack 32768) (heap 0) (steps 2048))
        (body (when (== n 0) (body (return acc)))
              (return (sum (- n 1) (+ acc n)))))''')
    yield program('Decimal', 10, '''
        (var tok (array u64 4) (values 49 50 (+ 48 x) 59))
        (var value u64 0)
        (for i 0 (len tok) (body
          (let c (at tok i))
          (when (== c 59) (body (return value)))
          (assert (>= c 48)) (assert (<= c 57))
          (set! value (+ (* 10 value) (- c 48)))))
        (return 255)''', lambda x: int('12' + str(x)))
    yield program('Histogram', 4, '''
        (var a (array u64 6) (values 1 3 0 3 1 3))
        (var hist (array u64 4) (values 0 0 0 0))
        (for i 0 (len a) (body
          (let k (at a i)) (put hist k (+ (at hist k) 1))))
        (return (at hist x))''', [1, 2, 0, 3].__getitem__)
    yield program('Dot', 16, '''
        (var a (array u64 3) (values x 1 2))
        (var b (array u64 3) (values 13 5 7))
        (var s u64 0)
        (for i 0 (len a) (body (set! s (+ s (* (at a i) (at b i))))))
        (return s)''', lambda x: 13*x+19)
    yield program('Reverse', 6, '''
        (var a (array u64 6) (values 9 8 7 6 5 4))
        (for i 0 3 (body
          (let j (- 5 i)) (let v (at a i))
          (put a i (at a j)) (put a j v)))
        (return (at a x))''', lambda x: 4+x)
    yield program('Search', 16, '''
        (var a (array u64 5) (values 1 3 5 7 9))
        (for i 0 (len a) (body
          (when (== x (at a i)) (body (return i)))))
        (return 255)''', lambda x: x//2 if x in range(1, 10, 2) else 255)
    yield program('Cycle', 16, '''
        (var next (array u64 4) (values 2 0 3 1))
        (var k u64 0)
        (for i 0 x (body (set! k (at next k))))
        (return k)''', lambda x: [0, 2, 3, 1][x%4])
    yield program('Divisors', 16, '''
        (var count u64 0)
        (for d 1 (+ x 1) (body
          (var r u64 x)
          (while (>= r d) (body (set! r (- r d))))
          (when (== r 0) (body (set! count (+ count 1))))))
        (return count)''', lambda x: sum(x % i == 0 for i in range(1, x+1)))


def extended(sha_source):
    import hashlib
    import re
    import struct

    yield program('Record', 16, '''
        (var p Pair (Pair x 1))
        (set! (field p right) (+ (field p left) (field p right)))
        (return (* (field p left) (field p right)))''', lambda x: x*(x+1),
        '(struct Pair (layout 16 8) (left u64 0) (right u64 8))')
    yield program('Window', 4, '''
        (var buf (array u64 6) (values 33 4 9 16 25 77))
        (var s (slice u64) (window buf 1 4))
        (assert (== (len s) 4)) (return (at s x))''', lambda x: (x+2)**2)
    yield program('MutWindow', 4, '''
        (var buf (array u64 6) (values 33 4 9 16 25 77))
        (var s (mut-slice u64) (window buf 1 4))
        (put s x (+ (at s x) 1))
        (return (at buf (+ x 1)))''', lambda x: (x+2)**2+1)

    def io_result(x):
        data = struct.pack('<QQ', x+65, x*x)
        return x, data, b'', {'result': data}

    yield program('Files', 16, '''
        (var out (array u64 2) (values (+ 65 x) (* x x)))
        (let fd (openat 4294967196 "result" 577 420))
        (call write fd out) (call close fd)
        (call write 1 out) (return x)''', io_result, uses='stdout files')

    # One block for "aba" through "abp", including "abc". Use 64-bit
    # slots to expose every digest word, not just an eight-bit exit code.
    constants = re.findall(r'0x[0-9a-f]{8}', sha_source)
    if len(constants) != 72:
        raise ValueError('missing SHA-256 constants')
    k, iv = ' '.join(constants[:64]), ' '.join(constants[64:])
    w = ['(+ 0x61626180 (* x 256))'] + ['0']*14 + ['24'] + ['0']*48
    init = ' '.join(f'(var {c} u64 (at out {i}))' for i, c in enumerate('abcdefgh'))
    final = ' '.join(f'(put out {i} (& (+ (at out {i}) {c}) 0xffffffff))'
                     for i, c in enumerate('abcdefgh'))

    def sha_result(x):
        digest = hashlib.sha256(b'ab' + bytes([97+x])).digest()
        return 0, struct.pack('<8Q', *struct.unpack('>8I', digest)), b'', {}

    yield program('Sha256', 16, f'''
        (var out (array u64 8) (values {iv}))
        (var k (array u64 64) (values {k}))
        (var w (array u64 64) (values {' '.join(w)}))
        (for i 16 64 (body
          (let j (at w (- i 15))) (let l (at w (- i 2)))
          (let s0 (^ (ror32 j 7) (^ (ror32 j 18) (>> j 3))))
          (let s1 (^ (ror32 l 17) (^ (ror32 l 19) (>> l 10))))
          (put w i (& (+ (+ (at w (- i 16)) s0) (+ (at w (- i 7)) s1)) 0xffffffff))))
        {init}
        (for i 0 64 (body
          (let s1 (^ (ror32 e 6) (^ (ror32 e 11) (ror32 e 25))))
          (let choose (^ (& e f) (& (^ e 0xffffffff) g)))
          (let t1 (+ (+ h s1) (+ choose (+ (at k i) (at w i)))))
          (let s0 (^ (ror32 a 2) (^ (ror32 a 13) (ror32 a 22))))
          (let majority (^ (& a b) (^ (& a c) (& b c))))
          (let t2 (+ s0 majority))
          (set! h g) (set! g f) (set! f e) (set! e (& (+ d t1) 0xffffffff))
          (set! d c) (set! c b) (set! b a) (set! a (& (+ t1 t2) 0xffffffff))))
        {final}
        (call write 1 out) (return 0)''', sha_result, uses='stdout')
