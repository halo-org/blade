"""Host test adapter to a fresh bootstrap, not a grammar or audit implementation."""
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def forms(data):
    # For structural comparisons on already parsed files only.
    stack = [[]]
    for atom in re.findall(r'"(?:\\.|[^"\\])*"|[()]|[^\s()"]+', data.decode('ascii')):
        if atom == '(':
            stack.append([])
        elif atom == ')':
            form = tuple(stack.pop())
            stack[-1].append(form)
        else:
            stack[-1].append(atom)
    require(len(stack) == 1, 'unclosed form')
    return stack[0]


class Blade:
    def __init__(self, tmp):
        work = Path(tmp) / 'cli'
        subprocess.run([ROOT / 'bootstrap.sh', work], check=True, timeout=60)
        self.exe = work / 'blade_rel'
        self.input = work / 'input.blade'
        self.reader = work / 'headers'

    def run(self, mode, *paths, data=None, expected=0):
        if data is not None:
            require(not paths, 'choose paths or in-memory input')
            self.input.write_bytes(data)
            paths = (self.input,)
        p = subprocess.run([self.exe, mode, *paths], capture_output=True, timeout=12)
        require(p.returncode == expected and not (expected and p.stdout),
                (mode, paths, data and data[:250], p.returncode, p.stderr))
        return p.stdout

    def canonical(self, paths, core=True):
        if core:
            for mode in ('check', 'core'):
                self.run(mode, *paths)
        # check/core enforce syntax, not whitespace. Never assume otherwise.
        for path in paths:
            require(self.run('fmt', path) == path.read_bytes(), f'{path}: noncanonical bytes')

    def headers(self, path):
        if not self.reader.exists():
            modules = [ROOT / 'src' / f'{m}.blade' for m in ('lex', 'parse', 'fmt')]
            self.run('--mode=release', *modules, ROOT/'test/blade/headers.blade', '-o', self.reader)
        with path.open('rb') as src:
            data = subprocess.check_output([self.reader], stdin=src, timeout=12)
        (_, _, _, _, *decls), = forms(path.read_bytes())
        expected = [tuple(x for x in d if not isinstance(x, tuple) or x[0] not in ('proof', 'body'))
                    for d in decls if d[0] in ('fn', 'axiom') or d[0] == 'struct' and d[3][0] == 'inv']
        require(forms(data) == expected, f'{path}: header omission or implementation leak')
        return data
