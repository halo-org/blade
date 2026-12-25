"""Run with python3 test.py. No source or interface discovery is implicit."""
from pathlib import Path
from statistics import mean
from tempfile import TemporaryDirectory
import os
import re
import subprocess
import sys

from blade import digest, parser
from protocol import SCHEMA, decode, encode


DRIVER = Path(__file__).resolve().with_name('blade.py')
LINUX = 'x86_64-linux'


def run(*args, rc=0):
    p = subprocess.run([sys.executable, DRIVER, *args], capture_output=True,
                       env={**os.environ, 'PYTHONHASHSEED': 'random'})
    assert p.returncode == rc, (args, p.returncode, p.stdout[:100], p.stderr[:200])
    assert not (p.stdout if rc else p.stderr)
    return p.stderr if rc else p.stdout


def cli(path, action, *interfaces, mode='release', target=LINUX, rc=0):
    return run(f'--mode={mode}', f'--target={target}', action,
               *(f'--iface={p}' for p in interfaces), path, rc=rc)


# source, exact failing expression, code, symbolic VC, witness, false hypothesis
BAD = [
    ('module Add\narg x 240 255\nlet n = x + 8\nreturn n',
     'x + 8', 'overflow', 'x+8<=255', {'x': 248}, '256<=255'),
    ('module Sub\narg a 1 9\narg b 0 2\nlet n = a - b\nreturn n',
     'a - b', 'underflow', 'a>=b', {'a': 1, 'b': 2}, '1>=2'),
    ('module Mul\narg x 0 18\nlet n = x * x\nreturn n',
     'x * x', 'overflow', 'x*x<=255', {'x': 16}, '256<=255'),
    ('module Div\narg d 0 4\nlet n = 24 / d\nreturn n',
     '24 / d', 'div0', 'd!=0', {'d': 0}, '0!=0'),
    ('module Mod\narg x 0 9\nrequire x >= 2\nlet d = x - 2\nlet n = 4 % d\nreturn n',
     '4 % d', 'mod0', 'd!=0', {'x': 2}, '0!=0'),
    ('module Shr\narg b 0 8\nlet n = 200 >> b\nreturn n',
     '200 >> b', 'shift', 'b<8', {'b': 8}, '8<8'),
    ('module Shl\narg x 0 255\nlet n = x << 2\nreturn n',
     'x << 2', 'overflow', 'x<<2<=255', {'x': 64}, '256<=255'),
    ('module Slice\narg i 0 16\nindex i 16\nreturn i',
     'i 16', 'index', 'i<16', {'i': 16}, '16<16'),
    ('module Δ\r\narg x 0 7\r\nrequire x != 0\r\nassert  x\t< 6  \r\nreturn x',
     'x\t< 6', 'assert', 'x<6', {'x': 6}, '6<6'),
    ('module Post\narg x 0 4\nlet y = x + 1\nreturn y\nensure result <= 4',
     'result <= 4', 'ensure', 'result<=4', {'x': 4}, '5<=4'),
]


def measure(path):
    sizes = []
    for text, span, code, vc, witness, need in BAD:
        raw = (text+'\n').encode()
        path.write_bytes(raw)
        failure = cli(path, '--emit=proof', rc=1)
        goal = cli(path, '--query=goal')
        assert failure == cli(path, '--emit=elf', mode='dev', rc=1)
        assert goal == cli(path, '--query=goal', mode='dev')
        d, q = decode('failure', failure), decode('goal', goal)
        assert encode(d) == failure and encode(q) == goal
        assert q.pop('given') and d == q
        a, b = d['at']
        assert raw[a:b] == span.encode() and a == raw.index(span.encode())
        assert d['code'] == code and d['vc'] == vc and d['in'] == witness
        assert d['need'] == [need] and d['m'] == text.split()[1]
        sizes.append((len(failure), len(goal), *[len(re.findall(rb'\w+|[^\w\s]', x))
                                                for x in (failure, goal)]))
    for malformed in [failure.rstrip(), failure+b' ', encode({**d, 'at': [3, 1]}),
                      encode({**d, 'need': []}), encode({**d, 'in': {'x': 256}})]:
        try:
            decode('failure', malformed)
        except ValueError:
            continue
        raise AssertionError(malformed)
    flags = [a for a in parser()._actions if a.option_strings and a.dest != 'help']
    print('cli_flags_count', len(flags))
    print('schema_fields_count', len(set.union(*map(set, SCHEMA.values()))))
    print('failure_fields_count', len(SCHEMA['failure']))
    print('goal_fields_count', len(SCHEMA['goal']))
    for label, values, cap in zip(('diag_bytes', 'query_bytes', 'diag_tokens', 'query_tokens'),
                                  zip(*sizes), (125, 175, 75, 100)):
        avg = mean(values)
        assert avg <= cap, (label, avg)
        print('avg_'+label, avg)


