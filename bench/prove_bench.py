"""Benchmark the Blade CLI, checked stdlib workloads and system libz on Linux.

Run ./bootstrap.sh build after compiler changes. The harness bootstraps only
if build/blade is missing. It requires Python 3, gcc and libz headers.

    python3 bench/prove_bench.py --json build/before.json
    python3 bench/prove_bench.py --check-baseline build/before.json

Use the same machine and CPU affinity for both runs. Times are medians after
one warmup. RSS is the largest child peak across measured trials. Cold proof
runs have no cache, not a cold filesystem. Each incremental trial starts
from a newly primed cache, then edits one body without changing its contract.

Audit and run the full Compress, Sort and Consensus workloads. Time the prover
on complete modules within its supported fragment, including the little16
implementation that Compress imports from CompressProof.
"""

import argparse
from hashlib import sha256
import json
import math
from pathlib import Path
import re
import shutil
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
GCC = ['gcc', '-std=c11', '-pedantic', '-Wall', '-Wextra', '-Werror', '-O3']
AUDIT_MODULES = {
    'Compress': ('std/crypto/compress.blade', 'std/crypto/compress_proof.blade'),
    'Sort': ('std/collections/sort.blade',),
    'Consensus': ('std/system/consensus.blade',),
}
PROOF_MODULES = {
    'CompressProof': ('std/crypto/compress_proof.blade',
                      '(return (| (<< (u64 (at input (+ i 1)))',
                      '(return (| (<< (u64 (at input (+ 1 i)))'),
    'Order': ('std/collections/order.blade',
              '(fn before-u64 (x y) (< x y))', '(fn before-u64 (x y) (> y x))'),
    'SortProof': ('std/collections/sort_proof.blade', '(>> (+ lo hi) 1)', '(>> (+ hi lo) 1)'),
    'ConsensusProof': ('std/system/consensus_proof.blade',
                       '(or (!= a.term b.term) (== a.vote 0) (== a.vote b.vote))',
                       '(or (!= b.term a.term) (== a.vote 0) (== a.vote b.vote))'),
}
SUITES = {
    'Compress': ('crypto_encode', ['lz77-pack', 'lz77-unpack']),
    'Sort': ('suite', ['sort-u64-keys', 'sort-by-records']),
    'Consensus': ('elections', ['raft-campaign', 'raft-split-vote', 'raft-quorum',
                                'raft-retry', 'raft-catch-up', 'raft-replace-tail']),
}

# Fork from a tiny process instead of including the Python parent's resident
# pages in the child's high-water mark. Measure only fork through wait4.
WAIT4 = r'''
#define _DEFAULT_SOURCE
#include "timer.h"
#include <errno.h>
#include <inttypes.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    uint64_t start = now_ns();
    pid_t child = fork();
    if (child < 0) { perror("fork"); return 1; }
    if (!child) {
        if (!freopen("/dev/null", "w", stdout)) _exit(1);
        execv(argv[1], argv + 1);
        perror(argv[1]);
        _exit(127);
    }
    int status;
    struct rusage usage;
    while (wait4(child, &status, 0, &usage) < 0) {
        if (errno != EINTR) { perror("wait4"); return 1; }
    }
    if (!WIFEXITED(status)) {
        fprintf(stderr, "child killed by signal %d\n", WTERMSIG(status));
        return 1;
    }
    if (WEXITSTATUS(status)) return WEXITSTATUS(status);
    printf("%" PRIu64 " %ld\n", now_ns() - start, usage.ru_maxrss);
}
'''


def run(command, **kwargs):
    return subprocess.run(command, cwd=ROOT, check=True, text=True,
                          stdout=subprocess.PIPE, **kwargs).stdout


def measure(wrapper, command, trials, prepare=None):
    times, peaks = [], []
    for index in range(trials + 1):
        if prepare:
            prepare()
        ns, rss = map(int, run([wrapper, *command]).split())
        if ns <= 0 or rss <= 0:
            raise ValueError(f'invalid child timing or peak RSS for {command}')
        if index:
            times.append(ns)
            peaks.append(rss)
    return {'ms': median(times) / 1e6, 'peak_rss_kib': max(peaks)}


