#!/usr/bin/env python3
"""Check a finite-domain resource IR. Run verify.py suite.json [--vcs].

Parameters are closed integer intervals. Expressions use mathematical integers.
Branches with unknown data (choose, while alternatives, tree constructors) are
independent choices. Each loop edge supplies a block and simultaneous updates.
Verifier states are argument tuples and reachable loop headers, not traces.

Stack counts declared local bytes and an 8-byte return address per live call,
including entry. Heap counts total requested bytes, not live memory. A test,
choice, allocation or call costs one work unit; work(n) charges n more. iters
counts all taken loop edges, including those in callees. Bounds are componentwise.
"""

import argparse
import ast
from collections import namedtuple
from itertools import product
import json
import operator
import sys


class Reject(ValueError):
    pass


def require(ok, reason):
    if not ok:
        raise Reject(reason)


def natural(n, site):
    require(type(n) is int and n >= 0, f'{site}: expected natural, got {n!r}')
    return n


def names(obj, site):
    require(isinstance(obj, dict) and all(k.isascii() and k.isidentifier() for k in obj),
            f'{site}: expected names')
    return obj


def components(graph):
    """Strongly connected components, callees before callers (Tarjan)."""
    number, low, active, stack, groups = {}, {}, set(), [], []

    def visit(v):
        low[v] = number[v] = len(number)
        active.add(v)
        stack.append(v)
        for w in sorted(graph[v]):
            if w not in number:
                visit(w)
                low[v] = min(low[v], low[w])
            elif w in active:
                low[v] = min(low[v], number[w])
        if low[v] == number[v]:
            group = set()
            while v in active:
                w = stack.pop()
                active.remove(w)
                group.add(w)
            groups.append(group)

    for v in graph:
        if v not in number:
            visit(v)
    return groups


ATOMS = {'unit', 'bool', 'i64', 'u64', 'u8'}


def positive(types):
    """No recursive occurrence may cross an arrow domain, even twice."""
    graph = {t: set() for t in names(types, 'types')}
    negative = set()

    def field(src, ty, bad=False):
        if isinstance(ty, str):
            if ty not in ATOMS:
                require(ty in types, f'{src}: unknown type {ty}')
                graph[src].add(ty)
                if bad:
                    negative.add((src, ty))
        else:
            require(isinstance(ty, list) and len(ty) == 3 and ty[0] in ('->', '*', '+'),
                    f'{src}: invalid field type')
            field(src, ty[1], bad or ty[0] == '->')
            field(src, ty[2], bad)

    for t, constructors in types.items():
        require(t not in ATOMS and names(constructors, t), f'{t}: invalid datatype')
        for fields in constructors.values():
            require(isinstance(fields, list), f'{t}: expected constructor fields')
            for ty in fields:
                field(t, ty)
    for group in components(graph):
        for src, dst in negative:
            require(src not in group or dst not in group,
                    f'{src}: non-positive recursion through {dst}')


OPS = {ast.Add: operator.add, ast.Sub: operator.sub, ast.Mult: operator.mul,
       ast.FloorDiv: operator.floordiv, ast.Mod: operator.mod, ast.Eq: operator.eq,
       ast.NotEq: operator.ne, ast.Lt: operator.lt, ast.LtE: operator.le,
       ast.Gt: operator.gt, ast.GtE: operator.ge}


