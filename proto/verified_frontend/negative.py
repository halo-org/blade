"""Negative controls for both certificate formats, not malformed input fuzz."""
import json
from pathlib import Path
import subprocess
import sys


def reject(cmd, data):
    p = subprocess.run(cmd, input=data, capture_output=True, timeout=10)
    if p.returncode != 1 or not p.stderr:
        raise AssertionError((cmd, p.returncode, p.stdout, p.stderr))


trace = Path('build/trace').read_bytes()
for mutation in (trace[:-1], trace+b'!', bytes(4)+trace[4:], trace[:4]+bytes(4)+trace[8:]):
    reject(['./build/replay'], mutation)


def corrupt(change):
    proof = json.loads(Path('build/grammar.json').read_text())
    change(proof)
    reject([sys.executable, 'proof.py', 'replay'], json.dumps(proof).encode())


corrupt(lambda p: p['steps'].pop(next(iter(p['steps']))))
corrupt(lambda p: p['states'][1].clear())
corrupt(lambda p: p['lexer'][1][1].__setitem__(40, 0))
corrupt(lambda p: p['lexer'][0][1].clear())
print('negative_proof_controls=8')
