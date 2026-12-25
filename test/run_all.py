"""Run repository checks from any directory. Add --bench for timed C baselines."""

import argparse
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
    # Required suites must fail visibly if deleted, not vanish from discovery.
    for stage in ('hex0', 'asm0', 'lisp0', 'grammar', 'boot', 'bootstrap'):
        script = TEST / f'test_{stage}.py'
        if stage in ('hex0', 'asm0') or script.is_file():
            extra = ['--bench'] if bench and stage in ('grammar', 'bootstrap') else []
            yield stage, [sys.executable, script, *extra]
    yield 'cli_native', [TEST / 'test_cli_native.sh']
    for stage in ('isa_x86_64', 'dst', 'proof_kernel'):
        path = TEST / stage
        if path.is_file():
            yield stage, [path]
        elif path.is_dir():
            for name in ('check.sh', 'test.sh', 'run.sh', 'check.py'):
                if (path / name).is_file():
                    yield stage, [sys.executable if name.endswith('.py') else 'sh', path / name]
                    break
            else:
                makefile = path / 'Makefile'
                targets = ['check']
                if bench and makefile.is_file() and re.search(r'^bench:', makefile.read_text(), re.M):
                    targets.append('bench')
                yield stage, ['make', '-C', path, *targets]
    yield 'ref_c', ['sh', REF / 'check.sh']
    if bench:
        yield 'bench', ['sh', REF / 'run.sh', '--json']


def elapsed(start):
    return round(1000 * (perf_counter() - start), 3)


def run(name, command):
    start = perf_counter()
    result = {'passed': False}
    try:
        p = subprocess.run(command, cwd=ROOT, capture_output=True, timeout=900,
                           encoding='utf-8', errors='replace')
        if p.returncode:
            result.update(exit_code=p.returncode, error=(p.stdout + p.stderr).strip())
        else:
            if name == 'bench':
                rows = json.loads(p.stdout)
                if not isinstance(rows, list) or not rows or not all(isinstance(r, dict) for r in rows):
                    raise ValueError('expected a nonempty benchmark array')
                result['benchmarks'] = rows
            else:
                metrics = re.findall(r'\b(\w+)=(-?\d+(?:\.\d+)?)(?=\s|$)', p.stdout)
                result['metrics'] = {k: float(v) if '.' in v else int(v) for k, v in metrics}
                if name == 'ref_c':
                    checks = re.findall(r'^(\w+)\.c: ok ([\da-f]{16})$', p.stdout, re.M)
                    result['checksums'] = dict(checks)
            result['passed'] = True
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        result['error'] = str(exc)
    result['duration_ms'] = elapsed(start)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--quick', action='store_true', help='correctness suites only (default)')
    mode.add_argument('--bench', action='store_true', help='also run all C benchmark variants')
    parser.add_argument('--json', action='store_true', help='print one JSON document')
    args = parser.parse_args()
    start = perf_counter()
    results = {}
    for name, command in suites(args.bench):
        result = run(name, command)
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
