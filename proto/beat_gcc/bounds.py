"""Static range obligations for sort.c's partition and insertion loops.

These check the algorithm's inductive invariants, not machine-code refinement.
All symbols range independently over nonnegative integers. An affine inequality
holds universally exactly when it holds coefficient-wise, constant included.
"""

from itertools import product


class Affine:
    def __init__(self, constant, *coefficients):
        self.terms = (constant,) + coefficients + (0,) * (4 - len(coefficients))

    def __add__(self, rhs):
        other = rhs if isinstance(rhs, Affine) else Affine(rhs)
        return Affine(*(a + b for a, b in zip(self.terms, other.terms)))

    def __le__(self, rhs):
        other = rhs if isinstance(rhs, Affine) else Affine(rhs)
        return all(a <= b for a, b in zip(self.terms, other.terms))


def prove():
    # The three possible ranks cover every weak ordering of the samples.
    for first, middle, last in product(range(3), repeat=3):
        lo, hi = min(first, last), max(first, last)
        pivot = min(hi, max(lo, middle))
        assert lo <= pivot <= hi and pivot == sorted([first, middle, last])[1]
    # A left candidate is >= pivot, a right candidate <= pivot. After
    # exchanging, they satisfy the retirement predicates in both blocks.
    for left, right in product(range(-1, 2), repeat=2):
        take_left = 1 - int(left < 0)
        take_right = 1 - int(0 < right)
        if take_left and take_right:
            assert right <= 0 <= left
        if not take_left:
            assert left < 0
        if not take_right:
            assert right > 0
    # Initial [l,r) = [1,n-1). The cutoff is at least three, so n >= 4.
    # Inductive invariant: nonempty retired prefix <= pivot <= nonempty
    # retired suffix. The gap may be zero. All addresses here use elements.
    p, s, g, h = (Affine(0, *(int(i == j) for j in range(4))) for i in range(4))
    l = p + 1
    for b in range(1, 97):
        r = l + 2 * b + g
        n = r + 1 + s
        assert l + b <= r + (-b)
        for i in range(b):
            assert l <= l + i <= r + (-1)
            assert l <= r + (i - b) <= r + (-1)
            # A list contains at most i offsets before collect(i).
            assert i < b and b + i < 2 * b and i <= 255
            for cf in (0, 1):
                assert 0 <= 1 - cf <= i + 1 - cf <= i + 1
        for nl, nr in product(range(b + 1), repeat=2):
            pairs = min(nl, nr)
            assert 0 <= nl - pairs <= nl <= b and 0 <= nr - pairs <= nr <= b
            left = l + (b if nl == pairs else 0)
            right = r + (-b if nr == pairs else 0)
            assert l <= left <= right <= n + (-1)
            assert l + b <= left or right + b <= r
            assert nl == pairs or nr == pairs  # at least one block retires
    # The left scan stops at or before r and the right scan at or after
    # l-1 by the sentinels, even when l == r. Split = left on crossing.
    r = l + g
    n = r + 1 + s
    assert Affine(0) <= l + (-1) <= r <= n + (-1)
    assert Affine(1) <= l <= r <= n + (-1)
    # On swap, encode i < j < r as nonnegative gaps. Both new sentinels
    # are established by exchanging a[i] >= pivot with a[j] <= pivot.
    i = l + g
    j = i + 1 + h
    assert l + 1 <= i + 1 <= j
    # Insertion shifts [j-1] to [j] while j > 0; i < n by outer test.
    j = p + 1
    i = j + g
    n = i + 1 + s
    assert Affine(0) <= j + (-1) <= j <= i <= n + (-1)
