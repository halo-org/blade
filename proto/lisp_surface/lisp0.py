#!/usr/bin/env python3
"""Lisp0 reference: lisp0.py PROGRAM.lisp [ARG ...]. Only #f is false."""

import operator as op
import re
import sys
from pathlib import Path


def read(tokens):
    token = tokens.pop()
    if token == '(':
        items = []
        while tokens[-1] != ')':
            items.append(read(tokens))
        tokens.pop()
        return items
    if token in (')', '"'):
        raise ValueError('unexpected ' + token)
    if token.startswith('"'):
        return bytearray(token[1:-1], 'ascii')
    if token in ('#t', '#f'):
        return token == '#t'
    return int(token) if token.lstrip('-').isdigit() else sys.intern(token)


def cons(a, b):
    return a, b


def quote(x):
    if type(x) is not list:
        return x
    result = None
    for element in reversed(x):
        result = cons(quote(element), result)
    return result


def at(obj, i, kind):
    if type(obj) is not kind or type(i) is not int or i < 0:
        raise TypeError('bad access')
    return obj[i]


def put(obj, i, value, kind):
    at(obj, i, kind)
    obj[i] = value
    return value


def write(path, data):
    output = Path(path.decode())
    output.write_bytes(data)
    output.chmod(0o755)


def equal(a, b):
    return a is b or (type(a) is type(b) is int and a == b)


def numeric(fn):
    def apply(a, b):
        if type(a) is not int or type(b) is not int:
            raise TypeError('expected integers')
        return fn(a, b)
    return apply


def size(n):
    if type(n) is not int or n < 0:
        raise ValueError('bad size')
    return n


def primitives(argv):
    return {
        '+': numeric(op.add), '-': numeric(op.sub), '*': numeric(op.mul),
        '/': numeric(op.floordiv), '%': numeric(op.mod), '<': numeric(op.lt),
        '=': equal,
        'eq?': equal,
        'null?': lambda x: x is None,
        'cons': cons,
        'car': lambda x: at(x, 0, tuple),
        'cdr': lambda x: at(x, 1, tuple),
        'vector': lambda n: [0] * size(n),
        'vector-ref': lambda x, i: at(x, i, list),
        'vector-set!': lambda x, i, v: put(x, i, v, list),
        'make-bytes': lambda n: bytearray(size(n)),
        'bytes-ref': lambda x, i: at(x, i, bytearray),
        'bytes-set!': lambda x, i, v: put(x, i, v, bytearray),
        'length': len,
        'read-file': lambda path: bytearray(Path(path.decode()).read_bytes()),
        'write-file': write,
        'argv': lambda i: bytearray(at(argv, i, list), 'utf8'),
        'print': lambda x: print(x.decode() if type(x) is bytearray else x),
    }


class Closure(tuple):
    __slots__ = ()


def run(source, argv):
    root = primitives(argv)

    def ev(x, scope):
        while type(x) is list:
            head, *args = x
            if head == 'if':
                test, yes, no = args
                x = no if ev(test, scope) is False else yes
            elif head == 'begin':
                for item in args[:-1]:
                    ev(item, scope)
                x = args[-1]
            elif head == 'define':
                name, value = args
                if type(name) is not str:
                    raise ValueError('expected name')
                root[name] = ev(value, scope)
                return root[name]
            elif head == 'lambda':
                params, body = args
                if type(params) is not list or any(type(p) is not str for p in params):
                    raise ValueError('expected parameter list')
                if len(set(params)) != len(params):
                    raise ValueError('duplicate parameter')
                return Closure((params, body, scope))
            elif head == 'quote':
                item, = args
                return quote(item)
            else:
                fn = ev(head, scope)
                values = [ev(arg, scope) for arg in args]
                if type(fn) is not Closure:
                    return fn(*values)
                params, x, parent = fn
                scope = parent | dict(zip(params, values, strict=True))
        if type(x) is str:
            return scope[x] if x in scope else root[x]
        return x

    tokens = re.findall(r';[^\n]*|"[^"]*"|[^\s();"]+|\S', source)[::-1]
    tokens = [t for t in tokens if not t.startswith(';')]
    while tokens:
        ev(read(tokens), {})


if __name__ == '__main__':
    try:
        run(Path(sys.argv[1]).read_text('ascii'), sys.argv[1:])
    except (IndexError, KeyError, OSError, TypeError, ValueError, ArithmeticError) as exc:
        sys.exit('lisp0: ' + str(exc))
