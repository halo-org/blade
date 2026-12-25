"""Host for boot.lisp: immutable pairs, symbols, integers and byte vectors."""

from pathlib import Path
import operator
import re


def read(text):
    """Read one tree. Lists are chains of pairs terminated by ()."""
    tokens = iter(re.findall(r'[^()\s]+|[()]', text))

    def tree(token):
        if token == '(':
            items = []
            for t in tokens:
                if t == ')':
                    tail = ()
                    for item in reversed(items):
                        tail = item, tail
                    return tail
                items.append(tree(t))
            raise ValueError('unclosed list')
        if token == ')':
            raise ValueError('unmatched )')
        if token.isdecimal():
            return int(token)
        if re.fullmatch('0x[0-9a-fA-F]+', token):
            return int(token, 16)
        return token

    form = tree(next(tokens))
    if next(tokens, None) is not None:
        raise ValueError('trailing tokens')
    return form


def walk(xs):
    while xs:
        yield xs[0]
        xs = xs[1]


def fail(message):
    raise ValueError(message)


def compile_boot(source):
    """Execute the boot compiler on a checked module, with fresh globals."""
    out = bytearray()
    prim = {
        'cons': lambda x, y: (x, y), 'car': operator.itemgetter(0),
        'cdr': operator.itemgetter(1), 'number': lambda x: int(type(x) is int),
        'pair': lambda x: int(type(x) is tuple and len(x) == 2),
        '=': operator.eq, '<': operator.lt, '+': operator.add, '-': operator.sub,
        '*': operator.mul, '/': operator.floordiv, '%': operator.mod,
        'bytes': bytearray, 'put': operator.setitem, 'read': lambda: read(source),
        'write': lambda buf, n: out.extend(buf[:n]), 'error': fail,
    }
    globals_ = {'nil': ()}
    functions = {}

    def body(forms, env):
        for form in walk(forms):
            value = evaluate(form, env)
        return value

    def evaluate(form, env):
        if isinstance(form, int):
            return form
        if isinstance(form, str):
            return env[form] if form in env else globals_[form]
        op, args = form
        if op == 'quote':
            return args[0]
        if op == 'def':
            name, params = args[0]
            functions[name] = list(walk(params)), args[1]
            return
        if op == 'set':
            globals_[args[0]] = evaluate(args[1][0], env)
            return
        if op == 'let':
            inner = env.copy()
            for name, value in walk(args[0]):
                inner[name] = evaluate(value[0], inner)
            return body(args[1], inner)
        if op == 'cond':
            for test, forms in walk(args):
                if evaluate(test, env):
                    return body(forms, env)
            return ()
        values = [evaluate(x, env) for x in walk(args)]
        if op in prim:
            return prim[op](*values)
        params, forms = functions[op]
        return body(forms, dict(zip(params, values, strict=True)))

    program = Path(__file__).with_name('boot.lisp').read_text()
    body(read('(' + re.sub(';[^\n]*', '', program) + ')'), {})
    return bytes(out)
