"""Check Blade from any directory. Add --bench for sequential timed runs."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from time import perf_counter

ROOT = Path(__file__).resolve().parents[1]
TEST = ROOT / 'test'
REF = ROOT / 'bench' / 'ref_c'
TOOL = ROOT / 'grammar' / 'tool' / 's1'
ENV = dict(os.environ, PYTHONDONTWRITEBYTECODE='1', PYTHONOPTIMIZE='0')


def suites(bench):
    # A deleted required test is a failure, not an excuse to skip it.
    scripts = ('hex0', 'asm0', 'asm0_gas', 'lisp0', 'grammar', 'frontend', 'audit_gate')
    native = ('isa_x86_64', 'proof_kernel', 'solver', 'trans_val', 'nonfunc', 'dst',
              'agent_cli', 'elf_audit', 'wasm32_tval')
    paths = {TEST / f'test_{name}.py' for name in scripts}
    paths.update(TEST.glob('test_*.py'))
    paths.update(TEST.glob('test_*.sh'))
    script_names = set()
    for script in sorted(paths):
        name = script.stem[len('test_'):]
        if name in script_names:
            name += script.suffix
        script_names.add(name)
        runner = sys.executable if script.suffix == '.py' else 'sh'
        extra = ['--bench'] if bench and name == 'grammar' else []
        yield name, [runner, script, *extra]

    # Discover new stages (boot, bootstrap, wasm32, tval_simd, wpo, ...).
    dirs = {TEST / name for name in native}
    dirs.update(p for p in TEST.iterdir() if p.is_dir() and p.name != 'fixtures')
    for path in sorted(dirs):
        name = path.name + ('_native' if path.name in script_names else '')
        makefile = path / 'Makefile'
        if makefile.is_file() or path.name in native:
            targets = ['check']
            if bench and makefile.is_file() and re.search(r'^bench\s*:', makefile.read_text(), re.M):
                targets.append('bench')
            yield name, ['make', '-s', '-C', path, *targets]
        else:
            for file in ('check.sh', 'test.sh', 'run.sh', 'check.py'):
                if (path / file).is_file():
                    yield name, [sys.executable if file.endswith('.py') else 'sh', path / file]
                    break
    yield 'blade', [sys.executable, REF.parent / 'blade' / 'check.py']
    yield 'ref_c', ['sh', REF / 'check.sh']
    if bench:
        yield 'bench', ['sh', REF / 'run.sh', '--json']


def elapsed(start):
    return round(1000 * (perf_counter() - start), 3)


def metrics(name, output):
    if name == 'bench':
        rows = json.loads(output)
        if not isinstance(rows, list) or not rows or not all(isinstance(r, dict) for r in rows):
            raise ValueError('expected a nonempty benchmark array')
        return {'benchmarks': rows}
    values = {}
    for key, value, total in re.findall(r'\b(\w+)=(-?\d+(?:\.\d+)?)(?:/(\d+))?(?=\s|$)', output):
        values[key] = float(value) if '.' in value else int(value)
        if total:
            values[key + '_total'] = int(total)
    if name == 'asm0_gas':
        count = re.search(r'exact seed match and (\d+) instruction encodings', output)
        if count:
            values.update(seed_match=1, instruction_encodings=int(count[1]))
    result = {'metrics': values}
    if name in ('ref_c', 'blade'):
        checks = re.findall(r'^(\w+)\.(?:c|blade): (?:ok )?([\da-f]{16})$', output, re.M)
        result['checksums'] = dict(checks)
        values['workloads'] = len(checks)
    return result


def invoke(command):
    return subprocess.run(command, cwd=ROOT, capture_output=True, timeout=900, env=ENV,
                          encoding='utf-8', errors='replace', check=True)


def run(name, command):
    start = perf_counter()
    result = {'passed': False}
    try:
        p = invoke(command)
        result.update(metrics(name, p.stdout if name == 'bench' else p.stdout + '\n' + p.stderr))
        result['passed'] = True
    except subprocess.CalledProcessError as exc:
        result.update(exit_code=exc.returncode, error=(exc.stdout + exc.stderr).strip() or str(exc))
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        result['error'] = str(exc)
    if command[0] == 'make':
        try:
            invoke([*command[:4], 'clean'])
        except (OSError, subprocess.SubprocessError) as exc:
            result.update(passed=False, error=result.get('error', '') + f' cleanup: {exc}')
    result['duration_ms'] = elapsed(start)
    return result


def execute(bench):
    # Native suites have disjoint build trees. Script drivers can share s1;
    # run those in order. Never overlap benchmark workloads.
    jobs = list(suites(bench))
    existing = TOOL.exists()
    try:
        with ThreadPoolExecutor(max_workers=6) as pool:
            futures = {n: pool.submit(run, n, c) for n, c in jobs if c[0] == 'make' and not bench}
            # Finish serial drivers before waiting on outstanding make jobs.
            for name, command in sorted(jobs, key=lambda pair: pair[0] in futures):
                yield name, futures[name].result() if name in futures else run(name, command)
    finally:
        if not existing:
            TOOL.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--quick', action='store_true', help='correctness suites only (default)')
    mode.add_argument('--bench', action='store_true', help='also run benchmark variants')
    parser.add_argument('--json', action='store_true', help='print one JSON document')
    args = parser.parse_args()
    start = perf_counter()
    results = {}
    for name, result in execute(args.bench):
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
