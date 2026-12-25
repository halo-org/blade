"""python3 test/cross_boot/run.py — Linux x86-64, local phase branch objects.

25 cases use P1_06 unchanged. Five require forms absent from that snapshot:
extended.patch adds checked word records/windows, bit ops and a closed output
suffix to a second build. Both gates must pass for every input. No transpiling,
post-linking or compiler-specific input files. Times include process startup,
exclude tool builds, canonicalization and native differential runs.
"""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns

from corpus import baseline, extended

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'test'))
from test_lisp0 import build, check_elf

# P1_04 and P1_06 are separate phase branches. Never change the caller's
# checkout or depend on a locally built compiler. deps.sh pins the other trees.
BOOT = 'd6678f6dc5f7599b614706ae15d28febbbae273b1f3772150e74a3682c056071'
REF = '6cea5226f4e97769a4eca7aa42313d44ce5a2060d133ceb57adb5b98bee56de1'


def command(*args, cwd=ROOT, data=None):
    p = subprocess.run(args, input=data, capture_output=True, cwd=cwd, timeout=60)
    if p.returncode:
        raise RuntimeError((args, p.returncode, p.stdout, p.stderr))
    return p.stdout


def compilers(tmp):
    vm = build(tmp)
    check_elf(vm)
    boot = tmp / 'boot.lisp'
    boot.write_bytes(command('git', 'show', BOOT + ':boot/boot.lisp'))
    src = 'proto/blade_ref_c'
    for file in command('git', 'ls-tree', '-r', '--name-only', REF, src).decode().splitlines():
        path = tmp / file
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(command('git', 'show', REF + ':' + file))
    (tmp / 'bench').symlink_to(ROOT / 'bench')
    command('make', 'blade', cwd=tmp / src)
    command('cc', '-std=c11', '-O3', 'main.c', 'parse.c', 'format.c', '-o', tmp / 's1',
            cwd=ROOT / 'grammar/tool')
    return (vm, boot), tmp / src / 'blade'


def extend(tmp, ref):
    here = Path(__file__).resolve().parent
    command('git', 'apply', '--no-index', '--directory=' + str(tmp.relative_to(ROOT)),
            here / 'extended.patch')
    command('make', 'extended', cwd=ref.parent)
    return ref.parent / 'extended'


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def manifest(src, elf, count):
    report = json.loads(elf.with_suffix('.trust.json').read_bytes())
    if not (report['mode'] == 'release' and report['source_sha256'] == digest(src)
            and report['elf_sha256'] == digest(elf) and report['inputs'] == count
            and report['checked_certificates'] > 0 and report['isa_steps'] > 0):
        raise AssertionError(report)


def observe(elf, x):
    with TemporaryDirectory(dir=elf.parent) as d:
        p = subprocess.run([elf] + ['x'] * x, input=b'', cwd=d, capture_output=True, timeout=3)
        files = {str(f.relative_to(d)): f.read_bytes() for f in Path(d).rglob('*') if f.is_file()}
        return p.returncode, p.stdout, p.stderr, files


def run_case(tmp, case, boot, ref, elapsed):
    folder = tmp / case.name
    folder.mkdir()
    src = folder / (case.name + '.blade')
    src.write_bytes(command(tmp / 's1', 'fmt', '-', data=case.source.encode()))
    for action in ('check', 'core'):
        command(tmp / 's1', action, src)
    elfs = {}
    for mode, args in [('boot', boot), ('dev', (ref, '--mode=dev')),
                       ('release', (ref, '--mode=release'))]:
        elf = elfs[mode] = folder / mode
        start = perf_counter_ns()
        command(*args, src, '-o', elf)
        elapsed[mode] += perf_counter_ns() - start
        check_elf(elf)
        elf.chmod(0o700)
    manifest(src, elfs['release'], len(case.results))
    mismatches = 0
    for x, result in enumerate(case.results):
        expected = (result, b'', b'', {}) if isinstance(result, int) else result
        actual = {mode: observe(elf, x) for mode, elf in elfs.items()}
        if any(obs != expected for obs in actual.values()):
            print(case.name, x, 'expected', expected, 'got', actual, file=sys.stderr)
            mismatches += 1
    return mismatches


def check_gate(tmp, ref, cases):
    # Negative controls: a rejected compilation must never leave an ELF.
    sources = {case.name: case.source for case in cases}
    errors = [
        ('Record', 'right u64 8', 'right u64 0', 'field.layout'),
        ('Window', 'window buf 1 4', 'window buf 3 4', 'window.length'),
        ('Window', 'at s x', 'at s 4', 'bounds'),
        ('MutWindow', 'mut-slice', 'slice', 'capability.write'),
        ('Files', '"result"', '"other"', 'file.effect'),
        ('Files', 'write 1 out', 'write 2 out', 'stdout.effect'),
        ('Files', '< result 256', '< result 15', 'spec'),
        ('Sha256', 'ror32 j 7', 'ror32 j 32', 'invalid.ssa'),
    ]
    src, dst = tmp / 'invalid.blade', tmp / 'invalid'
    for name, old, new, reason in errors:
        src.write_text(sources[name].replace(old, new))
        for mode in ('--mode=dev', '--mode=release'):
            p = subprocess.run([ref, mode, src, '-o', dst], capture_output=True, timeout=10)
            if (p.returncode != 1 or dst.exists() or dst.with_suffix('.trust.json').exists()
                    or json.loads(p.stderr)['error'] != reason):
                raise AssertionError((name, mode, reason, p.stderr))
    return 2 * len(errors)


def main():
    (ROOT / 'build').mkdir(exist_ok=True)
    with TemporaryDirectory(dir=ROOT / 'build') as d:
        tmp = Path(d)
        boot, ref = compilers(tmp)
        elapsed = dict.fromkeys(('boot', 'dev', 'release'), 0)
        cases = list(baseline(ref.parent / 'examples'))
        if len(cases) < 25:
            raise AssertionError('need 25 stock compiler cases')
        mismatches = sum(run_case(tmp, c, boot, ref, elapsed) for c in cases)
        stock = len(cases)
        extra = list(extended(command('git', 'show', BOOT + ':test/boot/sha256.blade').decode()))
        extra_ref = extend(tmp, ref)
        mismatches += sum(run_case(tmp, c, boot, extra_ref, elapsed) for c in extra)
        cases.extend(extra)
        rejected = check_gate(tmp, extra_ref, extra)
        metrics = dict(negative_controls=rejected, stock_programs=stock, extended_programs=len(extra),
                       programs_cross_checked=len(cases), mismatches=mismatches,
                       input_vectors_run=sum(len(c.results) for c in cases))
        for key, ns in elapsed.items():
            prefix = '' if key == 'boot' else 'ref_'
            metrics[prefix + key + '_avg_ms'] = round(ns / len(cases) / 1e6, 4)
        print(json.dumps(metrics))
        return int(mismatches != 0)


if __name__ == '__main__':
    sys.exit(main())