def cli(blade, tmp, trials):
    wrapper = tmp / 'wait4'
    run([*GCC, '-Ibench/ref_c', '-x', 'c', '-', '-o', wrapper], input=WAIT4)
    fizz = tmp / 'fizzbuzz'
    commands = {
        'build fizzbuzz': ['build', '--nonfunc', '--std=LinuxHost', 'examples/fizzbuzz.blade',
                           '-o', fizz],
        'verify fizzbuzz': ['verify', fizz],
        'build derive_config': ['build', '--nonfunc', 'examples/derive_config/main.blade',
                                'examples/derive_config/records.derive', 'std/macros/derive.blade',
                                '-o', tmp / 'derive_config'],
        'build derive_config roundtrip': [
            'build', '--nonfunc', '--std', 'examples/derive_config/roundtrip.blade',
            'examples/derive_config/decode.derive', 'examples/derive_config/records.derive',
            'std/macros/derive.blade', '-o', tmp / 'roundtrip'],
        'test status_app replay': ['test', '--nonfunc', '--std',
                                   *[f'examples/status_app/{f}.blade'
                                     for f in ('page', 'status', 'driver', 'replay')]],
    }
    for name, paths in AUDIT_MODULES.items():
        commands[f'audit {name}'] = ['audit', '--status', *paths]
    return {name: measure(wrapper, [blade, *cmd], trials) for name, cmd in commands.items()}


def prove(blade, tmp, trials):
    results = {}
    for name, (path, before, after) in PROOF_MODULES.items():
        src = (ROOT / path).read_text()
        if src.count(before) != 1:
            raise ValueError(f'expected one edit site in {path}')
        results[f'cold {name}'] = measure(tmp / 'wait4', [blade, 'prove', path], trials)
        copy = tmp / Path(path).name
        cache = tmp / name
        command = [blade, 'prove', f'--cache={cache}', copy]

        def prime():
            if cache.exists():
                shutil.rmtree(cache)
            cache.mkdir()
            copy.write_text(src)
            if not re.search(r'\(checked [1-9]\d*\)', run(command)):
                raise ValueError(f'prove checked no goals for {name}')
            if not any(cache.iterdir()):
                raise ValueError(f'prove did not populate {cache}')
            copy.write_text(src.replace(before, after))

        results[f'edit {name}'] = measure(tmp / 'wait4', command, trials, prime)
    return results


def runtime(blade, tmp, trials):
    results = {}
    for module, (suite, labels) in SUITES.items():
        image = tmp / suite
        run([blade, 'build', '--nonfunc', '--std', f'bench/std/{suite}.blade', '-o', image])
        run([blade, 'verify', image])
        # Each driver checks the expected checksum and times just its kernels.
        # The suite driver already reports a warmup and median of five passes.
        times = {label: [] for label in labels}
        checksums = {}
        for index in range(trials + 1):
            output = run([image])
            for label in labels:
                pattern = (rf'^(?:\(workload )?{re.escape(label)} \(?checksum[= ](0x[0-9a-f]+)\)? '
                           r'(?:\(median-ns |ns=)([1-9]\d*)\b')
                rows = re.findall(pattern, output, re.MULTILINE)
                if len(rows) != 1:
                    raise ValueError(f'expected one timing row for {label}')
                checksum, ns = rows[0]
                if checksum != checksums.setdefault(label, checksum):
                    raise ValueError(f'inconsistent checksum for {label}')
                if index:
                    times[label].append(int(ns))
        for label in labels:
            results[f'{module} {label}'] = {'ms': median(times[label]) / 1e6,
                                            'checksum': checksums[label]}
    return results


def libz(tmp):
    ref = tmp / 'zlib_ref'
    run([*GCC, 'bench/ref_c/zlib_ref.c', '-lz', '-o', ref])
    return json.loads(run([ref]))


def corpora(ref):
    identities = {(r['corpus'], r['bytes']): r['crc32'] for r in ref['rows']}
    if len(identities) != 9 or len(ref['rows']) != 9:
        raise ValueError('expected nine distinct libz inputs')
    return ref['format'], ref['level'], identities


def metrics(report):
    if report['schema'] != 1:
        raise ValueError('unknown benchmark schema')
    for group in ('cli', 'prove', 'runtime'):
        for name, data in report[group].items():
            yield f'{group} {name} ms', data['ms']
            if group != 'runtime':
                yield f'{group} {name} KiB', data['peak_rss_kib']
    for row in report['libz']['rows']:
        label = f"libz {row['corpus']} {row['bytes']}"
        for op in ('deflate', 'inflate'):
            yield f'{label} {op} MB/s', row[f'{op}_MB_s']


