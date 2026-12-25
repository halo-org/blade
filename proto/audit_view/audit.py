"""Audit projection of verified S1 modules. This is not a proof checker."""
import argparse
import re
import sys
from pathlib import Path

TOKEN = re.compile(r'\s+|[()]|"(?:[^"\\\n]|\\.)*"|[a-zA-Z0-9_+*/%<>=&^!|.-]+')
NAME = re.compile(r'[A-Za-z_][A-Za-z_0-9-]*')
TYPES = {'struct', 'enum', 'type', 'alias'}
KINDS = {'hardware', 'isa', 'syscall', 'mmio', 'ffi'}
PRIMITIVES = {'mmio-load':'mmio', 'mmio-store':'mmio', 'linux-read':'syscall',
              'device-mac':'ffi', 'ffi':'ffi', 'syscall':'syscall', 'asm':'isa'}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def parse(source):
    stack = [[]]
    pos = 0
    while pos < len(source):
        match = TOKEN.match(source, pos)
        require(match, f'invalid token at byte {pos}')
        pos = match.end()
        token = match.group()
        if token == '(':
            stack.append([])
        elif token == ')':
            require(len(stack) > 1, 'extra close')
            expr = tuple(stack.pop())
            require(expr and isinstance(expr[0], str), 'expected form')
            stack[-1].append(expr)
        elif not token.isspace():
            stack[-1].append(token)
    require(len(stack) == 1 and len(stack[0]) == 1, 'expected one module')
    return stack[0][0]


def text(t):
    return t if isinstance(t, str) else '(' + ' '.join(map(text, t)) + ')'


def walk(t):
    yield t
    if isinstance(t, tuple):
        for x in t:
            yield from walk(x)


def form(t, name):
    return isinstance(t, tuple) and t[0] == name


def slots(forms):
    out = {}
    for f in forms:
        require(isinstance(f, tuple) and f[0] not in out, 'invalid or repeated slot')
        out[f[0]] = f[1:]
    return out


def simple_return(body):
    """Inline straight-line let bindings to compare against postconditions."""
    env = {}

    def sub(t):
        return env.get(t, t) if isinstance(t, str) else tuple(map(sub, t))

    for stmt in body[:-1]:
        if not form(stmt, 'let') or len(stmt) != 3:
            return None
        env[stmt[1]] = sub(stmt[2])
    if body and form(body[-1], 'return') and len(body[-1]) == 2:
        return sub(body[-1][1])


def suspicious(clause, body):
    for expr in clause[1:]:
        if expr in ('true', 'false'):
            yield 'constant-spec'
        if not isinstance(expr, tuple) or len(expr) != 3:
            continue
        op, x, y = expr
        if op in ('==', '!=', '<', '<=', '>', '>=', '=>') and x == y:
            yield 'reflexive-spec'
        if op == 'or' and (x == ('not', y) or y == ('not', x)):
            yield 'excluded-middle'
        if op == '=>' and (x == 'false' or y == 'true'):
            yield 'vacuous-implication'
        if op == '==' and 'result' in (x, y):
            rhs = y if x == 'result' else x
            if isinstance(rhs, tuple) and rhs == simple_return(body):
                yield 'mirrored-body'


