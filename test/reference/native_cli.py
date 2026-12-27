"""Shared host checks for private seed builds and the native CLI."""
from contextlib import contextmanager
import os
from pathlib import Path
import re
from statistics import median
from struct import pack
import subprocess
from tempfile import TemporaryDirectory
from time import perf_counter_ns

if not __debug__:
    raise RuntimeError('Run without -O to enable test assertions')

ROOT = Path(__file__).resolve().parents[2]


@contextmanager
def workspace(parent=None):
    with TemporaryDirectory(dir=parent) as tmp:
        yield Path(tmp)


def checked(*cmd, data=None, status=0, error=b'', timeout=8, stdout=subprocess.PIPE, **options):
    """Require an exact status and stderr. Pass error=None to inspect diagnostics separately."""
    p = subprocess.run(cmd, input=data, stdout=stdout, stderr=subprocess.PIPE, timeout=timeout, **options)
    if p.returncode != status or (error is not None and p.stderr != error):
        raise AssertionError((cmd, data and data[:80], status, p.returncode,
                              (p.stdout or b'')[:256], p.stderr[:512]))
    return p


def median_ns(samples, expected, fn, *args, **kwargs):
    """Time the call, then check each result outside the measured interval."""
    times = []
    for _ in range(samples):
        start = perf_counter_ns()
        value = fn(*args, **kwargs)
        times.append(perf_counter_ns() - start)
        assert value == expected, (fn, args[:1])
    return median(times)


def header(entry, segments=1):
    return pack('<16sHHIQQQI6H', bytes.fromhex('7f454c46020101'), 2, 62, 1,
                entry, 64, 0, 0, 64, 56, segments, 0, 0, 0)


def elf(code):
    size = 120 + len(code)
    load = pack('<II6Q', 1, 5, 0, 0x400000, 0x400000, size, size, 4096)
    return header(0x400078) + load + code


def read_exe(path):
    # One static RX segment, no writable storage. Check every header byte.
    image = path.read_bytes()
    assert os.access(path, os.X_OK) and image == elf(image[120:]), path
    return image


def forms(data):
    # For structural comparisons on already parsed files. Keep quoted text intact.
    stack = [[]]
    tokens = re.findall(r'"(?:\\.|[^"\\])*"|[()]|[^\s()"]+|"', data.decode('ascii'))
    assert '"' not in tokens, 'unclosed string'
    for atom in tokens:
        if atom == '(':
            stack.append([])
        elif atom == ')':
            assert len(stack) > 1, 'unmatched close'
            form = tuple(stack.pop())
            stack[-1].append(form)
        else:
            stack[-1].append(atom)
    assert len(stack) == 1, 'unclosed form'
    return stack[0]


class Blade:
    def __init__(self, tmp):
        work = Path(tmp) / 'cli'
        checked(ROOT / 'bootstrap.sh', work, timeout=60)
        self.exe = work / 'blade_rel'
        self.input = work / 'input.blade'
        self.reader = None

    def run(self, mode, *paths, data=None, expected=0):
        if data is not None:
            assert not paths, 'choose paths or in-memory input'
            self.input.write_bytes(data)
            paths = (self.input,)
        p = checked(self.exe, mode, *paths, status=expected, error=None, timeout=12)
        assert not expected or not p.stdout, (mode, paths, p.stdout[:250])
        return p.stdout

    def text(self, mode, *paths, data=None, expected=0):
        encoded = data.encode() if data is not None else None
        return self.run(mode, *paths, data=encoded, expected=expected).decode()

    def canonical(self, paths, core=True):
        if core:
            for mode in ('check', 'core'):
                self.run(mode, *paths)
        # check/core enforce syntax, not whitespace. Never assume otherwise.
        for path in paths:
            assert self.run('fmt', path) == path.read_bytes(), f'{path}: noncanonical bytes'

    def headers(self, path):
        if self.reader is None:
            reader = self.exe.parent / 'headers'
            reader.unlink(missing_ok=True)
            modules = [ROOT / 'src' / f'{m}.blade' for m in ('lex', 'parse', 'fmt')]
            self.run('--internal-release', *modules, ROOT/'test/blade/compiler/headers.blade', '-o', reader)
            self.reader = reader
        with path.open('rb') as src:
            data = checked(self.reader, stdin=src, timeout=12).stdout
        (_, _, _, _, *decls), = forms(path.read_bytes())
        expected = [tuple(x for x in d if not isinstance(x, tuple) or x[0] not in ('proof', 'body'))
                    for d in decls if d[0] in ('fn', 'axiom') or d[0] == 'struct' and d[3][0] == 'inv']
        assert forms(data) == expected, f'{path}: header omission or implementation leak'
        return data