def compare(baseline, current, tolerance):
    old = dict(metrics(baseline))
    new = dict(metrics(current))
    # A pre-prover baseline remains usable after the command is added.
    required = {name for name in new if not name.startswith('prove ') or baseline['prove']}
    if missing := required - old.keys():
        raise ValueError(f'baseline missing metrics: {sorted(missing)}')
    if corpora(baseline['libz']) != corpora(current['libz']):
        raise ValueError('libz inputs or options changed')
    for name, row in current['runtime'].items():
        if baseline['runtime'][name]['checksum'] != row['checksum']:
            raise ValueError(f'workload checksum changed: {name}')
    regressions = []
    for name, value in old.items():
        if type(value) not in (int, float) or not math.isfinite(value) or value <= 0:
            raise ValueError(f'invalid baseline for {name}')
        if name not in new:
            regressions.append(f'{name}: no longer measured')
            continue
        change = (new[name] - value) * 100 / value
        slower = -change if name.endswith('MB/s') else change
        if slower > tolerance and not math.isclose(slower, tolerance):
            regressions.append(f'{name}: {value:g} -> {new[name]:g} ({change:+.1f}%)')
    return regressions


def markdown(report):
    print(f"# Blade benchmarks (trials: {report['trials']})")
    print('\n| Command | Median ms | Peak RSS KiB |\n|---|---:|---:|')
    for group in ('cli', 'prove'):
        for name, row in report[group].items():
            prefix = 'prove ' if group == 'prove' else ''
            print(f"| {prefix}{name} | {row['ms']:.3f} | {row['peak_rss_kib']} |")
    if 'skipped' in report:
        print(f"\nSkipped proof timing. {report['skipped']}")
    print('\n| Workload | Median ms | Checksum |\n|---|---:|---|')
    for name, row in report['runtime'].items():
        print(f"| {name} | {row['ms']:.3f} | {row['checksum']} |")
    ref = report['libz']
    print(f"\n## libz {ref['version']} (raw DEFLATE, level {ref['level']}, "
          f"{ref['samples']} samples)")
    print('\n| Input | KiB | Compressed bytes | Deflate MB/s | Inflate MB/s |'
          '\n|---|---:|---:|---:|---:|')
    for row in ref['rows']:
        print(f"| {row['corpus']} | {row['bytes'] // 1024} | {row['compressed_bytes']} | "
              f"{row['deflate_MB_s']:.2f} | {row['inflate_MB_s']:.2f} |")
    if 'regressions' in report:
        print(f"\nRegressions beyond {report['tolerance_pct']:g}%: {len(report['regressions'])}")
        for message in report['regressions']:
            print(f'- {message}')


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--blade', type=Path, help='compiler executable (default: build/blade)')
    parser.add_argument('--trials', type=int, default=5,
                        help='CLI and runtime samples (1..101, default 5)')
    parser.add_argument('--json', nargs='?', const='-', metavar='FILE',
                        help='save JSON (default: build/prove-bench.json), '
                             'omit FILE for JSON stdout only')
    parser.add_argument('--check-baseline', type=Path, metavar='FILE',
                        help='compare against a previous JSON report and exit 1 on regression')
    parser.add_argument('--tolerance', type=float, default=10, metavar='PCT',
                        help='allowed time/RSS increase or throughput drop in percent (default 10)')
    args = parser.parse_args()
    if not 1 <= args.trials <= 101 or not 0 <= args.tolerance <= 100:
        parser.error('expected 1..101 trials and 0..100 percent tolerance')
    if args.check_baseline:
        baseline = json.loads(args.check_baseline.read_text())
    blade = args.blade.resolve() if args.blade else ROOT / 'build/blade'
    if not args.blade and not blade.exists():
        run(['./bootstrap.sh', 'build'])
    with TemporaryDirectory(dir='/tmp', prefix='blade-bench-') as tmp:
        work = Path(tmp)
        report = {'schema': 1, 'blade': str(blade), 'trials': args.trials,
                  'blade_sha256': sha256(blade.read_bytes()).hexdigest()}
        report['cli'] = cli(blade, work, args.trials)
        if re.search(r'\bblade prove\b', run([blade, '--help'])):
            report['prove'] = prove(blade, work, args.trials)
        else:
            report['prove'] = {}
            report['skipped'] = 'This blade does not advertise the prove command.'
        report['runtime'] = runtime(blade, work, args.trials)
        report['libz'] = libz(work)
    if args.check_baseline:
        report['tolerance_pct'] = args.tolerance
        report['regressions'] = compare(baseline, report, args.tolerance)
    text = json.dumps(report, indent=2, allow_nan=False)
    if args.json == '-':
        print(text)
    else:
        markdown(report)
        path = Path(args.json) if args.json else ROOT / 'build/prove-bench.json'
        if not args.check_baseline or not path.exists() or not path.samefile(args.check_baseline):
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text + '\n')
            print(f'\nJSON: {path}')
    return int(bool(report.get('regressions')))


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, TypeError, AttributeError, subprocess.CalledProcessError) as exc:
        sys.exit(f'prove_bench: {exc}')
