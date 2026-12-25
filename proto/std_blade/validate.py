"""Strict S1 subset validator and checked interpreter for these five modules.

Checks contracts on executions, not a proof checker for the 'by' hints.
Step = evaluated statement/expression node or loop test, including callees.
Stack = peak live bytes of parameter/local slots across nested calls.
Ghost expressions (including loop annotations) cost neither.
"""
import operator as op
from pathlib import Path
import re
import sys

from contracts import GHOST
from ctcheck import constant_time

ROOT = Path(__file__).parent
FILES = sorted(ROOT.glob('std_*.blade'))
MAX = 2**64 - 1
OPERATORS = {
    '+': op.add, '-': op.sub, '*': op.mul, '/': op.floordiv, '%': op.mod,
    '&': op.and_, '|': op.or_, '^': op.xor, '<<': op.lshift, '>>': op.rshift,
    '<': op.lt, '>': op.gt, '==': op.eq, '!=': op.ne, '<=': op.le, '>=': op.ge,
    'and': op.and_, 'or': op.or_, 'not': op.not_, 'len': len, 'u64': int, 'u8': int,
}


def check(cond, reason):
    if not cond:
        raise ValueError(reason)


def parse(src):
    stack = [[]]
    for word in re.findall(r'[()]|[^() \t\r\n]+', src):
        if word == '(':
            stack.append([])
        elif word == ')':
            check(len(stack) > 1 and stack[-1] and isinstance(stack[-1][0], str), 'bad close')
            node = stack.pop()
            stack[-1].append(node)
        elif re.fullmatch('0|[1-9][0-9]*|0x[0-9a-fA-F]+', word):
            stack[-1].append(int(word, 0))
        else:
            check(word in OPERATORS or word == 'set!' or re.fullmatch(
                r'(?!nil$)[A-Za-z_][A-Za-z_0-9]*([.-][A-Za-z_0-9]+)*', word), word)
            stack[-1].append(word)
    check(len(stack) == 1 and len(stack[0]) == 1, 'unbalanced module')
    return stack[0][0]


def render(node):
    return '(' + ' '.join(map(render, node)) + ')' if isinstance(node, list) else str(node)


class Program:
    def __init__(self):
        self.functions = {}
        self.variants = {}
        self.peak = {}
        self.audit = []
        for path in FILES:
            module, name, exports, imports, *decls = parse(path.read_text('ascii'))
            check((module, name, exports[0], imports) == ('module', path.stem, 'export', ['import']), name)
            check(set(exports[1:]) <= {d[1] for d in decls}, name)
            self.audit.append(f'(module {name} {render(exports)} (import)')
            for decl in decls:
                if decl[0] == 'enum':
                    check(decl[2] == 'u8', decl)
                    for tag, _, *payload in decl[3:]:
                        self.variants[tag] = (decl[1], payload)
                    self.audit.append('  ' + render(decl))
                    continue
                fn, key, params, ret, ct, uses, bounds, spec, proof, body = decl
                check(fn == 'fn' and key not in self.functions, key)
                check([e[0] for e in decl[4:]] == ['meta','uses','bounds','spec','proof','body'], key)
                check(params[0] == 'params' and [e[0] for e in spec[1:]] == ['requires','ensures'], key)
                check(all(len(e) > 1 for e in spec[1:]), spec)
                check(len(proof) > 1 and all(t[0] in ('by', 'decreases') and len(t) == 2 for t in proof[1:]), proof)
                check(ct == ['meta','ct','true' if name in ('std_ct','std_sha256') else 'false'], key)
                check([t[0] for t in bounds[1:]] == ['stack','heap','steps'] and bounds[2][1] == 0, bounds)
                check(uses[1:] == [['write' if ty[0] == 'mut-slice' else 'read', arg]
                                   for arg, ty in params[1:] if isinstance(ty, list)], uses)
                self.functions[key] = decl
                self.peak[key] = (0, 0)
                self.audit.extend(['  (fn ' + key + ' ' + render(params) + ' ' + ret,
                                   '    ' + ' '.join(map(render, (ct, uses, bounds))),
                                   '    (spec ' + render(spec[1]),
                                   '          ' + render(spec[2]) + '))'])
            self.audit[-1] += ')'
            for export in exports[1:]:
                if export in self.functions and self.functions[export][4][-1] == 'true':
                    constant_time(self.functions, export)

    def run(self, name, *args, trace=None):
        return Frame(self, name, args, trace).run()


class Returned(Exception):
    pass


def valid(ty, value):
    if isinstance(ty, list):
        return isinstance(value, list) and all(valid(ty[1], x) for x in value)
    if ty == 'bool':
        return type(value) is bool
    if ty == 'unit':
        return value is None
    return type(value) is int and 0 <= value <= {'u8':255, 'u64':MAX}[ty]


