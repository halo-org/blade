"""Time compilation, proof search, edits, disk hits and resident replay on Linux.

Run python3 bench/proof_latency.py --blade build/blade --json build/latency.json
from a bootstrapped checkout. Keep the machine and CPU affinity fixed across runs.
Use --only sort for a quick run. The public build and full-tree probes record
first failures separately, never as successful proof or compilation timings.
"""

import argparse
import json
from pathlib import Path
import re
import shutil
from statistics import median
import struct
import subprocess
from tempfile import TemporaryDirectory
from time import perf_counter_ns

from prove_bench import PROOF_MODULES, ROOT


EDITS = {
    'sort': PROOF_MODULES['SortProof'],
    'zlib': ('examples/zlib/codec.blade', '(>= n 3) (<= n 258) (>= d 1)',
             '(<= 3 n) (<= n 258) (>= d 1)'),
    'exprc': ('examples/exprc/machine.blade', '(fn ascii (x) (u8 (+ 48 (% x 10))))',
              '(fn ascii (x) (u8 (+ (% x 10) 48)))'),
}
SORT_MAIN = '''(module Bench
  (export main)
  (import SortProof)

  (contract main (params) (returns u64)
    (uses)
    (bounds (stack 128) (heap 0) (steps 64))
    (ensures (<= result 1)))

  (fn main () (return (u64 (insertion-shifts (sort-midpoint 0 2) 1)))))
'''


def one(command, *, proof=False, probe=False, source=None):
    start = perf_counter_ns()
    child = subprocess.run(command, cwd=ROOT, capture_output=True, input=source)
    ns = perf_counter_ns() - start
    if child.returncode:
        msg = child.stderr.decode(errors='replace').strip()
        if not probe or child.returncode < 0 or 'error[E' not in msg:
            raise RuntimeError(f'{command}: exit {child.returncode}: {msg}')
        return ns, {'exit': child.returncode, 'diagnostic': msg.splitlines()[:3]}
    if source is not None:
        count, begin, end = struct.unpack('<3Q', child.stdout)
        if not count or not begin < end:
            raise ValueError('invalid resident replay timing')
        return end - begin, {'checked': count, 'hits': count, 'misses': 0}
    if not proof:
        return ns, {}
    fields = {key: int(n) for key, n in
              re.findall(r'[(](checked|hits|misses) ([0-9]+)[)]', child.stdout.decode())}
    if not fields.get('checked') or fields['checked'] != fields['hits'] + fields['misses']:
        raise ValueError(f'bad proof counts: {child.stdout!r}')
    return ns, fields


def measure(command, trials, setup=None, **options):
    samples = []
    for i in range(trials + 1):
        if setup:
            setup()
        ns, info = one(command, **options)
        if i:
            if info != reference:
                raise ValueError(f'inconsistent outcomes: {info} vs {reference}')
            samples.append(ns)
        else:
            reference = info
    label = 'ms_to_failure' if 'exit' in reference else 'ms'
    return {label: median(samples) / 1e6, **reference}


def resident(blade, tmp, trials, cache, src):
    # Compile against the same prover modules and transitive dependencies as the tests.
    groups = dict(line.split('|', 1) for line in
                  (ROOT / 'test/runner/project.groups').read_text().splitlines() if '|' in line)
    deps = {p for name in ('proof_driver', 'prove_session', 'vcgen_lower')
            for p in groups[f'compiler/verification/{name}.blade'].split()}
    runner = tmp / 'session'
    one([blade, '--internal-dev', '--nonfunc', 'bench/proof_session.blade',
         *sorted(deps), '-o', runner])
    one([blade, 'verify', runner])
    return measure([runner, cache], trials, source=src.encode())


