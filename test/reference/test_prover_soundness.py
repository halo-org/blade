"""Check paired Blade modules and their compiler, prover and native outcomes.

Use --validate-corpus without a compiler. The contracts and ghost phases
use check. The prove phase exercises functional obligations. The cache
phase tests stale proofs and replays both certificate containers. The
bounds phase builds and verifies native images. The default runs all five.

Fixtures are not .blade files: the normal project sweep expects every
source it finds to be a valid program. Stage each pair at the same path.
"""

import argparse
from hashlib import sha256
from pathlib import Path
from struct import pack
import subprocess

from native_cli import ROOT, checked, workspace
from test_grammar import tokens
from test_migrate_contracts import Canonical, migrate, parse

CASES = ROOT / 'test/blade/prover/soundness_cases'
PHASE_MINIMUM = {'contracts': 8, 'ghost': 8, 'prove': 10, 'cache': 5, 'bounds': 4}
REPLAY = CASES / 'replay.fixture'


def validate(tmp):
    grammar = Canonical(tmp)
    # The transition parser reclassifies unpaired fn as legacy-fn. Feed
    # the original heads to the canonical table even for missing-contract.
    parse = getattr(grammar, 'classified_error', grammar.first_error)

    def program(path):
        stream = tuple(tokens(path.read_text()))
        error = parse(stream)
        if error is not None:
            raise AssertionError((path, error, stream[max(0, error - 8):error + 8]))
        return stream

    program(REPLAY)
    seen = set()
    pairs = {}
    for phase, minimum in PHASE_MINIMUM.items():
        files = sorted((CASES / phase).glob('*.bad'))
        controls = {p.with_suffix('.ok') for p in files}
        assert len(files) >= minimum, (phase, len(files))
        assert controls == set((CASES / phase).glob('*.ok')), phase
        for bad in files:
            good = bad.with_suffix('.ok')
            invalid = program(bad)
            assert invalid != program(good), bad
            assert invalid not in seen, bad
            seen.add(invalid)
        pairs[phase] = files
    assert len(seen) >= 52, 'missing soundness control'
    print(f'Canonical LL(1): {len(seen)} negative programs, {len(seen)} controls, replay driver')
    return pairs


def reject(*cmd):
    # A timeout, signal, native trap, missing input or command-line error is
    # not a successful semantic rejection. The positive control runs first.
    p = subprocess.run(cmd, capture_output=True, timeout=15)
    diagnostic = (p.stdout + p.stderr).lower()
    # During migration an unpaired fn is classified as a legacy signature.
    # Only that case can fail in the parser rather than the checker.
    legacy = (Path(cmd[-1]).stem == 'missing-contract'
              and diagnostic.startswith(b"error[e003]: syntax error: unexpected 'x'"))
    parse_error = b'error[e003]' in diagnostic or b'syntax error' in diagnostic
    if (not 0 < p.returncode < 126 or not diagnostic.strip() or (parse_error and not legacy)
            or any(msg in diagnostic for msg in (
                b'usage:', b'could not open', b'parser capacity',
                b'unknown option', b'internal error'))):
        raise AssertionError((cmd, p.returncode, diagnostic[:512]))


def native(blade, source, output, *dependencies):
    output.unlink(missing_ok=True)
    checked(blade, 'build', '--nonfunc', source, *dependencies, '-o', output)
    checked(blade, 'verify', output)


def exercise(blade, phase, bad, tmp):
    source = tmp / f'{bad.stem}.blade'
    good = bad.with_suffix('.ok')
    source.write_bytes(good.read_bytes())
    checked(blade, 'prove', source)
    if phase == 'bounds':
        # The argument length is the dynamic index. Even the negative image
        # must work for index zero. Only index one should take the trap.
        for path, status in ((good, 0), (bad, 255)):
            source.write_bytes(path.read_bytes())
            native(blade, source, tmp / 'program')
            checked(tmp / 'program', '')
            checked(tmp / 'program', 'x', status=status)
        return

    if phase == 'cache':
        directory = tmp / 'proofs'
        directory.mkdir()
        cmd = blade, 'prove', f'--cache={directory}', source
        checked(*cmd)
        assert any(p.read_bytes()[:4] in (b'BCK2', b'BPT2')
                   for p in directory.rglob('*')
                   if p.suffix in ('.bpc2', '.bproof') and p.is_file()), bad
        checked(*cmd)
        source.write_bytes(bad.read_bytes())
        reject(*cmd)
        reject(blade, 'prove', source)
        return

    action = 'prove' if phase == 'prove' else 'check'
    if action != 'prove':
        checked(blade, action, source)
    source.write_bytes(bad.read_bytes())
    reject(blade, action, source)


