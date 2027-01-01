"""Run the vault and check that each misuse fails for the intended reason."""

from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory


SOURCE = Path(__file__).resolve().with_name('main.blade')
ROOT = SOURCE.parents[2]


def checked(*args, status=0):
    result = run(args, cwd=ROOT, capture_output=True, text=True, timeout=30)
    if result.returncode != status:
        raise SystemExit(f'{args}: expected exit {status}, got {result.returncode}: '
                         f'{result.stdout}{result.stderr}')
    return result


def replace(source, old, new):
    if source.count(old) != 1:
        raise SystemExit(f'expected one occurrence of {old!r}')
    return source.replace(old, new)


def rejections(source):
    cleanup = source[source.index('(defer'):source.index('(let _ (Policy.permit')]
    consume = '(use-once (ref key) nonce)'
    copy = '(let duplicate key) (let (SecretKey _) duplicate) (defer'
    branch = '(when (!= bits 0) (return 1)) (declassify'
    yield 24, 'use of moved value', replace(source, '(defer', copy)
    yield 24, 'linear value may escape without cleanup', replace(source, cleanup, '')
    yield 24, 'use of moved value', replace(source, consume, f'(let _ {consume}) {consume}')
    yield 8, 'secret control flow', replace(source, '(declassify', branch)
    yield 53, 'declared steps polynomial', replace(source, '(* 14 (len id))', '(* 13 (len id))')


def test(cc, directory):
    image = directory / 'vault'
    probe = directory / 'case.blade'
    source = SOURCE.read_text()
    checked(cc, 'prove', SOURCE)
    report = checked(cc, 'audit', '--strict', '--nonfunc', '--tests', SOURCE).stdout
    if '(declassify Vault.ready ' not in report or 'unproved_clauses=0' not in report:
        raise SystemExit(f'incomplete vault audit: {report}')
    costs = checked(cc, 'cost', SOURCE).stdout.splitlines()
    entry = next(row for row in costs if row.startswith('(cost Vault.main '))
    if '(heap (bound 0) (charged 0)' not in entry:
        raise SystemExit(f'expected a zero-heap entry point: {entry}')
    checked(cc, 'test', '--nonfunc', SOURCE)
    checked(cc, 'build', '--nonfunc', SOURCE, '-o', image)
    checked(cc, 'verify', image)
    checked(image)
    image.unlink()

    for code, reason, text in rejections(source):
        probe.write_text(text)
        result = checked(cc, 'build', '--nonfunc', probe, '-o', image, status=code)
        if reason not in result.stderr or image.exists():
            raise SystemExit(f'expected {reason!r} and no image: {result.stderr}')

    # Counting the wipes is part of the acceptance contract.
    predicate = '(fn passed (ok err wipes) (and (== ok 1) (== err 0) (== wipes 2)))'
    probe.write_text(replace(source, predicate, predicate.replace(' (== wipes 2)', '')))
    failure = checked(cc, 'prove', probe, status=6)
    if "unproved obligation in 'passed'" not in failure.stderr:
        raise SystemExit(f'unexpected proof failure: {failure.stderr}')

    # Ownership alone cannot tell whether the entire key was erased. Leave
    # the last byte untouched and require the runtime check to notice.
    probe.write_text(replace(source, '(window k.bytes 0 KeyLen)', '(window k.bytes 0 31)'))
    checked(cc, 'build', '--nonfunc', probe, '-o', image)
    checked(cc, 'verify', image)
    checked(image, status=1)
    print(f'{cc}: vault, five rejections, proof check and incomplete wipe passed')


if __name__ == '__main__':
    for compiler in ('build/blade1', 'build/blade_rel'):
        with TemporaryDirectory() as scratch:
            test(compiler, Path(scratch))
