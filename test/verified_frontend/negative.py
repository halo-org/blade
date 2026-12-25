"""Reject a damaged certificate only for its expected replay error."""
import json
from pathlib import Path
import subprocess
import sys


out = Path(sys.argv[1])
rejected = 0


def reject(cmd, data, diagnostic):
    global rejected
    p = subprocess.run(cmd, input=data, capture_output=True, timeout=10)
    if p.returncode != 1 or p.stdout or p.stderr.strip() != diagnostic.encode():
        raise AssertionError((cmd, p.returncode, p.stderr[:512]))
    rejected += 1


trace = (out / 'trace').read_bytes()
for mutation, why in ((trace[:-1], 'DFA row byte offset'),
                      (trace + b'!', 'trailing proof data'),
                      (bytes(4) + trace[4:], 'src[i] within object'),
                      (trace[:4] + bytes(4) + trace[8:], 'src[i] within object')):
    reject([out / 'replay'], mutation, 'failed: ' + why)


def corrupt(change, why):
    proof = json.loads((out / 'grammar.json').read_text())
    change(proof)
    reject([sys.executable, '-B', 'proof.py', 'replay'], json.dumps(proof).encode(),
           'invalid witness: ' + why)


corrupt(lambda p: p['steps'].pop(next(iter(p['steps']))), 'missing derivation')
corrupt(lambda p: p['states'][1].clear(), 'entry/accept')
corrupt(lambda p: p['lexer'][1][1].__setitem__(40, 0), 'lexer transition')
corrupt(lambda p: p['lexer'][0][1].clear(), 'dead/start')
print(f'corrupt_certs_rejected={rejected}')