class Audit:
    def __init__(self, sources):
        self.exports, self.imports, self.defs = {}, {}, {}
        self.deps, self.flags = {}, set()
        for source in sources:
            t = parse(source)
            require(form(t, 'module') and len(t) >= 4, 'invalid module')
            _, m, exports, imports, *decls = t
            require(NAME.fullmatch(m) and m not in self.exports, 'invalid or duplicate module')
            require(form(exports, 'export') and form(imports, 'import'), 'module interface')
            self.exports[m], self.imports[m] = set(exports[1:]), set(imports[1:])
            for d in decls:
                require(isinstance(d, tuple) and len(d) >= 3 and NAME.fullmatch(d[1]), 'bad declaration')
                key = m + '.' + d[1]
                require(key not in self.defs and d[0] in TYPES | {'axiom', 'fn'}, key)
                self.defs[key] = d
        for m in self.exports:
            require(self.imports[m] <= self.exports.keys(), 'unknown import in ' + m)
            for name in self.exports[m]:
                require(m + '.' + name in self.defs, 'unknown export ' + name)
        for key, d in self.defs.items():
            self.deps[key] = self.edges(key, d)

    def ref(self, m, name):
        if '.' not in name:
            return m + '.' + name
        unit, member = name.split('.', 1)
        require(name in self.defs and (unit == m or unit in self.imports[m] and member in self.exports[unit]),
                'unknown or private reference ' + name)
        return name

    def edges(self, key, d):
        m, name = key.split('.')
        refs, explicit = set(), set()
        if d[0] == 'axiom':
            require(len(d) in (4, 5) and d[2] in KINDS and d[3].startswith('"'), key)
            if len(d) == 5:
                require(form(d[4], 'depends'), key)
                for target in d[4][1:]:
                    ref = self.ref(m, target)
                    require(ref in self.defs and self.defs[ref][0] == 'axiom', ref)
                    refs.add(ref)
            return refs
        if d[0] in {'struct', 'enum'}:
            require(form(d[2], 'layout') and {'size', 'align'} <= slots(d[2][1:]).keys(), key)
        if d[0] == 'fn':
            require(form(d[2], 'params') and form(d[-1], 'body'), key)
            parts = slots(d[4:])
            require(parts.keys() <= {'meta','uses','bounds','spec','proof','body'}, key)
            require('bounds' in parts and set(slots(parts['bounds'])) == {'stack','heap','steps'}, key)
            for item in parts.get('uses', ()):
                if form(item, 'trust'):
                    require(len(item) == 2, key)
                    target = self.ref(m, item[1])
                    require(target in self.defs and self.defs[target][0] == 'axiom', target)
                    explicit.add(target)
            if name in self.exports[m]:
                spec = parts.get('spec', ())
                if not any(form(c, 'ensures') and len(c) > 1 for c in spec):
                    self.flags.add((key, 'missing-postcondition'))
                for c in spec:
                    require(isinstance(c, tuple) and c[0] in {'requires','ensures'}, key)
                    self.flags.update((key, reason) for reason in suspicious(c, parts['body']))
        # Walk the original trees, not the printed interface. Include proof-only
        # dependencies, function values, type references and cyclic call graphs.
        categories = {self.defs[a][2] for a in explicit}
        for index, root in enumerate(d[2:], 2):
            private = d[0] == 'fn' and index >= 4 and (form(root, 'body') or form(root, 'proof'))
            for t in walk(root):
                if isinstance(t, str):
                    if t.startswith('"'):
                        continue
                    ref = self.ref(m, t)
                    if ref in self.defs:
                        refs.add(ref)
                        unit, member = ref.split('.')
                        if (not private and name in self.exports[m] and member not in self.exports[unit]
                                and self.defs[ref][0] != 'axiom'):
                            self.flags.add((key, 'private-interface'))
                    continue
                if not private:
                    require(t[0] not in {'proof','body','axiom'}, 'hidden form in ' + key)
                if t[0] in PRIMITIVES and PRIMITIVES[t[0]] not in categories:
                    self.flags.add((key, 'untracked-primitive:' + t[0]))
                if t[0] in {'axiom','assume','admit','sorry','unsafe'}:
                    self.flags.add((key, 'unverified-assumption'))
                if t[0] in {'trust','call','by'}:
                    require(len(t) > 1 and isinstance(t[1], str), key)
                    ref = self.ref(m, t[1])
                    require(ref in self.defs, 'unresolved ' + ref)
                    if t[0] == 'trust':
                        require(len(t) == 2 and self.defs[ref][0] == 'axiom', ref)
                    if t[0] == 'call':
                        require(self.defs[ref][0] == 'fn', ref)
        for ref in refs - explicit:
            if self.defs[ref][0] == 'axiom':
                self.flags.add((key, 'undeclared-trust:' + ref))
        return refs

    def project(self, roots=None):
        roots = set(self.exports if roots is None else roots)
        require(roots and roots <= self.exports.keys(), 'unknown audit root')
        pending = [m + '.' + x for m in roots for x in self.exports[m]]
        seen = set()
        while pending:
            key = pending.pop()
            if key not in seen:
                seen.add(key)
                pending.extend(self.deps[key] - seen)
        lines, manifest = [], []
        for key in sorted(seen):
            m, name = key.split('.')
            d = self.defs[key]
            if d[0] == 'axiom':
                deps = sorted(self.deps[key])
                manifest.append(f'  {d[2]} {key} {d[3]}' + (' via ' + ', '.join(deps) if deps else ''))
            elif name in self.exports[m]:
                if d[0] in TYPES:
                    lines.append(text((d[0], key, *d[2:])))
                    continue
                p = slots(d[4:])
                params = ', '.join(n + ':' + text(t) for n,t in d[2][1:])
                lines.append(f'fn {key}({params}) -> {text(d[3])}')
                for k in ('meta','uses'):
                    if p.get(k):
                        lines.append('  ' + k + ' ' + ' '.join(map(text,p[k])))
                lines.append('  ' + ' '.join(n + '=' + text(t) for n,t in p['bounds']))
                lines.extend('  ' + text(c) for c in p.get('spec', ()))
        flags = sorted((k, msg) for k, msg in self.flags if k in seen)
        return '\n'.join(lines + ['trust:'] + manifest) + '\n', flags


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--root', action='append')
    cli.add_argument('files', nargs='+', type=Path)
    args = cli.parse_args()
    try:
        audit = Audit(p.read_text() for p in args.files)
        view, flags = audit.project(args.root)
    except (OSError, ValueError, TypeError, IndexError, AttributeError, RecursionError) as error:
        cli.error(str(error))
    for key, msg in flags:
        print(key + ': ' + msg, file=sys.stderr)
    if flags:
        return 1  # do not publish an incomplete audit artifact
    print(view, end='')
    return 0


if __name__ == '__main__':
    sys.exit(main())
