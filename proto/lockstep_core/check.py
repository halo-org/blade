"""Check the executable subset and project a module to proof-free Core.

This is not the Full proof checker: spec/proof trees are opaque here. They
cannot introduce runtime names, layout, implicit arguments or side effects.
Only two slots immediately before the function body may be erased.

Values: modular u64 words, booleans, writable byte slices and ordered,
acyclic aggregates. Arrays own zeroed frame storage. Refs and the Linux
capability are parameter-only. Calls are direct, monomorphic and acyclic.
The grammar is in core.ebnf. Boot codegen takes a checked tree, not an
arbitrary S-expression. The --elf path checks both projections bytewise.
"""

from pathlib import Path
import re
import sys

BINARY = {
    **{op: ('word', 'word', 'word') for op in '+ - * & >>'.split()},
    **{op: ('word', 'word', 'bool') for op in '== != < <= > >='.split()},
    **{op: ('bool', 'bool', 'bool') for op in ('and', 'or')},
    'at': ('bytes', 'word', 'word'), 'mmap': ('linux', 'word', 'bytes'),
    'read': ('linux', 'bytes', 'word'), 'write': ('linux', 'bytes', 'word'),
}
# Count each distinct list head in the grammar once, not each terminal.
CORE = set(BINARY) | set('''module struct enum ref array fn locals do return set put
                           if while field call view tag is payload len window'''.split())
GHOST = ('spec', 'proof')
RESERVED = CORE | set(GHOST) | set('''word bool bytes linux true false trait type simd
                                    impl forall generic vector'''.split())


class Invalid(ValueError):
    pass


def need(condition, message):
    if not condition:
        raise Invalid(message)


def parse(text):
    need(re.fullmatch(r'[ -~\t\r\n]*', text), 'non-ASCII input')
    stack = [[]]
    for token in re.findall(r'[^()\s]+|[()]', text):
        if token == '(':
            stack.append([])
        elif token == ')':
            need(len(stack) > 1, 'unmatched )')
            form = stack.pop()
            stack[-1].append(form)
        else:
            stack[-1].append(token)
    need(len(stack) == 1 and len(stack[0]) == 1, 'expected one balanced module')
    return stack[0][0]


def dump(tree):
    return '(' + ' '.join(map(dump, tree)) + ')' if isinstance(tree, list) else tree


def ident(name):
    need(isinstance(name, str) and re.fullmatch('[a-zA-Z_][a-zA-Z_0-9]*', name)
         and name not in RESERVED, f'invalid identifier: {name}')
    return name


def natural(x):
    need(isinstance(x, str) and re.fullmatch('0x[0-9a-fA-F]+|[0-9]+', x), 'expected nat')
    n = int(x, 16 if x.startswith('0x') else 10)
    need(n < 2**64, 'word overflow')
    return n


def head(form, minimum=1, maximum=None):
    need(isinstance(form, list) and len(form) >= minimum and isinstance(form[0], str)
         and (maximum is None or len(form) <= maximum), f'malformed form: {form}')
    return form[0]


