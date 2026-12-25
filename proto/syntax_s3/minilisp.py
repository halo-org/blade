"""Test host for the named-function, tail-recursive subset of Lisp0."""
import operator
from pathlib import Path
import re


def read(tokens):
    expr = next(tokens)
    if expr != '(':
        return int(expr) if expr.isdigit() else expr
    items = []
    while (arg := read(tokens)) != ')':
        items.append(arg)
    return items


def run(program, *argv):
    env = {'+': operator.add, '-': operator.sub, '*': operator.mul,
           '<': operator.lt, '=': operator.eq, 'cons': lambda a, b: (a, b),
           'car': operator.itemgetter(0), 'cdr': operator.itemgetter(1),
           'null?': lambda x: x == [], 'length': len,
           'bytes-ref': operator.getitem, 'argv': (program, *argv).__getitem__,
           'read-file': Path.read_bytes, 'print': lambda x: x}

    def evaluate(x, args):
        while isinstance(x, list):
            op = x[0]
            if op == 'if':
                x = x[2] if evaluate(x[1], args) else x[3]
            elif op == 'lambda':
                return x[1:]
            elif op == 'quote':
                return x[1]
            elif op == 'define':
                env[x[1]] = evaluate(x[2], args)
                return
            else:
                fn = env[op]
                values = [evaluate(a, args) for a in x[1:]]
                if callable(fn):
                    return fn(*values)
                params, x = fn
                args = dict(zip(params, values, strict=True))
        if isinstance(x, int):
            return x
        return args[x] if x in args else env[x]

    tokens = iter(re.findall(r'[^\s()]+|[()]', program.read_text()) + ['eof'])
    while (expr := read(tokens)) != 'eof':
        result = evaluate(expr, {})
    return result
