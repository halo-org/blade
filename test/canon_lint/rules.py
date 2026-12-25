"""Construction rules for closed scalar S1 fixtures, after native parsing."""
from dataclasses import dataclass

from test_audit_gate import constant


class Reject(ValueError):
    pass


def require(ok, rule):
    if not ok:
        raise Reject(rule)


# These judgments need only the syntax and local signatures. Use them on
# real modules too, irrespective of the available external interfaces.
def structural(module):
    returns = {d[1]: d[3] for d in module[4:] if d[0] == 'fn'}

    def terminates(body):
        cut = False
        for stmt in body[1:]:
            require(not cut, 'dead')
            op = stmt[0]
            cut = op == 'return'
            if op == 'call' and stmt[1] in returns:
                require(returns[stmt[1]] == 'unit', 'ignored')
            if op in ('when', 'if'):
                require(constant(stmt[1]) is None, 'dead')
            if op == 'while':
                require(constant(stmt[1]) is not False, 'dead')
                cut = constant(stmt[1]) is True
            if op == 'for' and all(isinstance(x, str) and x.isdecimal() for x in stmt[2:4]):
                require(int(stmt[2]) < int(stmt[3]), 'dead')
            children = [terminates(s) for s in stmt[1:] if isinstance(s, tuple) and s[0] == 'body']
            if op == 'if':
                cut = all(children)
        return cut

    for fn in module[4:]:
        if fn[0] != 'fn':
            continue
        terminates(fn[-1])
        for form in fn[4:]:
            if form[0] == 'spec':
                # A repeated pre/post predicate on mutable storage asserts
                # preservation. It is not a propositional tautology.
                for clause in form[2][1:]:
                    require(constant(clause) is None, 'tautology')
                    if isinstance(clause, tuple) and clause[0] == 'implies' and len(clause) == 3:
                        require(clause[1] != clause[2], 'tautology')


# Contextual literals are range checked. Named integer types must match
# exactly unless the source contains an explicit type constructor.
INTS = {prefix+str(bits): (-(1 << (bits-1)), (1 << (bits-1))-1) if prefix == 'i'
        else (0, (1 << bits)-1) for bits in (8,16,32,64) for prefix in ('i','u')}


@dataclass
class Binding:
    ty: str
    writable: bool = False
    used: bool = False


class Scope:
    def __init__(self, functions, variants, imports):
        self.functions = functions
        self.variants = variants
        self.unused_imports = imports
        self.env = {}

    def lookup(self, name):
        require(name in self.env, 'unknown')
        return self.env[name]

    def call(self, name, args):
        require(name in self.functions, 'unknown')
        self.unused_imports.discard(name)
        params, result = self.functions[name]
        require(len(params) == len(args), 'arity')
        for arg, ty in zip(args, params):
            self.expr(arg, ty)
        return result

    def expr(self, node, want=None):
        ty = self.infer(node, want)
        require(want is None or want == ty, 'coercion')
        return ty

    def infer(self, node, want):
        if isinstance(node, str):
            if node[0].isdigit():
                ty = want or 'u64'
                require(ty in INTS and int(node, 0) <= INTS[ty][1], 'coercion')
                return ty
            if node in ('true', 'false'):
                return 'bool'
            if node == 'unit':
                return node
            binding = self.lookup(node)
            binding.used = True
            return binding.ty
        op, *args = node
        if op in INTS:
            require(len(args) == 1 and self.expr(args[0]) in INTS, 'coercion')
            return op
        if op in ('+', '-', '*', '/', '%', '&', '|', '^', '<<', '>>'):
            ty = self.expr(args[0], want)
            require(ty in INTS, 'coercion')
            self.expr(args[1], ty)
            return ty
        if op in ('==', '!=', '<', '>', '<=', '>='):
            self.expr(args[1], self.expr(args[0]))
            return 'bool'
        if op in ('and', 'or', 'not'):
            for arg in args:
                self.expr(arg, 'bool')
            return 'bool'
        if op == 'tag':
            require(len(args) == 2 and args[1] in self.variants.get(args[0], ()), 'match')
            return args[0]
        if op == 'match':
            # S1 expresses this eliminator as (match value (Tag expr) ...).
            # Arm names form an exact partition, not a count or wildcard.
            require(args, 'match')
            ty = self.expr(args[0])
            require(ty in self.variants, 'match')
            remaining = set(self.variants[ty])
            for arm in args[1:]:
                require(isinstance(arm, tuple) and len(arm) == 2 and arm[0] in remaining, 'match')
                remaining.remove(arm[0])
                want = self.expr(arm[1], want)
            require(not remaining, 'match')
            return want
        return self.call(op, args)

    def block(self, body, params=()):
        names = []

        def bind(name, ty, mutable=False):
            require(name not in self.env, 'shadow')
            names.append(name)
            self.env[name] = Binding(ty, mutable)

        for name, ty in params:
            bind(name, ty)
        for op, *args in body[1:]:
            if op == 'let':
                bind(args[0], self.expr(args[1]))
            elif op == 'var':
                if len(args) == 3:
                    self.expr(args[2], args[1])
                bind(args[0], args[1], True)
            elif op == 'set!':
                target = self.lookup(args[0])
                require(target.writable, 'immutable')
                self.expr(args[1], target.ty)  # Writing alone is not a use.
            elif op == 'return':
                self.expr(args[0], self.result)
            elif op == 'call':
                require(self.call(args[0], args[1:]) == 'unit', 'ignored')
            elif op in ('when', 'if', 'while'):
                self.expr(args[0], 'bool')
                branches = args[1:3] if op == 'if' else args[-1:]
                for branch in branches:
                    self.block(branch)
            elif op == 'for':
                ty = self.expr(args[1])
                self.expr(args[2], ty)
                self.block(args[-1], ((args[0], ty),))
            else:
                raise Reject('unsupported statement')
        for name in names:
            require(self.env.pop(name).used, 'unused')

    def function(self, fn):
        self.result = fn[3]
        self.block(fn[-1], fn[2][1:])
        # In addition to structural identities, reject vacuous postconditions
        # implied by the result's declared integer representation alone.
        if self.result in INTS:
            lo, hi = INTS[self.result]
            for form in fn[4:]:
                if form[0] != 'spec':
                    continue
                for post in form[2][1:]:
                    if (isinstance(post, tuple) and len(post) == 3 and post[1] == 'result'
                            and isinstance(post[2], str) and post[2][0].isdigit()):
                        n = int(post[2], 0)
                        implied = {'>': lo > n, '>=': lo >= n, '<': hi < n, '<=': hi <= n,
                                   '!=': n < lo or hi < n}
                        require(not implied.get(post[0]), 'tautology')


def construct(module, external):
    structural(module)
    imports = set(module[3][1:])
    require(imports <= external.keys(), 'unknown')
    functions = {name: external[name] for name in imports}
    variants = {}
    for decl in module[4:]:
        if decl[0] == 'fn':
            require(decl[1] not in functions, 'shadow')
            functions[decl[1]] = (tuple(p[1] for p in decl[2][1:]), decl[3])
        elif decl[0] == 'enum':
            variants[decl[1]] = {a[0] for a in decl[3:]}
            require(len(variants[decl[1]]) == len(decl)-3, 'match')
        else:
            raise Reject('unsupported declaration')
    scope = Scope(functions, variants, imports)
    for fn in module[4:]:
        if fn[0] == 'fn':
            scope.function(fn)
    require(not imports, 'unused')