class Check:
    def __init__(self):
        self.width = {'word': 8, 'bool': 8, 'bytes': 16}
        self.has_slice = {'bytes'}
        self.structs = {}
        self.enums = {}
        self.functions = {}
        self.erased = []
        self.used = set()

    def mark(self, form, minimum=1, maximum=None):
        kind = head(form, minimum, maximum)
        self.used.add(kind)
        return kind

    def data(self, t):
        need(isinstance(t, str) and t in self.width, f'unknown value type: {t}')
        return t

    def binding(self, item, mode):
        name = ident(head(item, 2, 2))
        t = item[1]
        if mode == 'param' and t == 'linux':
            return name, t
        if isinstance(t, list):
            kind = self.mark(t, 2, 2)
            if mode == 'param' and kind == 'ref':
                need(ident(t[1]) in self.structs, 'refs require a struct')
                return name, ('ref', t[1])
            if mode == 'local' and kind == 'array':
                n = natural(t[1])
                need(0 < n <= 65536, 'invalid byte array size')
                return name, ('array', n)
        return name, self.data(t)

    def declare(self, form):
        op = self.mark(form, 3)
        name = ident(form[1])
        need(name not in self.width, 'duplicate type')
        members = {}
        widths = []
        if op == 'enum':
            head(form[2], 1, 1)  # zero-initialized variant has no payload
        for member in form[2:]:
            if op == 'struct':
                key, t = self.binding(member, 'field')
            else:
                key = ident(head(member, 1, 2))
                t = self.data(member[1]) if len(member) == 2 else None
            need(key not in members, 'duplicate member')
            members[key] = t
            widths.append(self.width.get(t, 0))
            if t in self.has_slice:
                self.has_slice.add(name)
        if op == 'struct':
            self.structs[name] = members
            size = sum(widths)
        else:
            self.enums[name] = members
            size = 8 + max(widths)
        need(size <= 65536, 'aggregate too large')
        self.width[name] = size

    def place(self, x):
        if isinstance(x, str):
            need(x in self.env, f'unknown binding: {x}')
            return self.env[x]
        need(self.mark(x, 3, 3) == 'field', 'expected place')
        base = self.place(x[1])
        if isinstance(base, tuple) and base[0] == 'ref':
            base = base[1]
        members = self.structs.get(base, {})
        need(ident(x[2]) in members, 'unknown field')
        return members[x[2]]

    def expect(self, x, t):
        actual = self.expr(x)
        need(actual == t, f'{dump(x)}: expected {t}, got {actual}')

    def expr(self, x):
        if isinstance(x, str):
            if x in ('true', 'false'):
                return 'bool'
            if x and x[0].isdigit():
                natural(x)
                return 'word'
            t = self.place(x)
            need(not (isinstance(t, tuple) and t[0] == 'array'), 'use view for arrays')
            return t
        op = self.mark(x, 2)
        if op == 'field':
            return self.place(x)
        if op == 'call':
            name = ident(x[1])
            need(name in self.functions, 'only direct calls to prior functions')
            params, result = self.functions[name]
            need(len(x) == 2 + len(params), 'wrong argument count')
            for arg, t in zip(x[2:], params):
                self.expect(arg, t)
            return result
        if op in ('view', 'ref', 'len'):
            head(x, 2, 2)
            if op == 'len':
                self.expect(x[1], 'bytes')
                return 'word'
            t = self.place(x[1])
            if op == 'view':
                need(isinstance(t, tuple) and t[0] == 'array', 'view expects array')
                return 'bytes'
            need(t in self.structs, 'ref expects a record')
            return 'ref', t
        if op in ('tag', 'is', 'payload'):
            head(x, 3, 4 if op == 'tag' else 3)
            t = ident(x[1]) if op == 'tag' else self.place(x[1])
            members = self.enums.get(t, {})
            need(ident(x[2]) in members, 'unknown variant')
            payload = members[x[2]]
            if op == 'tag':
                need(len(x) == 3 + (payload is not None), 'wrong payload arity')
                if payload:
                    self.expect(x[3], payload)
                return t
            if op == 'is':
                return 'bool'
            need(payload is not None, 'variant has no payload')
            return payload
        if op == 'window':
            head(x, 4, 4)
            self.expect(x[1], 'bytes')
            self.expect(x[2], 'word')
            self.expect(x[3], 'word')
            return 'bytes'
        need(op in BINARY, f'unsupported expression: {op}')
        head(x, 3, 3)
        left, right, result = BINARY[op]
        self.expect(x[1], left)
        self.expect(x[2], right)
        return result

    def block(self, form):
        need(self.mark(form) == 'do', 'expected do block')
        for s in form[1:]:
            op = self.mark(s, 2)
            if op == 'return':
                head(s, 2, 2)
                self.expect(s[1], self.result)
            elif op == 'set':
                head(s, 3, 3)
                self.expect(s[2], self.data(self.place(s[1])))
            elif op == 'put':
                head(s, 4, 4)
                self.expect(s[1], 'bytes')
                self.expect(s[2], 'word')
                self.expect(s[3], 'word')
            elif op == 'if':
                head(s, 4, 4)
                self.expect(s[1], 'bool')
                self.block(s[2])
                self.block(s[3])
            elif op == 'while':
                head(s, 4, 4)
                self.expect(s[1], 'word')  # fuel evaluated once, before first test
                self.expect(s[2], 'bool')
                self.block(s[3])
            else:
                raise Invalid(f'unsupported statement: {op}')

    def function(self, form):
        need(self.mark(form, 6, 8) == 'fn', 'expected function')
        name = ident(form[1])
        need(name not in self.functions, 'duplicate function')
        self.env = {}
        self.result = self.data(form[3])
        need(isinstance(form[2], list), 'expected params')
        need(self.mark(form[4]) == 'locals', 'expected locals')
        params = []
        # Conservative escape check: if the frame owns arrays, neither its
        # result nor any writable caller record may contain a slice.
        arrays = False
        escapes = self.result in self.has_slice
        for mode, bindings in [('param', form[2]), ('local', form[4][1:])]:
            for item in bindings:
                key, t = self.binding(item, mode)
                need(key not in self.env, 'duplicate binding')
                self.env[key] = t
                if mode == 'param':
                    params.append(t)
                if isinstance(t, tuple):
                    arrays |= t[0] == 'array'
                    escapes |= t[0] == 'ref' and t[1] in self.has_slice
        need(not (arrays and escapes), 'possible stack slice escape')
        slots = iter(GHOST)
        for block in form[5:-1]:
            kind = head(block, 2)
            need(kind in slots, 'invalid ghost slot or order')
            need(all(isinstance(tree, list) for tree in block[1:]), 'expected trees')
            self.erased.append(kind)
        self.block(form[-1])
        need(len(form[-1]) > 1 and head(form[-1][-1]) == 'return', 'missing return')
        self.functions[name] = params, self.result
        return form[:5] + [form[-1]]

    def project(self, text):
        m = parse(text)
        need(self.mark(m, 3) == 'module', 'expected module')
        ident(m[1])
        out = m[:2]
        for decl in m[2:]:
            if not self.functions and head(decl) in ('struct', 'enum'):
                self.declare(decl)
                out.append(decl)
            else:
                out.append(self.function(decl))
        need(self.functions.get('main') == (['linux'], 'word'), 'bad main signature')
        return dump(out)


if __name__ == '__main__':
    emit = len(sys.argv) == 3 and sys.argv[1] == '--elf'
    if len(sys.argv) != 2 and not emit:
        sys.exit('usage: python3 check.py [--elf] MODULE.blade')
    text = Path(sys.argv[-1]).read_text()
    try:
        core = Check().project(text)
    except Invalid as exc:
        sys.exit(str(exc))
    if emit:
        from lisp import compile_boot
        binary = compile_boot(text)
        if binary != compile_boot(core):
            sys.exit('spec/proof erasure changed executable bytes')
        sys.stdout.buffer.write(binary)
    else:
        print(core)