def words(*values):
    return pack(f'<{len(values)}I', *values)


def seal(data):
    return data + sha256(data).digest()


def replay_samples(table):
    # One Boolean variable, one unit assumption P, one step citing it to
    # prove P. The driver constructs the trusted context independently.
    terms = (1, 1, 0, 0, 0, 0)
    context = b'BladeProofContext2' + words(0)
    for vector in (terms, (), (0, 1), (0,), ()):
        context += words(len(vector), *vector)
    digest = sha256(context).digest()
    header = words(0x32435042, 2, 1, 0, 1, 1, 1, 0) + digest
    proof = header + words(*terms, 1, 0, 1, 0, 0, 1, 0, 0)
    if table:
        prefix = b'BPT2' + words(2, 1) + bytes(32) + words(len(proof) // 4)
    else:
        prefix = b'BCK2' + words(2, 1) + bytes(132) + digest + words(len(proof))
    valid = seal(prefix + proof)
    yield 'control', valid, 0
    yield 'truncated', valid[:-1], 17
    yield 'digest', valid[:-1] + bytes([valid[-1] ^ 1]), 17
    # Preserve the outer digest so the index error reaches ProofKernel.
    yield 'unknown assumption', seal(prefix + proof[:-4] + words(1)), 17
    yield 'wrong context', seal(prefix + proof[:32] + bytes(32) + proof[64:]), 17


def replay(blade, tmp):
    # A corrupt cache hit is a miss, not necessarily a CLI error: a fresh
    # proof could still succeed. Check rejection at the replay boundary.
    source = tmp / 'replay.blade'
    files = ['verification/proof_cache', 'verification/proof_kernel', 'verification/cache',
             'verification/kernel', 'verification/solver', 'verification/vcgen',
             'optimization/mir', 'syntax/lex', 'syntax/parse', 'analysis/check']
    dependencies = [ROOT / f'compiler/{f}.blade' for f in files]

    # The compiler still has legacy callers of ProofCache and ProofKernel.
    # Exercise the checked-in modules and require byte-identical native code
    # from the fully canonical replay boundary. Only main's header changes
    # in the driver: both builds use the same body and resource limits.
    driver = REPLAY.read_text()
    contract, body = parse(driver)[-2:]
    assert contract.head == 'contract' and contract[1].atom == body[1].atom == 'main'
    assert body.head == 'fn' and not body[2] and len(contract[2]) == 1
    attributes = driver[contract[4].start:contract[-1].end]
    source.write_text(driver[:contract.start] + f'(fn main () {contract[3][1].atom} '
                      + attributes + ' ' + driver[body[3].start:])
    native(blade, source, tmp / 'replay', *dependencies)

    source.write_text(driver)
    for i, original in enumerate(dependencies[:2]):
        canonical = tmp / original.name
        canonical.write_text(migrate(original.read_text()))
        dependencies[i] = canonical
    native(blade, source, tmp / 'canonical', *dependencies)
    assert (tmp / 'canonical').read_bytes() == (tmp / 'replay').read_bytes()

    for extension, args in (('.bpc2', ()), ('.bproof', ('table',))):
        path = tmp / ('proof' + extension)
        for label, data, status in replay_samples(bool(args)):
            path.write_bytes(data)
            print(f'replay {extension}: {label}')
            with path.open('rb') as stream:
                checked(tmp / 'replay', *args, stdin=stream, status=status)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--validate-corpus', action='store_true')
    mode.add_argument('--phase', choices=(*PHASE_MINIMUM, 'all'), default='all')
    parser.add_argument('--blade', type=Path, default=ROOT / 'build/blade')
    args = parser.parse_args()
    with workspace() as tmp:
        pairs = validate(tmp)
    if args.validate_corpus:
        return
    blade = args.blade.resolve(strict=True)
    for phase, programs in pairs.items():
        if args.phase not in ('all', phase):
            continue
        for bad in programs:
            print(f'{phase}: {bad.stem}', flush=True)
            with workspace() as tmp:
                exercise(blade, phase, bad, tmp)
        if phase == 'cache':
            with workspace() as tmp:
                replay(blade, tmp)
    print(f'PASS soundness phase={args.phase}')


if __name__ == '__main__':
    main()