def expression(text, scope, site):
    """Compile only the arithmetic fragment, never evaluate source code."""
    def build(node):
        if isinstance(node, ast.Name) and node.id in scope:
            return operator.itemgetter(node.id)
        if isinstance(node, ast.Constant) and type(node.value) is int:
            return lambda env: node.value
        if isinstance(node, ast.UnaryOp) and isinstance(node.op, ast.USub):
            arg = build(node.operand)
            return lambda env: -arg(env)
        if isinstance(node, ast.Compare) and len(node.ops) == 1:
            op, a, b = node.ops[0], node.left, node.comparators[0]
        elif isinstance(node, ast.BinOp):
            op, a, b = node.op, node.left, node.right
        else:
            raise Reject(f'{site}: invalid expression {text!r}')
        fn = OPS.get(type(op))
        require(fn, f'{site}: invalid operator in {text!r}')
        left, right = build(a), build(b)
        return lambda env: int(fn(left(env), right(env)))

    if type(text) is int:
        return lambda env: text
    require(isinstance(text, str) and text.isascii(), f'{site}: expected integer expression')
    try:
        return build(ast.parse(text, mode='eval').body)
    except SyntaxError:
        raise Reject(f'{site}: invalid expression {text!r}') from None


Cost = namedtuple('Cost', 'stack allocs heap iters work', defaults=(0,) * 5)
ZERO = Cost()
STEP = Cost(work=1)
TAKEN = Cost(iters=1, work=1)


def seq(a, b):
    if a is ZERO:
        return b
    if b is ZERO:
        return a
    if a is STEP:
        return Cost(b.stack, b.allocs, b.heap, b.iters, b.work + 1)
    return Cost(max(a.stack, b.stack), a.allocs + b.allocs, a.heap + b.heap,
                a.iters + b.iters, a.work + b.work)


def peak(costs):
    return Cost(*map(max, zip(*costs)))