class Frame:
    def __init__(self, prog, name, args, trace):
        self.prog, self.name, self.trace = prog, name, trace
        _, _, params, self.ret, _, _, bounds, self.spec, _, self.code = prog.functions[name]
        self.max_stack, _, self.max_steps = (b[1] for b in bounds[1:])
        self.steps = self.live = self.peak = 0
        self.env = {'true':True, 'false':False, 'unit':None}
        self.old, self.mutable, self.width = {}, set(), {}
        for (arg, ty), v in zip(params[1:], args, strict=True):
            check(valid(ty, v), (arg, ty))
            self.bind(arg, v, 16 if isinstance(ty, list) else 8)
            self.old[arg] = v.copy() if isinstance(v, list) else v
            if isinstance(ty, list) and ty[0] == 'mut-slice':
                self.width[arg] = ty[1]

    def bind(self, key, val, size=8):
        self.live += size
        self.peak = max(self.peak, self.live)
        self.env[key] = val

    def call(self, name, args):
        child = Frame(self.prog, name, args, self.trace)
        if name == self.name:
            proof = self.prog.functions[name][-2]
            measure = next(t[1] for t in proof[1:] if t[0] == 'decreases')
            check(child.expr(measure, True) * 2 < self.expr(measure, True), 'non-shrinking recursion')
        result = child.run()
        self.steps += child.steps
        self.peak = max(self.peak, self.live + child.peak)
        return result

    def expr(self, e, ghost=False):
        if not ghost:
            self.steps += 1
        if type(e) is int:
            check(e <= MAX, e)
            return e
        if isinstance(e, str):
            return self.env[e]
        name = e[0]
        if name == 'old' and ghost:
            return self.old[e[1]]
        args = [self.expr(a, ghost) for a in e[1:]]
        if name == 'at':
            seq, i = args
            check(0 <= i < len(seq) and seq[i] is not None, e)
            if self.trace is not None and not ghost:
                self.trace.append(('load', e[1], i))
            return seq[i]
        if name in OPERATORS:
            if name in ('<<', '>>'):
                check(0 <= args[1] < 64, e)
            val = OPERATORS[name](*args)
            check(0 <= val <= (255 if name == 'u8' else MAX), e)
            return val
        if ghost:
            return GHOST[name](*args)
        if name in self.prog.variants:
            return (name, *args)
        return self.call(name, args)

    def verify(self, group):
        for predicate in group[1:]:
            if self.expr(predicate, True) is not True:
                raise ValueError(f'{self.name} {group[0]}: {render(predicate)}')

    def loop(self, stmt):
        rank = None
        if stmt[0] == 'for':
            _, index, start, stop, inv, body = stmt
            lo, hi = self.expr(start), self.expr(stop)
            self.bind(index, lo)
        else:
            _, test, inv, decreases, body = stmt
        check(inv[0] == 'invariant', stmt)
        while True:
            self.steps += 1
            check(self.steps <= self.max_steps, self.name)
            self.verify(inv)
            if stmt[0] == 'for':
                more = self.env[index] < hi
            else:
                value = self.expr(decreases[1], True)
                check(decreases[0] == 'decreases' and (rank is None or value < rank), decreases)
                rank, more = value, self.expr(test)
            if self.trace is not None:
                self.trace.append(('loop', more))
            if not more:
                break
            self.body(body)
            if stmt[0] == 'for':
                self.env[index] += 1
        if stmt[0] == 'for':
            self.live -= 8

    def body(self, body):
        check(body[0] == 'body', body)
        save = self.live
        for s in body[1:]:
            self.steps += 1
            code, arg = s[:2]
            if code == 'let':
                self.bind(arg, self.expr(s[2]))
            elif code == 'var':
                ty = s[2]
                if isinstance(ty, list):
                    check(ty[0] == 'array', ty)
                    self.width[arg] = ty[1]
                    self.bind(arg, [None]*ty[2], ty[2]*(8 if ty[1] == 'u64' else 1))
                else:
                    self.mutable.add(arg)
                    val = self.expr(s[3])
                    check(valid(ty, val), ty)
                    self.bind(arg, val)
            elif code == 'set!':
                check(arg in self.mutable, s)
                self.env[arg] = self.expr(s[2])
            elif code == 'put':
                buf, i, val = map(self.expr, s[1:])
                check(0 <= i < len(buf) and valid(self.width[arg], val), s)
                buf[i] = val
                if self.trace is not None:
                    self.trace.append(('store', arg, i))
            elif code in ('if', 'when'):
                test = self.expr(arg)
                if self.trace is not None:
                    self.trace.append(('branch', test))
                if test or code == 'if':
                    self.body(s[2] if test else s[3])
            elif code in ('for', 'while'):
                self.loop(s)
            elif code == 'call':
                self.call(arg, [self.expr(x) for x in s[2:]])
            else:
                check(code == 'return' and len(s) == 2, s)
                raise Returned(self.expr(arg))
        self.live = save

    def run(self):
        self.verify(self.spec[1])
        try:
            self.body(self.code)
        except Returned as done:
            result = done.args[0]
        else:
            raise ValueError(f'{self.name} did not return')
        if isinstance(result, tuple):
            tag, fields = self.prog.variants[result[0]]
            check(tag == self.ret and all(valid(t, v) for t, v in zip(fields, result[1:], strict=True)), tag)
        else:
            check(valid(self.ret, result), self.ret)
        self.env['result'] = result
        self.verify(self.spec[2])
        check(self.steps <= self.max_steps and self.peak <= self.max_stack,
              (self.name, self.steps, self.peak))
        if self.trace is not None:
            self.trace.append((self.name, self.steps))
        a, b = self.prog.peak[self.name]
        self.prog.peak[self.name] = max(self.steps, a), max(self.peak, b)
        return result


if __name__ == '__main__':
    program = Program()
    if sys.argv[1:] == ['--audit']:
        print('\n'.join(program.audit))
    else:
        from oracles import test
        total = test(program)
        print('total_blade_loc', sum(len(f.read_text().splitlines()) for f in FILES))
        print('spec_audit_lines', len(program.audit))
        print('modules_written', len(FILES))
        print('oracle_tests_passed', total)
