"""Check a full scoreboard report, or produce one when run without arguments."""
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent


def verify(report):
    stages = report['bootstrap']['stages']
    for seed in ['hex0', 'asm0']:
        lines = (HERE.parent / 'seed' / (seed + '.hex')).read_text().splitlines()
        image = bytes.fromhex(' '.join(line.partition('#')[0] for line in lines))
        assert hashlib.sha256(image).hexdigest() == stages[seed]['sha256']
    assert stages['lisp0']['bytes'] > 0
    assert report['bootstrap']['cold_ms'] >= sum(elem['ms'] for elem in stages.values())
    if 'blade2' in stages:
        assert report['bootstrap']['fixed_point']
        assert stages['blade1']['sha256'] == stages['blade2']['sha256']
    else:
        assert report['bootstrap']['fixed_point'] is None and report['bootstrap']['pending']
    assert len(report['verification']) >= 6 and min(report['verification'].values()) > 0
    rows = report['benchmarks']
    assert len(rows) == 8 and len({r['workload'] for r in rows}) == 8
    count = len(report['verification']) + 2 * len(stages) + 1
    for row in rows:
        assert row['items'] > 0 and len(row['checksum']) == 16
        runs = row['runs']
        for metric in ('runtime_ms', 'compile_ms', 'binary_bytes'):
            for variant in ('native', 'wasm32', 'gcc-O3', 'clang-O3'):
                assert runs[variant][metric] > 0 and math.isfinite(runs[variant][metric])
                count += 1
            for output in ('native', 'wasm32'):
                for ref in ('gcc-O3', 'clang-O3'):
                    ratio = row['ratios'][output][ref][metric]
                    assert math.isclose(ratio * runs[ref][metric], runs[output][metric])
    assert report['metrics_collected'] == count
    print(f'metrics_collected={count} valid_ratios={len(rows)*12}')


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('test assertions must be enabled')
    script = HERE / 'scoreboard.py'
    if len(sys.argv) > 1:
        data = Path(sys.argv[1]).read_bytes()
    else:
        data = subprocess.check_output([sys.executable, script, '--json'], timeout=1000)
    verify(json.loads(data))
    invalid = subprocess.run([sys.executable, script, '--cpu', '-1'], capture_output=True)
    assert invalid.returncode != 0 and not invalid.stdout and b'affinity' in invalid.stderr
