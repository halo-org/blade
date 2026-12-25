"""Exhaustive verifier for a straight-line, single-assignment u8 IR."""
from dataclasses import dataclass, field
from itertools import product
from math import prod
import operator
import re

from protocol import Reject


COMPARE = {'<': operator.lt, '<=': operator.le, '>': operator.gt,
           '>=': operator.ge, '==': operator.eq, '!=': operator.ne}
ARITH = {'+': operator.add, '-': operator.sub, '*': operator.mul,
         '/': operator.floordiv, '%': operator.mod, '<<': operator.lshift,
         '>>': operator.rshift}
EFFECTS = {'read', 'write', 'alloc', 'io'}
AXIOM = re.compile(r'(hw|isa|mmio|ffi)\.[A-Za-z_][A-Za-z_0-9.]*')


@dataclass
class Module:
    name: str = ''
    imports: set = field(default_factory=set)
    trust: set = field(default_factory=set)
    effects: set = field(default_factory=set)
    args: dict = field(default_factory=dict)
    entry: tuple | None = None
    requires: list = field(default_factory=list)
    ops: list = field(default_factory=list)

    def signature(self):
        return {'args': [[k, *v] for k, v in self.args.items()], 'ret': 'u8',
                'pre': [''.join(r) for r in self.requires],
                'post': [''.join(op.args) for op in self.ops if op.kind == 'ensure']}

    def bounds(self):
        return {'steps': len(self.ops), 'u8': len(self.args) + sum(
            op.kind in ('let', 'return') for op in self.ops),
            'cases': prod(hi-lo+1 for lo, hi in self.args.values())}


@dataclass(frozen=True)
class Op:
    kind: str
    dest: str
    args: tuple
    at: tuple


def literal(s):
    return bool(re.fullmatch('0|[1-9][0-9]{0,2}', s)) and int(s) < 256


def parse(raw):
    m = Module()
    names = set()
    prefix = True
    for line in re.finditer(rb'[^\r\n]+', raw):
        tokens = list(re.finditer(rb'[^ \t]+', line.group()))
        if not tokens:
            continue
        start = line.start()
        at = (start + tokens[0].start(), start + tokens[-1].end())
        try:
            kind, *args = [t.group().decode() for t in tokens]
        except UnicodeDecodeError:
            raise Reject('utf8', at) from None
        if not m.name:
            if kind != 'module' or len(args) != 1 or not args[0].isidentifier():
                raise Reject('module', at)
            m.name = args[0]
            continue
        if prefix and kind in ('import', 'axiom', 'effect') and len(args) == 1:
            name = args[0]
            choices = {'import': (m.imports, name.isidentifier() and name != m.name),
                       'axiom': (m.trust, AXIOM.fullmatch(name)),
                       'effect': (m.effects, name in EFFECTS)}
            dest, valid = choices[kind]
            if not valid or name in dest:
                raise Reject(kind, at)
            dest.add(name)
            continue
        if prefix and kind == 'arg' and len(args) == 3:
            name, lo, hi = args
            if (not name.isidentifier() or name in names or name == 'result'
                    or not literal(lo) or not literal(hi) or int(lo) > int(hi)):
                raise Reject('arg', at)
            m.args[name] = int(lo), int(hi)
            names.add(name)
            continue
        prefix = False
        if kind == 'entry' and not m.ops and m.entry is None:
            if len(args) != len(m.args) or not all(map(literal, args)):
                raise Reject('entry', at)
            m.entry = tuple(map(int, args))
            continue
        if ('result' in names) != (kind == 'ensure'):
            raise Reject('order', at)
        dest = ''
        if kind == 'return' and len(args) == 1:
            dest = 'result'
        elif kind == 'let' and len(args) == 5 and args[1] == '=' and args[3] in ARITH:
            dest, _, *args = args
            if not dest.isidentifier() or dest in names or dest == 'result':
                raise Reject('binding', at)
        elif kind == 'index' and len(args) == 2:
            args.insert(1, '<')
        elif not (kind in ('require', 'assert', 'ensure') and len(args) == 3
                  and args[1] in COMPARE and (kind != 'require' or not m.ops)):
            raise Reject('syntax', at)
        scope = set(m.args) | {'result'} if kind == 'ensure' else names
        if any(a not in scope and not literal(a) for a in args[::2]):
            raise Reject('operand', at)
        if dest:
            names.add(dest)
        if kind == 'require':
            m.requires.append(tuple(args))
            continue
        first = {'let': 3}.get(kind, 1)
        m.ops.append(Op(kind, dest, tuple(args), (start + tokens[first].start(), at[1])))
    if 'result' not in names:
        raise Reject('return', (len(raw), len(raw)))
    if m.bounds()['cases'] > 65536:
        raise Reject('domain')
    return m


def value(env, x):
    return env[x] if x in env else int(x)


def check(op, env):
    if op.kind == 'return':
        env['result'] = value(env, op.args[0])
        return
    a, sym, b = op.args
    x, y = value(env, a), value(env, b)
    if sym in COMPARE:
        if not COMPARE[sym](x, y):
            return op.kind, f'{a}{sym}{b}', f'{x}{sym}{y}'
        return
    if sym in ('/', '%') and not y:
        return 'div0' if sym == '/' else 'mod0', b+'!=0', '0!=0'
    if sym in ('<<', '>>') and y >= 8:
        return 'shift', b+'<8', f'{y}<8'
    z = ARITH[sym](x, y)
    if z < 0:
        return 'underflow', f'{a}>={b}', f'{x}>={y}'
    if z > 255:
        return 'overflow', f'{a}{sym}{b}<=255', f'{z}<=255'
    env[op.dest] = z


def verify(m):
    """First witness in unsigned lexicographic argument order, then IR order."""
    rows = []
    ranges = [range(lo, hi+1) for lo, hi in m.args.values()]
    for args in product(*ranges):
        env = dict(zip(m.args, args))
        if not all(COMPARE[s](value(env, a), value(env, b)) for a, s, b in m.requires):
            continue
        for i, op in enumerate(m.ops):
            failed = check(op, env)
            if failed:
                code, vc, missing = failed
                diag = {'m': m.name, 'code': code, 'at': op.at, 'vc': vc,
                        'in': dict(zip(m.args, args)), 'need': [missing]}
                given = [f'{lo}<={k}<={hi}' for k, (lo, hi) in m.args.items()]
                given.extend(''.join(r) for r in m.requires)
                for prev in m.ops[:i]:
                    lhs = prev.dest+'=' if prev.dest else ''
                    given.append(lhs + ''.join(prev.args))
                return diag, given, None
        rows.append([*args, env['result']])
    if not rows:
        raise Reject('empty-domain')
    return None, None, rows
