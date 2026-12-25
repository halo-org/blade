"""Verifier for a straight-line Blade core IR with lexical scopes (see core.ebnf)."""

from dataclasses import dataclass, field
import re
import sys


class Reject(Exception):
    pass


def require(test, reason):
    if not test:
        raise Reject(reason)


IDENT = re.compile(r'[A-Za-z][A-Za-z_0-9]*')
NUMBER = re.compile(r'-?[0-9]{1,20}')
ARRAY = re.compile(r'\[([0-9]*)\](.+)')


def ident(s):
    require(IDENT.fullmatch(s), 'identifier')
    return s


def number(s):
    require(NUMBER.fullmatch(s), 'number')
    return int(s)


MAX = (1 << 64) - 1


@dataclass(frozen=True, slots=True)
class Type:
    name: str
    size: int
    align: int
    # Inclusive bounds on an integer value or sequence length.
    lo: int = 0
    hi: int = 0
    elem: 'Type | None' = None

    def accepts(self, other):
        return (self.name == other.name and self.elem == other.elem
                and self.lo <= other.lo <= other.hi <= self.hi)

    def narrow(self, lo, hi):
        require(self.lo <= lo <= hi <= self.hi, 'range')
        return Type(self.name, self.size, self.align, lo, hi, self.elem)

    @property
    def scalar(self):
        return self.name in SCALARS


