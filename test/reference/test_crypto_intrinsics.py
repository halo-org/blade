"""Compare native word operations to exact integers and inspect the verified images."""

from itertools import product
from random import Random
from struct import Struct

from native_cli import ROOT, checked, workspace

SOURCE = ROOT / 'test/blade/compiler/test_crypto_intrinsics.blade'
INPUT, OUTPUT = Struct('<3Q'), Struct('<10Q')
MASK = (1 << 64) - 1
WIPE = bytes.fromhex('48 97 48 89 d1 31 c0 f3 aa')


def vectors():
    # Exhaust all low six-bit pairs and both incoming flags. Exercise both
    # sides of each word boundary independently before full-width sampling.
    yield from product(range(64), range(64), range(2))
    edges = (0, 1, 2, 127, 128, 255, 256, (1 << 32) - 1, 1 << 32,
             (1 << 63) - 1, 1 << 63, (1 << 63) + 1, MASK - 1, MASK)
    yield from product(edges, edges, range(2))
    rng = Random(0x51A7)
    for _ in range(8192 - 2 * len(edges) ** 2):
        yield rng.getrandbits(64), rng.getrandbits(64), rng.getrandbits(1)


def expected(a, b, bit):
    hi, lo = divmod(a * b, 1 << 64)
    carry, add = divmod(a + b + bit, 1 << 64)
    sub = a - b - bit
    diff, borrow = sub & MASK, int(sub < 0)
    chain_add, chain_sub = lo + hi + carry, diff - add - borrow
    return (lo, hi, add, carry, diff, borrow, chain_add & MASK, chain_add >> 64,
            chain_sub & MASK, int(chain_sub < 0))


def check_vectors(image, inputs):
    checked(image)  # Includes the empty slice, exact subrange, array and dead-store cases.
    with inputs.open('rb') as data:
        result = checked(image, '--vectors', stdin=data).stdout
    assert len(result) == 16384 * OUTPUT.size
    for args, actual in zip(vectors(), OUTPUT.iter_unpack(result), strict=True):
        want = expected(*args)
        assert actual == want, (args, actual, want)


def inspect(cc, image, tmp):
    binary = image.read_bytes()
    assembly = checked('objdump', '-D', '-b', 'binary', '-m', 'i386:x86-64',
                       '-M', 'intel', '--start-address=198', image).stdout
    operations = [line.split()[-2:] for line in assembly.splitlines()]
    for mnemonic in (b'mul rcx', b'adc rax,rcx', b'sbb rax,rcx'):
        assert mnemonic.split() in operations, mnemonic
    assert b'rep stos' in assembly
    # The final array wipe follows the last observable read. All four sites
    # must remain distinct from the array's ordinary zero initialization.
    assert binary.count(WIPE) == 4
    for sequence in (WIPE, bytes.fromhex('d1 ea 48 11 c8 0f 92 c2 0f b6 d2'),
                     bytes.fromhex('d1 ea 48 19 c8 0f 92 c2 0f b6 d2'),
                     bytes.fromhex('48 f7 e1')):
        start = binary.index(sequence)
        malformed = bytearray(binary)
        malformed[start + len(sequence) - 1] ^= 1
        candidate = tmp / 'incomplete'
        candidate.write_bytes(malformed)
        checked(cc, 'verify', candidate, status=8, error=None)


def check_controls(cc, tmp):
    text = SOURCE.read_text()
    source = tmp / 'control.blade'
    for before, after, status in (
        ('(adc a b (& bit 1))', '(adc a b 2)', 6),
        ('(adc a b (& bit 1))', '(adc a b bit)', 6),
        ('(adc a b (& bit 1))', '(adc (u32 a) b 1)', 21),
        ('(let x (sum-word a b bit))', '(let x (CarryResult a b))', 6),
        ('(uses (write buf))', '(uses (read buf))', 4),
        ('(wipe-bytes buf)', '(wipe-bytes buf 1)', 34),
        ('(import)', '(import) (struct WideProduct (lo u64) (hi u64))', 4),
    ):
        assert text.count(before) == 1, before
        source.write_text(text.replace(before, after))
        checked(cc, 'build', '--nonfunc', source, '-o', tmp / 'rejected',
                status=status, error=None)
    # Test the aggregate return ABI as well as inline instruction results.
    site = '(set! (at out 0) p.lo)'
    assert text.count(site) == 1
    for field in ('p.lo', 'p.hi', 'x.val', 'x.carry', 'y.val', 'y.carry',
                  'z.val', 'z.carry', 't.val', 't.carry'):
        branch = f'(when (== {field} 0) (return unit)) '
        source.write_text(text.replace(site, branch + site))
        checked(cc, 'build', '--nonfunc', source, '-o', tmp / 'rejected',
                status=8, error=None)


