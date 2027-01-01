"""Replay the Ct projection and the tagged block proof core after bootstrap.

Ct's legacy signature is still needed by callers with unconverted loans.
Check that its canonical projection is a header migration and symbol rename, not a
second implementation. CompressProof verifies the tag-length theorem and
pointwise byte operations, not the native hash table or packet parser.
"""
import re

from native_cli import ROOT, checked, workspace
from test_migrate_contracts import migrate

CT = ROOT / 'std/core/ct.blade'
PROJECTION = ROOT / 'std/core/ct_proof.blade'
CODEC = ROOT / 'std/crypto/compress.blade'
MODEL = ROOT / 'std/crypto/compress_proof.blade'
TESTS = ROOT / 'test/blade/stdlib'


def mutations(blade, tmp, path, count, edits):
    source = tmp / path.name
    text = path.read_text()
    source.write_text(text)
    command = blade, 'prove', f'--cache={tmp}', source
    for hits in (0, count):
        proof = checked(*command).stdout.decode()
        assert f'(checked {count}) (hits {hits})' in proof, (path, proof)
    for old, new in edits:
        assert text.count(old) == 1, old
        source.write_text(text.replace(old, new))
        p = checked(*command, status=6, error=None)
        assert b'error[E006]: unproved obligation' in p.stderr, (old, p.stderr)


def executable(blade, tier, tmp, source, driver):
    image = tmp / 'run'
    checked(blade, tier, '--nonfunc', source, driver, '-o', image)
    checked(blade, 'verify', image)
    checked(image)
    return image.read_bytes()


def exercise(blade, tmp):
    canonical = tmp / 'projection.blade'
    projected = migrate(CT.read_text()).replace('(module Ct', '(module CtProof', 1)
    canonical.write_text(re.sub(r'\bct_', 'proof_ct_', projected))
    assert checked(blade, 'fmt', canonical).stdout == PROJECTION.read_bytes()
    mutations(blade, tmp, PROJECTION, 15, [
        ('(sub64 0 bit)', '(sub64 0 0)'),
        ('(^ yes no)', '(^ yes yes)'),
        ('(u64 (< x y)) x y', '(u64 (< x y)) y x'),
        ('(^ (^ x y) low)', '(^ (^ x x) low)'),
        ('(at x i) (at y i)', '(at x i) (at x i)'),
        ('(u8 (!= different 0))', '(u8 (== different 0))'),
        ('(u64 (== different 0))', '(u64 (!= different 0))'),
        ('(when (> n 65536)', '(when (> n 65535)'),
    ])
    # 1 << 7 and 128 share bit 7. The disjoint-byte rewrite cannot turn
    # this bitwise OR into an addition.
    overlap = tmp / 'overlap.blade'
    overlap.write_text("""(module M (export pack) (import)
      (contract pack (params (x u8) (y u8)) (returns u64) (uses)
        (ensures (== result (+ (* (u64 x) 128) (u64 y)))))
      (fn pack (x y) (return (| (<< (u64 x) 7) (u64 y)))))""")
    failure = checked(blade, 'prove', overlap, status=6, error=None)
    assert b'error[E006]: unproved obligation' in failure.stderr, failure.stderr
    mutations(blade, tmp, CODEC, 6, [
        ('(return (| (<< (u64 (at input (+ i 1))) 8)',
         '(return (| (<< (u64 (at input (+ i 1))) 7)'),
        ('(<= result 65535)', '(<= result 65534)'),
    ])
    mutations(blade, tmp, MODEL, 64, [
        ('(set! (at dst i) (at src i))', '(set! (at dst i) 0)'),
        ('(set! (at dst i) (at dst (- i gap)))', '(set! (at dst i) (at dst i))'),
        ('(return i)', '(return n)'),
        ('(set! octet (at dst source))', '(set! octet (at dst dest))'),
        ('(returns Int) (+ n 124)', '(returns Int) (+ n 123)'),
        ('(returns Int) (- n 1)', '(returns Int) (- n 2)'),
        ('(case Lead 0)\n      (case (Literal prev n) (+ (decoded-size prev)',
         '(case Lead 1)\n      (case (Literal prev n) (+ (decoded-size prev)'),
    ])
    probe = TESTS / 'std_ct_proof.blade'
    original = tmp / 'client.blade'
    client = probe.read_text().replace('(import CtProof)', '(import Ct)')
    original.write_text(client.replace('proof_ct_', 'ct_'))
    erased = tmp / 'erased.blade'
    erased.write_text(MODEL.read_text().split('  (spec-fn literal-tag')[0] + ')')
    runs = TESTS / 'std_compress_proof.blade'
    for tier in ('--internal-dev', '--internal-release'):
        actual = executable(blade, tier, tmp, CT, original)
        assert actual == executable(blade, tier, tmp, PROJECTION, probe)
        model = executable(blade, tier, tmp, MODEL, runs)
        assert model == executable(blade, tier, tmp, erased, runs)
        executable(blade, tier, tmp, CODEC, TESTS / 'std_compress.blade')
        print(f'{blade.name} {tier}: Ct {len(actual)} B, CompressProof {len(model)} B, 0 B proof overhead')


if __name__ == '__main__':
    for name in ('blade1', 'blade_rel'):
        with workspace() as tmp:
            exercise(ROOT / 'build' / name, tmp)