INTS = {}
for width in (8, 16, 32, 64):
    for sign in ('i', 'u'):
        key = sign + str(width)
        top = 1 << (width - (sign == 'i'))
        INTS[key] = Type(key, width // 8, width // 8, -top if sign == 'i' else 0, top - 1)
SCALARS = dict(INTS, bool=Type('bool', 1, 1, 0, 1), v128=Type('v128', 16, 16),
               v256=Type('v256', 32, 32))
UNIT = Type('unit', 0, 1)
ALLOC = Type('Alloc', 8, 8)


def quotient(x, y):
    # Truncate toward zero, without a lossy float conversion.
    q = abs(x) // abs(y)
    return -q if (x < 0) != (y < 0) else q


OPS = {'add', 'sub', 'mul', 'div', 'rem', 'shl', 'shr', 'xor', 'lt'}


def arithmetic(op, a, b):
    require(a.scalar and a.name == b.name, 'operand-type')
    if op == 'xor':
        return SCALARS[a.name]
    require(a.name in INTS, 'integer')
    base = INTS[a.name]
    if op == 'lt':
        return SCALARS['bool']
    if op in ('div', 'rem'):
        require(not (b.lo <= 0 <= b.hi), 'division-by-zero')
        require(not (base.lo < 0 and a.lo == base.lo and b.lo <= -1 <= b.hi), 'overflow')
    if op in ('shl', 'shr'):
        require(0 <= b.lo and b.hi < 8 * base.size, 'shift-width')
        require(op == 'shr' or a.lo >= 0, 'negative-shift-input')
    if op == 'rem':
        limit = max(abs(b.lo), abs(b.hi)) - 1
        return base.narrow(max(-limit, min(0, a.lo)), min(limit, max(0, a.hi)))
    # The divisor has a fixed sign. Each operation is monotone on each
    # axis for a fixed value of the other, so extrema occur at corners.
    f = {'add': int.__add__, 'sub': int.__sub__, 'mul': int.__mul__,
         'div': quotient, 'shl': int.__lshift__, 'shr': int.__rshift__}[op]
    values = [f(x, y) for x in (a.lo, a.hi) for y in (b.lo, b.hi)]
    lo, hi = min(values), max(values)
    require(base.lo <= lo and hi <= base.hi, 'overflow')
    return base.narrow(lo, hi)


@dataclass(frozen=True, slots=True)
class Contract:
    params: tuple
    result: Type
    work: int


@dataclass(slots=True)
class Interface:
    # Only nominal layout contracts and checked signatures cross the seal.
    types: dict = field(default_factory=dict)
    functions: dict = field(default_factory=dict)


@dataclass(slots=True)
class Binding:
    ty: Type
    mode: str = 'own'
    parent: str = ''
    loans: set = field(default_factory=set)
    live: bool = True
    active: str = ''       # Proven active member of a union.
    allocator: str = ''    # Provenance of Option<buffer> and live buffer.


@dataclass(slots=True)
class Scope:
    kind: str
    names: list = field(default_factory=list)
    guard: tuple = ()


class Checker:
    def __init__(self):
        self.modules = set()
        self.module = None
        self.exports = Interface()
        self.scopes = []
        self.checked = 0

    def type(self, text):
        if text in SCALARS:
            return SCALARS[text]
        array = ARRAY.fullmatch(text)
        if array:
            count, item = array.groups()
            require(not item.startswith('['), 'nested-array')
            elem = self.type(item)
            require(elem.size > 0, 'element-size')
            if not count:
                return Type('slice', 16, 8, 0, MAX // elem.size, elem)
            n = number(count)
            require(n * elem.size <= MAX, 'layout-overflow')
            return Type('array', n * elem.size, elem.align, n, n, elem)
        name, sep, bounds = text.partition(':')
        if sep:
            lo, _, hi = bounds.partition('..')
            require(name in INTS, 'integer')
            return INTS[name].narrow(number(lo), number(hi))
        key = name if '.' in name else self.module + '.' + name
        ty = self.local.types.get(key) or self.exports.types.get(key)
        require(ty, 'unknown-type')
        return ty

    def layout(self, kind, args, public):
        require(len(args) >= 3, 'layout-syntax')
        name = ident(args[0])
        key = self.module + '.' + name
        require(name not in (*SCALARS, 'unit', 'Alloc') and key not in self.local.types, 'type-name')
        members = {}
        if kind == 'enum':
            rep = INTS.get(args[1])
            require(rep, 'enum-representation')
            for case in args[2:]:
                label, _, tag = case.partition('=')
                n = number(tag)
                require(rep.lo <= n <= rep.hi, 'range')
                require(label not in members and n not in members.values(), 'duplicate-case')
                members[ident(label)] = n
            size, align = rep.size, rep.align
        else:
            size, align = map(number, args[1:3])
            require(0 < size <= MAX and align > 0 and not (align & (align - 1))
                    and size % align == 0, 'layout-alignment')
            end = 0
            for part in args[3:]:
                label, _, text = part.partition(':')
                desc, _, offset = text.partition('@')
                at = number(offset)
                if label == '_':
                    require(kind == 'struct', 'union-padding')
                    n = number(desc)
                    item = Type('padding', n, 1)
                else:
                    item = self.type(desc)
                    require(item.name != 'slice', 'stored-borrow')
                    require(label not in members, 'duplicate-member')
                    members[ident(label)] = (item, at)
                require(item.size > 0 and item.align <= align and at % item.align == 0, 'field-alignment')
                if kind == 'struct':
                    # Every byte must be declared, including tail padding.
                    require(at == end, 'gap-or-overlap')
                    end += item.size
                else:
                    require(at == 0 and item.size == size, 'union-coverage')
                    end = size
            require(members and end == size, 'layout-coverage')
        ty = self.local.types[key] = Type(key, size, align)
        self.members[key] = (kind, members)
        if public:
            self.exports.types[key] = ty

    def start(self, args, public):
        require(len(args) == 3, 'function-syntax')
        self.fn = self.module + '.' + ident(args[0])
        require(self.fn not in self.local.functions, 'duplicate-function')
        self.result = UNIT if args[1] == 'unit' else self.type(args[1])
        require(self.result.name != 'slice', 'escape')
        self.budget = number(args[2])
        require(0 <= self.budget <= MAX, 'work-bound')
        self.public = public
        self.params = []
        self.env = {}
        self.spent = 0
        self.scopes.append(Scope('fn'))

    def bind(self, name, ty, mode='own', **kw):
        require(ident(name) not in self.env, 'duplicate-binding')
        self.env[name] = Binding(ty, mode, **kw)
        self.scopes[-1].names.append(name)

    def close(self):
        for name in reversed(self.scopes.pop().names):
            b = self.env.pop(name)
            require(not b.live or b.mode != 'option', 'unchecked-oom')
            require(not b.live or b.mode != 'buffer', 'leak')
            if b.parent:
                self.env[b.parent].loans.remove(name)

    def lookup(self, name, write=False):
        b = self.env.get(name)
        require(b, 'out-of-scope')
        require(b.live, 'use-after-move')
        # Reborrows form a tree: a writer needs the only active path.
        if write:
            require(b.mode not in ('&', 'view'), 'read-only')
            require(not b.loans, 'borrowed')
            require(not any(s.guard and name == s.guard[0] for s in self.scopes), 'guarded-index')
        elif b.loans:
            # An exclusive child is necessarily the only child.
            require(self.env[next(iter(b.loans))].mode != '&mut', 'exclusive')
        return b

    def value(self, name):
        b = self.lookup(name)
        require(b.mode == 'own', 'not-value')
        return b

    def consume(self, name):
        b = self.lookup(name, write=True)
        for scope in reversed(self.scopes):
            if name in scope.names:
                break
            # No implicit join of different availability states.
            require(scope.kind == 'scope', 'conditional-move')
        b.live = False
        return b

    def supply(self, name, ty):
        b = self.value(name)
        require(ty.accepts(b.ty), 'type-mismatch')
        if not ty.scalar:
            self.consume(name)

    def sequence(self, name, write=False):
        b = self.lookup(name, write)
        require(b.mode not in ('option', 'null') and b.ty.name in ('slice', 'array', 'buffer'),
                'not-sequence')
        return b.ty

    def loan(self, name, source, mode, ty=None):
        b = self.lookup(source, write=mode == '&mut')
        require(b.mode in ('own', '&', '&mut', 'view', 'buffer'), 'not-borrowable')
        self.bind(name, ty or b.ty, mode, parent=source)
        b.loans.add(name)

    def call(self, out, fn, values):
        key = fn if '.' in fn else self.module + '.' + fn
        c = self.local.functions.get(key) or self.exports.functions.get(key)
        require(c, 'unknown-function')
        require(len(values) == len(c.params), 'arity')
        caps = set()
        for name, ty in zip(values, c.params):
            if ty == ALLOC:
                require(self.lookup(name).mode == 'cap' and name not in caps, 'allocator')
                caps.add(name)
            elif ty.name == 'slice':
                require(ty.accepts(self.sequence(name)), 'type-mismatch')
            else:
                self.supply(name, ty)
        self.spent += c.work
        if c.result == UNIT:
            require(out == '_', 'unit')
        else:
            self.bind(out, c.result)

    def finish(self, values):
        require(len(self.scopes) == 1, 'open-scope')
        require(len(values) == int(self.result != UNIT), 'return-arity')
        if values:
            self.supply(values[0], self.result)
        self.close()
        require(self.spent <= self.budget, 'work-bound')
        contract = self.local.functions[self.fn] = Contract(tuple(self.params), self.result, self.budget)
        if self.public:
            for ty in (*self.params, self.result):
                root = ty.elem or ty
                require('.' not in root.name or root.name in self.exports.types, 'private-interface')
            self.exports.functions[self.fn] = contract
        self.checked += 1

    def instruction(self, parts):
        # Work counts core instructions plus declared callee bounds. Counting
        # both arms of a match is conservative and independent of OOM.
        if parts[0] != 'arg':
            self.spent += 1
        match parts:
            case ['arg', x, text]:
                require(not self.spent, 'late-parameter')
                ty = ALLOC if text == 'Alloc' else self.type(text)
                mode = 'cap' if ty == ALLOC else 'view' if ty.name == 'slice' else 'own'
                self.bind(x, ty, mode)
                self.params.append(ty)
            case ['ret', *args]:
                self.finish(args)
            case ['call', out, fn, *args]:
                self.call(out, fn, args)
            case ['const', x, text, value]:
                ty, n = self.type(text), number(value)
                require(ty.name in INTS or ty.name == 'bool', 'literal-type')
                self.bind(x, ty.narrow(n, n))
            case [op, out, x, y] if op in OPS:
                self.bind(out, arithmetic(op, self.value(x).ty, self.value(y).ty))
            case ['prove', x, text]:
                require(self.type(text).accepts(self.value(x).ty), 'unproved')
            case ['scope']:
                self.scopes.append(Scope('scope'))
            case ['if_lt', i, seq]:
                index = self.value(i).ty
                self.sequence(seq)
                require(index.name in INTS and index.lo >= 0, 'index')
                self.scopes.append(Scope('guard', guard=(i, seq)))
            case ['end']:
                require(self.scopes[-1].kind not in ('fn', 'success'), 'missing-arm-or-ret')
                self.close()
            case ['move' | 'copy' as op, out, x]:
                b = self.value(x)
                if op == 'move':
                    self.consume(x)
                else:
                    require(b.ty.scalar, 'affine-copy')
                self.bind(out, b.ty, active=b.active)
            case ['drop', x]:
                self.value(x)
                self.consume(x)
            case ['&' | '&mut' as mode, out, x]:
                self.loan(out, x, mode)
            case ['null', out, text]:
                self.bind(out, self.type(text), 'null')
            case ['deref', out, ref]:
                b = self.lookup(ref)
                require(b.mode != 'null', 'null-deref')
                require(b.mode in ('&', '&mut') and b.ty.scalar, 'not-scalar-reference')
                self.bind(out, b.ty)
            case ['set', x, value]:
                b = self.lookup(x, write=True)
                require(b.mode in ('own', '&mut') and b.ty.scalar, 'not-cell')
                # Assignments preserve the binding's interval invariant.
                self.supply(value, b.ty)
            case ['slice', out, seq, offset, count]:
                ty = self.sequence(seq)
                start, n = self.value(offset).ty, self.value(count).ty
                require(start.name == n.name == 'u64', 'slice-index')
                require(start.hi + n.hi <= ty.lo, 'slice-bounds')
                self.loan(out, seq, 'view', Type('slice', 16, 8, n.lo, n.hi, ty.elem))
            case ['len', out, seq]:
                ty = self.sequence(seq)
                self.bind(out, INTS['u64'].narrow(ty.lo, ty.hi))
            case ['at' | 'put' as op, x, y, z]:
                seq, i = (y, z) if op == 'at' else (x, y)
                ty = self.sequence(seq, write=op == 'put')
                index = self.value(i).ty
                require(index.name in INTS and index.lo >= 0, 'index')
                require(index.hi < ty.lo or any(s.guard == (i, seq) for s in self.scopes), 'bounds')
                require(ty.elem.scalar, 'affine-copy')
                if op == 'at':
                    self.bind(x, ty.elem)
                else:
                    self.supply(z, ty.elem)
            case ['case', out, name, label]:
                ty = self.type(name)
                kind, fields = self.members.get(ty.name, (None, {}))
                require(kind == 'enum' and label in fields, 'enum-case')
                self.bind(out, ty)
            case ['pack', out, name, label, x]:
                ty = self.type(name)
                kind, fields = self.members.get(ty.name, (None, {}))
                require(kind == 'union' and label in fields, 'union-member')
                self.supply(x, fields[label][0])
                self.bind(out, ty, active=label)
            case ['field', out, x, label]:
                b = self.value(x)
                require(b.ty.name in self.members, 'opaque')
                kind, fields = self.members[b.ty.name]
                require(kind != 'enum' and label in fields, 'field')
                require(kind != 'union' or b.active == label, 'inactive-member')
                ty = fields[label][0]
                require(ty.scalar, 'affine-copy')
                self.bind(out, ty)
            case ['alloc', out, cap, text, count]:
                require(self.lookup(cap).mode == 'cap', 'allocator')
                elem, n = self.type(text), self.value(count).ty
                require(n.name == 'u64', 'allocation-count')
                # Allocation returns zero-initialized elements or None (also
                # on checked size overflow); invalid zero bit patterns fail.
                require(elem.scalar and elem.lo <= 0 <= elem.hi, 'zero-init')
                upper = min(n.hi, MAX // elem.size)
                require(n.lo <= upper, 'allocation-overflow')
                ty = Type('buffer', 16, 8, n.lo, upper, elem)
                self.bind(out, ty, 'option', allocator=cap)
            case ['match', option, buf]:
                b = self.lookup(option)
                require(b.mode == 'option', 'not-option')
                self.consume(option)
                self.scopes.append(Scope('success'))
                self.bind(buf, b.ty, 'buffer', allocator=b.allocator)
            case ['oom']:
                require(self.scopes[-1].kind == 'success', 'unexpected-oom')
                self.close()
                self.scopes.append(Scope('failure'))
            case ['free', cap, x]:
                b = self.lookup(x)
                require(b.mode == 'buffer' and b.allocator == cap, 'wrong-allocator')
                self.consume(x)
            case _:
                raise Reject('instruction-syntax')

    def line(self, parts):
        if self.scopes:
            self.instruction(parts)
        elif parts[0] == 'module':
            require(len(parts) == 2, 'module-syntax')
            name = ident(parts[1])
            require(name not in self.modules, 'duplicate-module')
            self.modules.add(name)
            self.module = name
            self.local = Interface()
            self.members = {}
        else:
            require(self.module, 'missing-module')
            public = parts[0] == 'pub'
            require(len(parts) > int(public), 'declaration-syntax')
            kind, *args = parts[int(public):]
            if kind == 'fn':
                self.start(args, public)
            else:
                require(kind in ('enum', 'struct', 'union'), 'declaration-syntax')
                self.layout(kind, args, public)

    def check(self, source):
        for i, line in enumerate(source.splitlines(), 1):
            if parts := line.split():
                try:
                    self.line(parts)
                except Reject as exc:
                    raise Reject(f'{i}: {exc}') from None
        require(not self.scopes, 'missing-ret')
        require(self.module, 'missing-module')
        return self.exports


if __name__ == '__main__':
    verifier = Checker()
    try:
        verifier.check(sys.stdin.read())
    except Reject as error:
        sys.exit(f'rejected: {error}')
    print(f'checked {verifier.checked} function(s)')
