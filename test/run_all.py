"""Run repository checks from any directory. Add --bench for timed C baselines."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import subprocess
import sys
from time import perf_counter

ROOT = Path(__file__).resolve().parents[1]
TEST = ROOT / 'test'
REF = ROOT / 'bench' / 'ref_c'


def suites(bench):
    # A missing mandatory suite must be reported as a failure, not skipped.
    for stage in ('hex0', 'asm0', 'lisp0', 'grammar', 'boot', 'bootstrap'):
        extra = ['--bench'] if bench and stage in ('grammar', 'bootstrap') else []
        yield stage, [sys.executable, TEST / 'reference' / f'test_{stage}.py', *extra]
    yield 'cli_native', [ROOT / 'test.sh', '--cli']
    # Let make overlap independent compilations on a cold quick run.
    targets = ['check', 'bench'] if bench else ['-j4', '--output-sync=target', 'check']
    for stage in ('isa_x86_64', 'dst', 'proof_kernel'):
        yield stage, ['make', '-C', TEST / stage, *targets]
    yield 'ref_c', ['sh', REF / 'check.sh']
    if bench:
        yield 'bench', ['sh', REF / 'run.sh', '--json']


def elapsed(start):
    return round(1000 * (perf_counter() - start), 3)


def report(name, text):
    if name == 'bench':
        rows = json.loads(text)
        if not isinstance(rows, list) or not rows or not all(isinstance(r, dict) for r in rows):
            raise ValueError('expected a nonempty benchmark array')
        return {'benchmarks': rows}
    pairs = re.findall(r'\b(\w+)=(-?\d+(?:\.\d+)?)(?=\s|$)', text)
    metrics = {k: float(v) if '.' in v else int(v) for k, v in pairs}
    if name == 'ref_c':
        import os

        names = {f.stem for f in (REF / 'tests').glob('*.c')}
        compilers = [os.environ['CC']] if os.environ.get('CC') else ['gcc', 'clang']
        mode = os.environ.get('SANITIZE') or 'both'
        tiers = ['0', '1'] if mode == 'both' else [mode]
        lines = iter(text.splitlines())
        reference = None
        for compiler in compilers:
            for tier in tiers:
                header = next(lines, '')
                tool, option, flags = header.partition(' -O3')
                if (tool != compiler or not option or
                        ('-fsanitize=address,undefined' in flags.split()) != (tier == '1')):
                    raise ValueError(f'unexpected reference toolchain: {header}')
                checks = {}
                for _ in names:
                    line = next(lines, '')
                    row = re.fullmatch(r'  (\w+): ([1-9]\d*) cases, ok ([0-9a-f]{16})', line)
                    if not row or row[1] not in names or row[1] in checks:
                        raise ValueError(f'invalid or duplicate reference row: {line}')
                    checks[row[1]] = int(row[2]), row[3]
                summary = next(lines, '')
                count = sum(n for n, _ in checks.values())
                if (len(checks) < 8 or count != metrics.get('differential_cases') or
                        metrics.get('malformed', 0) <= 0 or
                        summary != f"differential_cases={count} malformed={metrics['malformed']}"):
                    raise ValueError(f'inconsistent reference totals: {summary}')
                if reference is not None and checks != reference:
                    raise ValueError(f'inconsistent reference counts or checksums: {header}')
                reference = checks
        if next(lines, None) is not None:
            raise ValueError('unexpected trailing reference output')
        return {'metrics': metrics, 'checksums': {k: v for k, (_, v) in reference.items()}}
    # A successful command with a missing or truncated report is not a pass.
    if not metrics or (name == 'grammar' and metrics.get('LL1_conflicts') != 0):
        raise ValueError(f'missing or invalid {name} metrics')
    if name == 'dst':
        for key, expected in [('replay_deterministic', '1'), ('replayed', '32768'),
                              ('wal_retry_cases', '48')]:
            if [v for k, v in pairs if k == key] != [expected]:
                raise ValueError(f'expected one {key}={expected} report')
    if name == 'proof_kernel':
        attacks = [int(v) for k, v in pairs if k == 'attacks_rejected']
        if len(attacks) < 4 or min(attacks) < 137 or metrics.get('sanitizer_clean') != 1:
            raise ValueError('incomplete kernel or sanitizer reports')
        for key in ('extent_accept', 'extent_reject', 'direct_accept', 'direct_reject', 'forged_direct'):
            counts = [int(v) for k, v in pairs if k == key]
            if len(counts) != 4 or len(set(counts)) != 1 or not counts[0]:
                raise ValueError(f'inconsistent projection counts: {key}={counts}')
        if [v for k, v in pairs if k == 'projection_replay'] != ['2']:
            raise ValueError('missing Dev or Release projection replay')
        for key, floor in [('native_images', 8), ('native_frames', 2000), ('native_ops', 200000),
                           ('native_compact', 1000), ('native_rejected', 32)]:
            counts = [int(v) for k, v in pairs if k == key]
            if len(counts) != 3 or len(set(counts)) != 1 or counts[0] < floor:
                raise ValueError(f'incomplete GCC/Clang/sanitized ELF audits: {key}={counts}')
        if [v for k, v in pairs if k == 'native_replay'] != ['2']:
            raise ValueError('missing native controls replay')
    if name == 'isa_x86_64':
        sha = [v for k, v in pairs if k == 'native_sha']
        if sha not in (['0'] * 3, ['1'] * 3):
            raise ValueError(f'inconsistent native SHA coverage: {sha}')
        # One in eight of the 131072 emitted paths is model-only without SHA-NI.
        count = '524288' if sha[0] == '1' else '507904'
        for key, expected in [('diff_sequences', count), ('diff_mismatches', '0')]:
            if [v for k, v in pairs if k == key] != [expected] * 3:
                raise ValueError(f'expected three {key}={expected} reports')
    return {'metrics': metrics}


def run(name, command):
    start = perf_counter()
    result = {'passed': False}
    try:
        p = subprocess.run(command, cwd=ROOT, capture_output=True, timeout=900,
                           encoding='utf-8', errors='replace', check=True)
        result.update(report(name, p.stdout), passed=True)
    except subprocess.CalledProcessError as exc:
        result.update(exit_code=exc.returncode, error=(exc.stdout + exc.stderr).strip())
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        result['error'] = str(exc)
    result['duration_ms'] = elapsed(start)
    return result


def run_suites(bench):
    # Keep timed runs isolated and report in suite order.
    jobs = list(suites(bench))
    with ThreadPoolExecutor(max_workers=1 if bench else len(jobs)) as pool:
        pending = {}
        for name, command in jobs:
            # test.sh --cli rewrites build/blade1 and build/blade_rel.
            # Do not let the C matrix execute a partially rebuilt compiler.
            if name == 'ref_c' and not bench:
                pending['cli_native'].result()
            pending[name] = pool.submit(run, name, command)
        for name, future in pending.items():
            yield name, future.result()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--quick', action='store_true', help='correctness suites only (default)')
    mode.add_argument('--bench', action='store_true', help='also run all C benchmark variants')
    parser.add_argument('--json', action='store_true', help='print one JSON document')
    args = parser.parse_args()
    start = perf_counter()
    results = {}
    for name, result in run_suites(args.bench):
        results[name] = result
        if not args.json:
            status = 'PASS' if result['passed'] else 'FAIL'
            print(f"{status} {name} {result['duration_ms']:.3f} ms", flush=True)
            if 'error' in result:
                print(result['error'], file=sys.stderr)
            if args.bench and result.get('metrics'):
                print('  ' + ' '.join(f'{k}={v}' for k, v in result['metrics'].items()))
            for row in result.get('benchmarks', []):
                print('  ' + ' '.join(f'{k}={v}' for k, v in row.items()))
    passed = sum(r['passed'] for r in results.values())
    total = results['asm0'].get('metrics', {}).get('total_seed_bytes')
    summary = dict(passed=passed == len(results), suites_passed=passed,
                   suites_failed=len(results) - passed, duration_ms=elapsed(start),
                   seed_bytes=total, suites=results)
    if args.json:
        print(json.dumps(summary, sort_keys=True))
    else:
        print(f"{passed}/{len(results)} passed in {summary['duration_ms']:.3f} ms")
        if total is not None:
            print(f'hex0 + asm0: {total} bytes')
    return 0 if summary['passed'] else 1


if __name__ == '__main__':
    sys.exit(main())
