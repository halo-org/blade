"""Executable ghost predicates for S1 preconditions, invariants and postconditions."""
from functools import lru_cache
from hashlib import sha256
from math import isqrt

U32 = (1 << 32) - 1


def cube_root(n):
    lo, hi = 0, n
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if mid**3 <= n:
            lo = mid
        else:
            hi = mid
    return lo


primes = [p for p in range(2, 312) if all(p % d for d in range(2, isqrt(p)+1))]
IV = tuple(isqrt(p << 64) & U32 for p in primes[:8])
K = [cube_root(p << 96) & U32 for p in primes]


def rotate(x, n):
    return (x >> n) + ((x % (1 << n)) << (32 - n))


@lru_cache(maxsize=128)
def schedule(block):
    w = [int.from_bytes(block[i:i+4], 'big') for i in range(0, 64, 4)]
    for i in range(16, 64):
        x, y = w[i-15], w[i-2]
        s0 = rotate(x, 7) ^ rotate(x, 18) ^ (x >> 3)
        s1 = rotate(y, 17) ^ rotate(y, 19) ^ (y >> 10)
        w.append((w[i-16] + s0 + w[i-7] + s1) & U32)
    return w


@lru_cache(maxsize=128)
def rounds(state, block):
    states = [state]
    for word, k in zip(schedule(block), K, strict=True):
        a, b, c, d, e, f, g, h = states[-1]
        s1 = rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25)
        s0 = rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22)
        t1 = h + s1 + ((e & f) ^ (~e & g)) + k + word
        t2 = s0 + ((a & b) ^ (b & c) ^ (c & a))
        states.append(((t1+t2) & U32, a, b, c, (d+t1) & U32, e, f, g))
    return states


def compress(state, block):
    final = rounds(tuple(state), bytes(block))[-1]
    return [(a + b) & U32 for a, b in zip(state, final, strict=True)]


@lru_cache(maxsize=8)
def padded(msg):
    return msg + b'\x80' + bytes((-9-len(msg)) % 64) + (len(msg)*8).to_bytes(8, 'big')


@lru_cache(maxsize=8)
def prefixes(msg):
    data = padded(msg)
    states = [list(IV)]
    for b in range(0, len(data), 64):
        states.append(compress(states[-1], data[b:b+64]))
    return states


def occupied(used, i):
    return 0 <= i < 64 and bool(used[0] & (1 << i))


def first_free(used):
    return next((('Allocated', i) for i in range(64) if not occupied(used, i)), ('Full',))


def fifo(r):
    return [r[2 + (r[0]+i) % 64] for i in range(r[1])]


def search_window(a, x, lo, hi):
    return (0 <= lo <= hi <= len(a) and all(v < x for v in a[:lo])
            and all(v > x for v in a[hi:]))


def range_permutation(old, a, i, j):
    return (old[:i] == a[:i] and old[j:] == a[j:] and sorted(old[i:j]) == sorted(a[i:j]))


def sort_window(old, a, start, lo, hi, end):
    return (start <= lo <= hi <= end and range_permutation(old, a, start, end)
            and a[start:lo] + sorted(a[lo:hi]) + a[hi:end] == sorted(old[start:end]))


def split_at(a, lo, p, j, last, pivot):
    return (lo <= p <= j <= last and a[last] == pivot
            and all(x < pivot for x in a[lo:p]) and all(x >= pivot for x in a[p:j]))


GHOST = {
    'choose': lambda p, a, b: a if p else b,
    'min': min, 'max': max,
    'prefix_eq': lambda a, b, i: a[:i] == b[:i],
    'disjoint': lambda a, b: a is not b,
    'rotate_right32': rotate,
    'schedule_prefix': lambda w, b, i: w[:i] == schedule(bytes(b))[:i],
    'round_state': lambda s, b, i, *v: v == rounds(tuple(s), bytes(b))[i],
    'valid_state': lambda s: len(s) == 8 and all(0 <= x <= U32 for x in s),
    'sha256_block': compress,
    'digest_prefix': lambda m, b, s: prefixes(bytes(m))[b] == s,
    'padding_prefix': lambda m, b, a, i: a[:i] == list(padded(bytes(m))[64*b:64*b+i]),
    'digest_bytes': lambda s, out, i: out[:i] == list(b''.join(x.to_bytes(4, 'big') for x in s)[:i]),
    'sha256_digest': lambda m: list(sha256(bytes(m)).digest()),
    'first_free': first_free,
    'allocated': occupied,
    'disjoint_page': lambda s, r: r == ('Full',) or not occupied(s, r[1]),
    'reserve': lambda s, r: s if r == ('Full',) else [s[0] + (1 << r[1])],
    'release': lambda s, p: [s[0] - (1 << p)] if occupied(s, p) else s,
    'occupied_prefix': lambda mask, i: mask % (1 << i) == (1 << i)-1,
    'ring_valid': lambda r: len(r) == 66 and 0 <= r[0] < 64 and 0 <= r[1] <= 64,
    'fifo': fifo,
    'first': lambda a: ('Value', a[0]) if a else ('Empty',),
    'take': lambda a, n: a[:n], 'drop': lambda a, n: a[n:],
    'append': lambda a, v: a+[v],
    'copy_if_fits': lambda dst, src: src + dst[len(src):] if len(dst) >= len(src) else dst,
    'search_window': search_window,
    'search_result': lambda a, x, r: x not in a if r == ('Missing',) else a[r[1]] == x,
    'sorted': lambda a: sorted(a) == a,
    'permutation': lambda a, b: sorted(a) == sorted(b),
    'sorted_range': lambda a, i, j: sorted(a[i:j]) == a[i:j],
    'range_permutation': range_permutation, 'sort_window': sort_window, 'split_at': split_at,
}