def module(blade, tmp, trials, name):
    path, before, after = EDITS[name]
    src = (ROOT / path).read_text()
    if src.count(before) != 1:
        raise ValueError(f'expected one body edit site in {path}')
    copy = tmp / Path(path).name
    cache = tmp / name
    warm = [blade, 'prove', f'--cache={cache}', copy]
    cold = measure([blade, 'prove', path], trials, proof=True)

    def prime():
        if cache.exists():
            shutil.rmtree(cache)
        cache.mkdir()
        copy.write_text(src)
        _, info = one(warm, proof=True)
        if info['hits'] or info['checked'] != cold['checked'] or not any(cache.iterdir()):
            raise ValueError(f'bad cache priming for {path}: {info}')

    def edit():
        prime()
        copy.write_text(src.replace(before, after))

    changed = measure(warm, trials, setup=edit, proof=True)
    if not changed['hits'] or not changed['misses']:
        raise ValueError(f'expected both hits and misses after editing {path}')
    prime()
    disk = measure(warm, trials, proof=True)
    if disk['misses'] or disk['checked'] != cold['checked']:
        raise ValueError(f'expected full replay from disk for {path}')
    rows = {'cold': cold, 'edit': changed, 'unchanged_disk': disk}
    if name == 'sort':
        rows['resident_replay'] = resident(blade, tmp, trials, cache, src)
        if rows['resident_replay']['checked'] != cold['checked']:
            raise ValueError('resident replay skipped verification conditions')
    return rows


def workload(blade, tmp, trials, name):
    entry = tmp / 'sort_main.blade'
    entry.write_text(SORT_MAIN)
    files = {
        'sort': [entry, EDITS['sort'][0]],
        'zlib': [EDITS['zlib'][0], *[f'examples/zlib/adapters/{n}.blade'
                 for n in ('spec_ref', 'simple_codec', 'fast_codec', 'main')]],
        'exprc': [EDITS['exprc'][0], *[f'examples/exprc/linux/{n}.blade'
                  for n in ('expr', 'emit', 'main')]],
        'std': ['--std', 'bench/std/suite.blade'],
        'compiler': sorted(p.relative_to(ROOT) for p in ROOT.glob('compiler/*/*.blade')),
    }[name]
    flags = ['--internal-release']
    if name != 'compiler':
        flags.append('--nonfunc')
    image = tmp / 'image'

    def clean():
        image.unlink(missing_ok=True)

    compile_row = measure([blade, *flags, *files, '-o', image], trials, setup=clean)
    rows = {'bootstrap_compile': compile_row, 'verify': measure([blade, 'verify', image], trials)}
    rows['public_build'] = measure([blade, 'build', *files, '-o', image], trials,
                                   setup=clean, probe=True)
    if 'ms' in rows['public_build']:
        one([blade, 'verify', image])
    if name in EDITS:
        rows.update(module(blade, tmp, trials, name))
    else:
        if name == 'std':
            rows['cold_proof_modules'] = measure(
                [blade, 'prove', *(r[0] for r in PROOF_MODULES.values())], trials, proof=True)
            # The entry shims require a concrete App module.
            std = sorted(p.relative_to(ROOT) for p in ROOT.glob('std/*/*.blade'))
            files = ['examples/fizzbuzz.blade', *std]
            rows['tree_build'] = measure([blade, 'build', *files, '-o', image], trials,
                                         setup=clean, probe=True)
            if 'ms' in rows['tree_build']:
                one([blade, 'verify', image])
        rows['tree_proof'] = measure([blade, 'prove', *files], trials, proof=True, probe=True)
        rows['tree_proof']['inputs'] = len(files)
    return rows


def main():
    names = [*EDITS, 'std', 'compiler']
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--blade', type=Path, default=ROOT / 'build/blade')
    parser.add_argument('--trials', type=int, default=5)
    parser.add_argument('--only', choices=names, action='append')
    parser.add_argument('--json', type=Path)
    parser.add_argument('--strict', action='store_true', help='fail if any public build or tree probe fails')
    args = parser.parse_args()
    if not 1 <= args.trials <= 101:
        parser.error('expected 1..101 trials')
    blade = args.blade.resolve()
    rows = {}
    for name in args.only or names:
        with TemporaryDirectory(prefix='blade-latency-') as root:
            rows[name] = workload(blade, Path(root), args.trials, name)
    text = json.dumps({'blade': str(blade), 'trials': args.trials, 'results': rows}, indent=2)
    print(text)
    if args.json:
        args.json.write_text(text + chr(10))
    return int(args.strict and any('exit' in row for data in rows.values() for row in data.values()))


if __name__ == '__main__':
    raise SystemExit(main())