def bindings(tmp):
    def file(name, src):
        p = tmp / name
        p.write_text(src)
        return p

    def build(name, src, *interfaces):
        source = file(name+'.blade', f'module {name}\n{src}\nreturn 1\n')
        iface = tmp / (name+'.biface')
        iface.write_bytes(cli(source, '--emit=iface', *interfaces))
        return iface

    leaf = build('Clock', 'axiom hw.timer\naxiom mmio.counter\neffect read')
    a = build('A', 'import Clock\naxiom isa.pause', leaf)
    b = build('B', 'import Clock\naxiom ffi.uart\neffect io', leaf)
    src = file('App.blade', '''module App
import A
import B
axiom hw.dma
effect write
arg x 0 31
arg y 1 8
entry 10 4
require x < 20
let z = x * y
assert z <= 152
return z
ensure result >= x
''')
    deps = [leaf, a, b]
    result = cli(src, '--emit=trust-manifest', *deps)
    assert result == cli(src, '--emit=trust-manifest', *reversed(deps), mode='dev')
    manifest = decode('trust-manifest', result)
    assert manifest['trust'] == {
        '@target': sorted(['ffi.linux.exit', 'ffi.linux.elf64_load', 'hw.x86_64.fetch',
                           'isa.x86_64.mov', 'isa.x86_64.syscall']),
        'Clock': ['hw.timer', 'mmio.counter'], 'B': ['ffi.uart'], 'A': ['isa.pause'],
        'App': ['hw.dma']}
    assert manifest['deps'] == {'A': digest(a.read_bytes()), 'B': digest(b.read_bytes())}
    metadata = {'effects': ['io', 'read', 'write'],
                'type': {'args': [['x', 0, 31], ['y', 1, 8]], 'ret': 'u8',
                         'pre': ['x<20'], 'post': ['result>=x']},
                'bounds': {'steps': 4, 'u8': 4, 'cases': 256}}
    iface = decode('iface', cli(src, '--emit=iface', *deps))
    for key, val in metadata.items():
        assert decode(key, cli(src, '--query='+key, *deps))[key] == val == iface[key]
    assert decode('verified', cli(src, '--query=goal', *deps))['vc'] is None
    proof = decode('proof', cli(src, '--emit=proof', *deps))['proof']
    assert proof['rows'] == [[x, y, x*y] for x in range(20) for y in range(1, 9)]
    assert proof['source'] == digest(src.read_bytes())
    dev = decode('proof', cli(src, '--emit=proof', *deps, mode='dev'))['proof']
    assert len(dev.pop('spans')) == 4 and dev == proof
    exe = tmp / 'app'
    exe.write_bytes(cli(src, '--emit=elf', *deps))
    exe.chmod(0o700)
    assert subprocess.run([exe]).returncode == 40
    for error, paths in [('missing', [a, b]), ('duplicate', [*deps, leaf]),
                         ('unused', [*deps, build('Unused', 'effect write')])]:
        assert decode('error', cli(src, '--emit=iface', *paths, rc=2))['code'] == error
    assert decode('error', cli(src, '--emit=iface', *deps, target='wasm32', rc=2))['code'] == 'target'
    leaf.write_bytes(leaf.read_bytes().replace(b'hw.timer', b'hw.clock'))
    assert decode('error', cli(src, '--emit=iface', *deps, rc=2))['code'] == 'stale'
    leaf.write_bytes(leaf.read_bytes().replace(b'hw.clock', b'fake'))
    assert decode('error', cli(src, '--emit=iface', *deps, rc=2))['code'] == 'iface'
    print('interface closure, trust, proof replay, Linux execution and metadata passed')


def targets(path):
    path.write_text('module top\nreturn 255\n')
    wasm = cli(path, '--emit=wasm', target='wasm32')
    assert wasm.startswith(b'\0asm\x01\0\0\0') and wasm.endswith(b'\x41\xff\x01\x0b')
    free = cli(path, '--emit=elf', target='freestanding')
    assert free.startswith(b'\x7fELF') and free[120:] == b'\xb8\xff\0\0\0\xc3'
    for emit, target in [('elf', 'wasm32'), ('wasm', LINUX), ('wasm', 'freestanding')]:
        assert decode('error', cli(path, '--emit='+emit, target=target, rc=2))['code'] == 'format-target'
    assert decode('error', run('--emit=proof', path, rc=2))['code'] == 'usage'
    for src, error in [('arg a 0 1\nreturn a', 'entry'),
                       ('arg a 1 1\nentry 0\nreturn a', 'entry'),
                       ('arg x 0 1\nrequire x > 1\nreturn x', 'empty-domain'),
                       ('arg a 0 255\narg b 0 255\narg c 0 1\nreturn a', 'domain')]:
        path.write_text('module T\n'+src)
        assert decode('error', cli(path, '--emit=elf', rc=2))['code'] == error
    for src in (b'', b'module T\nreturn 256', b'module T\nlet y = x + 1', b'module T\n\xff',
                b'module T\nreturn 1\nassert x == 0', b'module T\nunknown thing'):
        path.write_bytes(src)
        begin, end = decode('syntax', cli(path, '--emit=elf', rc=2))['at']
        assert 0 <= begin <= end <= len(src)
    print('targets, usage, domains and malformed input checks passed')


if __name__ == '__main__':
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        src = root / 'sample.blade'
        measure(src)
        bindings(root)
        targets(src)