class Checker:
    def __init__(self, module, emit, limit):
        require(isinstance(module, dict) and module.keys() <= {'types', 'functions'},
                'invalid module')
        self.emit, self.remaining = emit, limit
        self.types = module.get('types', {})
        positive(self.types)
        self.fns = names(module.get('functions', {}), 'functions')
        self.edges = {f: set() for f in self.fns}
        self.domains, self.measures, self.bodies = {}, {}, {}
        self.ranks, self.costs, self.group = {}, {}, {}
        for f, fn in self.fns.items():
            self.signature(f, fn)
        for f, fn in self.fns.items():
            scope = set(self.domains[f])
            if 'tree' in fn:
                self.bodies[f] = self.fold(f, scope, fn)
            else:
                self.bodies[f] = self.block(f, scope, fn.get('body'), f)

    def reserve(self, count):
        self.remaining -= count
        require(self.remaining >= 0, 'verification state limit exceeded')

    def signature(self, f, fn):
        fields = {'tree', 'cases'} if 'tree' in fn else {'params', 'decreases', 'body'}
        require(fn.keys() <= fields | {'frame', 'budget'}, f'{f}: unknown declaration')
        natural(fn.get('frame'), f + '.frame')
        budget = fn.get('budget', {})
        require(budget.keys() <= set(Cost._fields), f'{f}: unknown budget')
        for key, value in budget.items():
            natural(value, f + '.' + key)
        if 'tree' in fn:
            ty, height = fn['tree']
            require(ty in self.types, f'{f}: unknown tree type')
            params, rank = {'depth': [0, natural(height, f)]}, 'depth'
        else:
            params, rank = names(fn.get('params', {}), f), fn.get('decreases')
        count = 1
        for name, bounds in params.items():
            require(isinstance(bounds, list) and len(bounds) == 2 and
                    all(type(x) is int for x in bounds) and bounds[0] <= bounds[1],
                    f'{f}: unbounded or empty domain for {name}')
            count *= bounds[1] - bounds[0] + 1
        self.reserve(count)
        self.domains[f] = params
        if rank is not None:
            self.measures[f] = (rank, expression(rank, params, f))

    def fold(self, f, scope, fn):
        # Depth is a remaining height bound, not an assertion of exact shape.
        # At zero only leaves exist. At d+1 each direct child has bound d.
        ctors = self.types[fn['tree'][0]]
        require(fn['cases'].keys() == ctors.keys(), f'{f}: non-exhaustive fold')
        leaves, nodes = [], []
        for name, fields in ctors.items():
            ty = fn['tree'][0]
            require(all(t == ty or t in ATOMS for t in fields), f'{f}: not a direct tree')
            branch = self.block(f, scope, fn['cases'][name], f + '.' + name, fields)
            (nodes if ty in fields else leaves).append(branch)
        require(leaves, f'{f}: tree has no leaves')
        all_cases = leaves + nodes

        def cost(env, rank):
            choices = leaves if env['depth'] == 0 else all_cases
            return seq(STEP, peak(case(env, rank) for case in choices))
        return cost

    def block(self, f, scope, body, path, fields=()):
        require(isinstance(body, list), f'{path}: expected block')
        ops = [self.statement(f, scope, op, f'{path}/{i}', fields)
               for i, op in enumerate(body)]
        if not ops:
            return lambda env, rank: ZERO
        if len(ops) == 1:
            return ops[0]

        def cost(env, rank):
            total = ZERO
            for op in ops:
                total = seq(total, op(env, rank))
            return total
        return cost

    def statement(self, f, scope, stmt, site, fields):
        require(isinstance(stmt, list) and stmt, f'{site}: expected statement')
        op, *args = stmt

        def expr(text):
            return expression(text, scope, site)

        def block(body, label):
            return self.block(f, scope, body, f'{site}.{label}', fields)

        if op in ('work', 'alloc'):
            amount, = args
            size = expr(amount)
            if op == 'work':
                return lambda e, r: Cost(work=natural(size(e), site))
            return lambda e, r: Cost(allocs=1, heap=natural(size(e), site), work=1)
        if op == 'if':
            test, yes, no = args
            cond, left, right = expr(test), block(yes, 'yes'), block(no, 'no')
            return lambda e, r: seq(STEP, (left if cond(e) else right)(e, r))
        if op == 'choose':
            require(args, f'{site}: empty choice')
            choices = [block(body, i) for i, body in enumerate(args)]
            return lambda e, r: seq(STEP, peak(c(e, r) for c in choices))
        if op == 'while':
            return self.loop(f, scope, site, fields, *args)
        if op == 'child':
            index, = args
            require(natural(index, site) < len(fields) and
                    fields[index] == self.fns[f]['tree'][0], f'{site}: not a child')
            target, params = f, ['depth - 1']
        else:
            require(op == 'call' and args, f'{site}: invalid operation {op}')
            target, *params = args
            require(target in self.fns, f'{site}: unknown target {target}')
            require(len(params) == len(self.domains[target]), f'{site}: wrong arity')
        self.edges[f].add(target)
        actuals = list(map(expr, params))

        def call(env, rank):
            values = tuple(arg(env) for arg in actuals) if actuals else ()
            if values not in self.ranks[target]:
                raise Reject(f'{site}: out-of-domain call {target}{values}')
            if self.group[f] is self.group[target]:
                self.vc(site, env, self.measures[f][0], self.ranks[target][values],
                        rank, (target, values, self.measures[target][0]))
            # Callee SCC or a strictly smaller rank in the same SCC.
            return seq(STEP, self.costs[target][values])
        return call

    def vc(self, site, env, measure, value, before=None, successor=None):
        ok = value >= 0 and (before is None or value < before)
        if self.emit or not ok:
            goal = f'0 <= {value}' + ('' if before is None else f' < {before}')
            if self.emit:
                self.emit(dict(site=site, env=env, measure=measure, next=successor,
                               goal=goal, proved=ok))
            if not ok:
                raise Reject(f'{site}: rank VC failed at {env} -> {successor}: {goal}')

    def loop(self, f, scope, site, fields, initial, guard, measure, edges):
        require(names(initial, site) and not scope.intersection(initial),
                f'{site}: missing or shadowed induction variable')
        start = [expression(v, scope, site) for v in initial.values()]
        local = scope.union(initial)
        test = expression(guard, local, site)
        rank = expression(measure, local, site)
        require(isinstance(edges, list) and edges, f'{site}: missing loop edge')
        alternatives = []
        for i, (body, updates) in enumerate(edges):
            require(updates.keys() <= initial.keys(), f'{site}: invalid update')
            step = [expression(updates.get(k, k), local, site) for k in initial]
            alternatives.append((self.block(f, local, body, f'{site}.{i}', fields), step))

        def cost(outer, caller_rank):
            # Only reachable headers require a proof. Merge converging edges,
            # then solve resource recurrences in order of increasing measure.
            root = tuple(v(outer) for v in start)
            todo, graph, order = [root], {}, []
            while todo:
                state = todo.pop()
                if state in graph:
                    continue
                self.reserve(1)
                env = outer | dict(zip(initial, state))
                before = rank(env)
                if state == root:
                    self.vc(site, env, measure, before)
                order.append((before, state))
                graph[state] = []
                if test(env):
                    for action, update in alternatives:
                        successor = tuple(arg(env) for arg in update)
                        after = dict(zip(initial, successor))
                        self.vc(site, env, measure, rank(outer | after), before, after)
                        graph[state].append((action(env, caller_rank), successor))
                        todo.append(successor)
            bounds = {}
            for _, state in sorted(order):
                outgoing = graph[state]
                if not outgoing:
                    bounds[state] = STEP
                elif len(outgoing) == 1:
                    prefix, dest = outgoing[0]
                    bounds[state] = seq(TAKEN, seq(prefix, bounds[dest]))
                else:
                    worst = peak(seq(prefix, bounds[dest]) for prefix, dest in outgoing)
                    bounds[state] = seq(TAKEN, worst)
            return bounds[root]
        return cost

    def check(self):
        answer = {}
        for group in components(self.edges):
            order = []
            for f in sorted(group):
                self.group[f] = group
                self.ranks[f], self.costs[f] = {}, {}
                if len(group) > 1 or f in self.edges[f]:
                    require(f in self.measures, f'{f}: missing decreases')
                    require('stack' in self.fns[f].get('budget', {}),
                            f'{f}: missing recursive stack budget')
                domain = self.domains[f]
                for values in product(*(range(a, b + 1) for a, b in domain.values())):
                    rank = 0
                    if f in self.measures:
                        env = dict(zip(domain, values))
                        measure, compute = self.measures[f]
                        rank = compute(env)
                        self.vc(f, env, measure, rank)
                    self.ranks[f][values] = rank
                    order.append((rank, f, values))
            for rank, f, values in sorted(order):
                env = dict(zip(self.domains[f], values))
                inner = self.bodies[f](env, rank)
                frame = self.fns[f]['frame'] + 8
                self.costs[f][values] = Cost(frame + inner.stack, inner.allocs,
                                             inner.heap, inner.iters, inner.work)
            for f in sorted(group):
                bound = peak(self.costs[f].values())
                for resource, limit in self.fns[f].get('budget', {}).items():
                    actual = getattr(bound, resource)
                    if actual > limit:
                        raise Reject(f'{f}: {resource} budget exceeded: {actual} > {limit}')
                answer[f] = bound
        return answer


def verify(module, emit=None, limit=250_000):
    """Return certified maxima or raise Reject. emit receives ground rank VCs."""
    try:
        return Checker(module, emit, limit).check()
    except Reject:
        raise
    except (ArithmeticError, AttributeError, KeyError, RecursionError, TypeError, ValueError) as e:
        raise Reject(f'invalid IR or arithmetic: {e}') from None


def unique(pairs):
    result = dict(pairs)
    require(len(result) == len(pairs), 'duplicate key')
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('module', type=argparse.FileType('r'))
    parser.add_argument('--vcs', action='store_true', help='emit rank obligations on stderr')
    args = parser.parse_args()
    try:
        trace = (lambda vc: print(json.dumps(vc), file=sys.stderr)) if args.vcs else None
        result = verify(json.load(args.module, object_pairs_hook=unique), trace)
        print(json.dumps({f: cost._asdict() for f, cost in result.items()}, indent=2))
    except ValueError as e:
        sys.exit(f'rejected: {e}')