def check_carry(cc, tmp):
    source = tmp / 'carry.blade'
    image = tmp / 'carry'
    exact = ('(module Word (export main) (import) '
             '(contract add (params (a u64) (b u64) (c u64)) (returns CarryResult) '
             '(ct) (requires (<= c 1))) (fn add (a b c) (adc a b c)) '
             '(contract main (params) (returns u64) (uses)) '
             '(fn main () (let s (add 1 2 1)) (assert (== s.val 4)) s.carry))')
    for valid in (exact, exact.replace('(<= c 1)', '(< c 2)')):
        source.write_text(valid)
        checked(cc, 'build', '--nonfunc', source, '-o', image)
        checked(cc, 'verify', image)
        checked(image)
    for invalid in (
        exact.replace('(add 1 2 1)', '(add 1 2 2)'),
        exact.replace('(<= c 1)', '(<= c 2)'),
        exact.replace('(adc a b c)', '(set! c 2) (adc a b c)'),
        exact.replace('(adc a b c)', '(adc a b a)'),
        exact.replace('(contract main',
                      '(contract probe (params (n u64)) (returns CarryResult)) '
                      '(fn probe (n) (add 1 2 n)) (contract main'),
    ):
        source.write_text(invalid)
        checked(cc, 'build', '--nonfunc', source, '-o', image, status=6, error=None)


def check_wipes(cc, tmp):
    source = tmp / 'wipe.blade'
    image = tmp / 'clear'
    header = ('(module W (export main) (import) '
              '(contract main (params) (returns u64) (uses) ')
    local = '(let (mut data) (type (array u8 8))) '
    calls = '(wipe-bytes data) (zeroize (window data 8 0)) 0))'
    exact = header + '(bounds (stack 256) (steps 25))) (fn main () ' + local + calls
    source.write_text(exact)
    checked(cc, 'build', '--nonfunc', source, '-o', image)
    checked(cc, 'verify', image)
    checked(image)
    for invalid, status in (
        (exact.replace('(steps 25)', '(steps 24)'), 53),
        (exact.replace('(mut data)', 'data'), 24),
        (exact.replace('u8', 'u16'), 21),
        (header + ') (fn main () ' + local + '(let held (window data 0 4)) '
         '(zeroize data) (u64 (at held 0))))', 24),
    ):
        source.write_text(invalid)
        checked(cc, 'build', '--nonfunc', source, '-o', image, status=status, error=None)
    # A local descriptor is admissible only when its address and length
    # are known public. Data read from the buffer is not a public offset.
    window = (header + '(ct)) (fn main () ' + local + '(set! (at data 0) 7) '
              '(wipe-bytes (window data 0 1)) (u64 (at data 0))))')
    source.write_text(window)
    checked(cc, 'build', '--nonfunc', source, '-o', image)
    checked(cc, 'verify', image)
    checked(image)
    source.write_text(window.replace('window data 0', 'window data (u64 (at data 0))'))
    checked(cc, 'build', '--nonfunc', source, '-o', image, status=8, error=None)


def check_records(cc, tmp):
    callee = tmp / 'multiply.blade'
    caller = tmp / 'client.blade'
    image = tmp / 'records'
    callee.write_text('(module Words (export product) (import) '
                      '(contract product (params (a u64) (b u64)) '
                      '(returns WideProduct) (uses) (ct)) '
                      '(fn product (a b) (mul-wide a b)))')
    caller.write_text('(module Client (export main) (import Words) '
                      '(contract main (params) (returns u64) (uses)) '
                      '(fn main () (let p (type WideProduct (product 42 20))) '
                      '(assert (== p.lo 840)) p.hi))')
    for pair in ((caller, callee), (callee, caller)):
        checked(cc, 'build', '--nonfunc', *pair, '-o', image)
        checked(cc, 'verify', image)
        checked(image)


def test_crypto_intrinsics():
    with workspace() as tmp:
        inputs = tmp / 'inputs'
        inputs.write_bytes(b''.join(INPUT.pack(*args) for args in vectors()))
        for compiler, mode in (('blade1', '--internal-dev'), ('blade_rel', '--internal-release')):
            cc = ROOT / 'build' / compiler
            image = tmp / compiler
            checked(cc, 'check', SOURCE)
            checked(cc, 'core', SOURCE)
            report = checked(cc, 'audit', '--status', SOURCE).stdout
            assert b'export fn TestCryptoIntrinsics.main' in report
            assert b'unproved_clauses=0' in report
            for flags in ((mode,), ('build', '--nonfunc')):
                checked(cc, *flags, SOURCE, '-o', image)
                checked(cc, 'verify', image)
                check_vectors(image, inputs)
                inspect(cc, image, tmp)
            check_controls(cc, tmp)
            check_carry(cc, tmp)
            check_wipes(cc, tmp)
            check_records(cc, tmp)


if __name__ == '__main__':
    test_crypto_intrinsics()
    print('native_word_vectors=16384 images=4')
