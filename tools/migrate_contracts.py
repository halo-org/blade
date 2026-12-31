"""Migrate Blade modules to separate contracts, bodies and named proofs.

Print one module by default. Use --check to report pending migrations or
--write to replace files. Directories include .blade files recursively.

This is a syntax migration, not type checking. Run the compiler afterwards.
Loan types, including older writable refs, are preserved verbatim.
"""

import argparse
from dataclasses import dataclass
from pathlib import Path
import re
import sys


# Keep offsets into the source. In particular, embedded fixture sources are
# string literals, not declarations, and local fn and handler op stay typed.
TOKEN = re.compile(r'''[ \t\r\n]+|[()]|"(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*'|[^() \t\r\n"']+''')


@dataclass
class Node:
    start: int
    end: int
    atom: str = None
    children: tuple = ()

    def __len__(self):
        return len(self.children)

    def __getitem__(self, index):
        return self.children[index]

    @property
    def head(self):
        return self[0].atom if self else None


def parse(source):
    stack = []
    roots = []
    pos = 0
    while pos < len(source):
        match = TOKEN.match(source, pos)
        if not match:
            raise ValueError(f'unclosed quoted literal at byte {pos}')
        text = match[0]
        start, pos = pos, match.end()
        if text.isspace():
            continue
        if text == '(':
            stack.append((start, []))
            continue
        if text == ')':
            if not stack:
                raise ValueError(f'unmatched close at byte {start}')
            opening, items = stack.pop()
            node = Node(opening, pos, children=tuple(items))
        else:
            node = Node(start, pos, text)
        (stack[-1][1] if stack else roots).append(node)
    if stack or len(roots) != 1 or roots[0].head != 'module':
        raise ValueError('expected one complete module')
    return roots[0]


def walk(node):
    yield node
    for child in node:
        yield from walk(child)


def clause_names(node, inputs):
    # The rank and requires refer to the entry state. Elsewhere in a proof
    # or postcondition, result denotes the return value, not an input.
    if node.head in ('decreases', 'requires'):
        return inputs
    return {k: v for k, v in inputs.items() if k != 'result'}


def references(node, replacements):
    """Rename free expression roots, not operation names or field selectors."""
    if node.atom:
        root, sep, field = node.atom.partition('.')
        if root in replacements:
            yield node, replacements[root] + sep + field
        return
    if node.head in ('forall', 'exists') and len(node) >= 3:
        binder = node[1]
        bound = {binder.atom} if binder.atom else {p.head for p in binder}
        for arg in node[2:-1]:
            yield from references(arg, replacements)
        remaining = {k: v for k, v in replacements.items() if k not in bound}
        yield from references(node[-1], remaining)
        return
    if node.head == 'fn':
        i = 1 if node[1].atom is None else 2
        bound = {p.atom or p.head for p in node[i]}
        remaining = {k: v for k, v in replacements.items() if k not in bound}
        for slot in node[i+1:-1]:
            for clause in slot[1:]:
                yield from references(clause, clause_names(clause, remaining))
        yield from references(node[-1], remaining)
        return
    start = 2 if node.head == 'by' else 1
    stop = 3 if node.head == 'at' else len(node)
    for child in node[start:stop]:
        yield from references(child, replacements)


def splice(source, start, end, edits):
    parts = []
    for node, text in sorted(edits, key=lambda edit: edit[0].start):
        if not start <= node.start <= node.end <= end:
            raise ValueError('overlapping source edits')
        parts.extend((source[start:node.start], text))
        start = node.end
    return ''.join(parts) + source[start:end]


def group(head, items, indent):
    """Wrap a generated list at item boundaries, never inside a literal."""
    flat = ' '.join([head, *items]) + ')'
    if not items or ('\n' not in flat and len(indent) + len(flat) <= 88):
        return flat
    return head + ''.join('\n' + indent + '  ' + part for part in items) + ')'


def names(node):
    return {item.atom for item in node[1:]}


def fresh(used):
    i = 0
    while f'arg{i}' in used:
        i += 1
    used.add(f'arg{i}')
    return f'arg{i}'


def access(row):
    return {arg.atom: item.head for item in row if item.head in ('read', 'write')
            for arg in item[1:]}


# Old predicate forms allowed a list of untyped existential witnesses. They
# cannot be distinguished syntactically from a sequence or range quantifier.
# Supply the missing source types explicitly for those compiler contracts.
WITNESSES = {
    ('DirectComptime', 'fold-constants', 'n'): ('Node',),
    ('DirectContext', 'declare-file', 'd'): ('u32',),
    ('DirectContext', 'bind-globals', 'key', 'head', 'link'): ('u32', 'u32', 'u32'),
    ('DirectContext', 'representation', 'd'): ('u64',),
    ('DirectContext', 'dotted-parts', 'a', 'b', 'text', 'n'): ('u64', 'u64', '(slice u8)', 'u64'),
    ('DirectContext', 'constant-rhs', 'd', 't'): ('u64', 'u32'),
    ('DirectAudit', 'public-view', 'd'): ('u64',),
    ('Diag', 'validate-attributes', 'label'): ('(slice u8)',),
    ('Mir', 'lower', 'src', 'checked'): ('(slice u8)', '(slice Fact)'),
}


class Migration:
    def __init__(self, source):
        self.source = source
        self.module = parse(source)
        if len(self.module) < 5 or not any(d.head == 'export' for d in self.module):
            raise ValueError('incomplete module header')
        self.name = self.module[1].atom
        self.paired = {d[1].atom for d in self.module if d.head == 'contract'}
        self.exports = next(names(d) for d in self.module if d.head == 'export')
        self.foreign = {d[1].atom for d in self.module if d.head == 'axiom' and
                        any(x.head in ('extern', 'callback') for x in d[2:])}
        self.records = {d[1].atom: [member for member in d[2:] if member.head not in
                                    ('open-record', 'layout', 'inv', 'generic')]
                        for d in self.module if d.head == 'struct'}
        self.aliases = {d[1].atom: d[2].atom for d in self.module if d.head in ('type', 'instance')}

    def raw(self, node):
        return self.source[node.start:node.end]

    def indent(self, node):
        line = self.source.rfind('\n', 0, node.start) + 1
        return re.match(r'[ \t]*', self.source[line:node.start])[0]

    def record(self, ty):
        key = ty[1].atom if ty.head in ('ref', 'mut-ref') else ty.atom
        seen = set()
        while key in self.aliases and key not in seen:
            seen.add(key)
            key = self.aliases[key]
        return self.records.get(key)

    def project(self, pattern, ty, root, projections):
        if pattern.head == 'mut':
            pattern = pattern[1]
        if pattern.atom:
            if pattern.atom != '_':
                projections[pattern.atom] = root
            return
        fields = self.record(ty)
        if fields is None or len(pattern) != len(fields):
            raise ValueError(f'cannot resolve fields of {self.raw(ty)} in a clause')
        for part, field in zip(pattern, fields):
            self.project(part, field[1], f'{root}.{field.head}', projections)

    def clause(self, node, name, substitutions, indent):
        edits = []
        for item in walk(node):
            if item.head == 'exists' and len(item) > 2 and item[1].atom:
                variables = tuple(arg.atom for arg in item[1:-1])
                types = WITNESSES.get((self.name, name, *variables))
                if types:
                    pairs = [f'({v} {t})' for v, t in zip(variables, types)]
                    span = Node(item[1].start, item[-2].end)
                    edits.append((span, '(' + ' '.join(pairs) + ')'))
                elif len(item) not in (4, 5):
                    raise ValueError(f'{name}: provide types for existential witnesses')
        if substitutions:
            edits.extend(references(node, substitutions))
        text = splice(self.source, node.start, node.end, edits)
        return text.replace('\n' + self.indent(node), '\n' + indent)

    def generic(self, formals, indent):
        parts = []
        for arg in formals[1:]:
            if arg.head == 'needs' and len(arg) == 4:
                need = self.signature(arg, '(contract', indent + '    ')
                parts.append(group(f'(needs {arg[1].atom}', [need], indent + '  '))
            else:
                parts.append(self.raw(arg))
        return group('(generic', parts, indent)

    def parameters(self, declaration, params, attrs):
        name = declaration[1].atom
        used = None
        modes = access(attrs.get('uses', ()))
        binders, members = [], []
        projections, renamed = {}, {}
        missing = {'read': [], 'write': []}
        for pair in params:
            if len(pair) != 2:
                raise ValueError(f'{name}: expected a parameter and its type')
            pattern, ty = pair
            key = pattern[1].atom if pattern.head == 'mut' else pattern.atom
            binder = self.raw(pattern)
            if key in (None, '_', 'result'):
                if used is None:
                    used = {n.atom.split('.')[0] for n in walk(declaration) if n.atom}
                param = fresh(used)
                if key == 'result':
                    renamed[key] = param
                    binder = f'(mut {param})' if pattern.head else param
                elif key is None and ('spec' in attrs or 'proof' in attrs or 'uses' in attrs):
                    self.project(pattern, ty, param, projections)
            else:
                param = key
            binders.append(binder)
            members.append(f'({param} {self.raw(ty)})')
            if key not in modes:
                write = any(modes.get(key) == 'write' and value.startswith(param + '.')
                            for key, value in projections.items())
                if ty.head in ('mut-ref', 'mut-slice') or write:
                    missing['write'].append(param)
                elif ty.head in ('slice', 'ref', 'array') or self.record(ty):
                    missing['read'].append(param)
        return members, binders, projections, renamed, missing

    def signature(self, declaration, head, indent):
        name = declaration[1].atom
        fn = declaration.head == 'fn'
        generic = declaration[2].head == 'generic'
        i = 2 + generic
        params, result = declaration[i:i+2]
        last = i + 1
        attrs = {}
        for item in declaration[i+2:]:
            if item.head not in ('ct', 'stack-fuel', 'intrinsic', 'uses', 'bounds', 'spec', 'proof'):
                break
            if item.head in attrs:
                raise ValueError(f'{name}: duplicate {item.head}')
            attrs[item.head] = item
            last += 1
        body = declaration[last+1:]
        if fn != bool(body) or params.atom is not None:
            raise ValueError(f'{name}: expected typed parameters and a function body')
        external = (len(body) == 1 and body[0].head == 'extern' and
                    len(body[0]) >= 2 and body[0][1].atom in self.foreign)
        members, binders, projections, renamed, missing = self.parameters(
            declaration, params, attrs)
        child = indent + '  '
        clauses = []
        if generic:
            clauses.append(self.generic(declaration[2], child))
        clauses.extend([group('(params', members, child), f'(returns {self.raw(result)})'])
        if external:
            clauses.append(self.raw(body[0]))
        if 'uses' in attrs or external or (fn and name in self.exports):
            row = []
            for part in attrs.get('uses', ())[1:]:
                if projections and part.head in ('read', 'write'):
                    roots = [renamed.get(x.atom, self.raw(x)) for x in part[1:]
                             if x.atom not in projections]
                    if roots:
                        row.append(group('(' + part.head, roots, child + '  '))
                else:
                    row.append(self.clause(part, name, renamed, child + '  '))
            row.extend(f'({mode} {" ".join(args)})' for mode, args in missing.items() if args)
            clauses.append(group('(uses', row, child))
        for attr in ('bounds', 'ct', 'stack-fuel', 'intrinsic'):
            if attr in attrs:
                clauses.append(self.clause(attrs[attr], name, {}, child))
        inputs = {**renamed, **projections}
        for clause in attrs.get('spec', ())[1:]:
            clauses.append(self.clause(clause, name, clause_names(clause, inputs), child))
        header = group(head, clauses, indent)
        if not fn:
            return header

        body_edits = []
        if renamed:
            for step in body:
                body_edits.extend(references(step, renamed))
        tail = splice(self.source, declaration[last].end, declaration.end, body_edits)
        tail = re.sub(r'^\r?\n(?=\r?\n)', '', tail)
        function = f'(fn {name} ({" ".join(binders)})'
        if len(indent) + len(function) > 88:
            function = f'(fn {name}\n{child}({" ".join(binders)})'
        lines = [header, function + tail]
        if 'proof' in attrs:
            steps = attrs['proof'][1:]
            decreases = [s for s in steps if s.head == 'decreases']
            if len(decreases) > 1:
                raise ValueError(f'{name}: duplicate proof decreases')
            ordered = decreases + [s for s in steps if s.head != 'decreases']
            tactics = [self.clause(step, name, clause_names(step, inputs), child)
                       for step in ordered]
            lines.append(group(f'(proof {name}', tactics, indent))
        return ('\n' + indent).join(lines)

    def convert(self):
        edits = []
        for decl in self.module:
            if decl.head == 'fn' and decl[1].atom not in self.paired:
                header = '(contract ' + decl[1].atom
                edits.append((decl, self.signature(decl, header, self.indent(decl))))
            elif decl.head == 'effect':
                for op in decl[2:]:
                    if op.head == 'op':
                        header = '(contract ' + op[1].atom
                        edits.append((op, self.signature(op, header, self.indent(op))))
        if '\r\n' in self.source:
            edits = [(node, text.replace('\r\n', '\n').replace('\n', '\r\n'))
                     for node, text in edits]
        return splice(self.source, 0, len(self.source), edits)


def migrate(source):
    try:
        return Migration(source).convert()
    except IndexError as exc:
        raise ValueError('incomplete declaration') from exc


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--write', action='store_true', help='update changed files in place')
    mode.add_argument('--check', action='store_true', help='exit 1 if any file would change')
    parser.add_argument('paths', nargs='+', type=Path, metavar='PATH')
    args = parser.parse_args()
    if not (args.write or args.check):
        if len(args.paths) != 1 or args.paths[0].is_dir():
            parser.error('use --check or --write for multiple files or directories')
    paths = set()
    for path in args.paths:
        if path.is_dir():
            paths.update(path.rglob('*.blade'))
        else:
            paths.add(path)
    changes = {}
    for path in sorted(paths):
        try:
            original = path.read_bytes().decode('ascii')
            updated = migrate(original)
        except (OSError, ValueError) as exc:
            parser.error(f'{path}: {exc}')
        if not (args.write or args.check):
            sys.stdout.buffer.write(updated.encode('ascii'))
            return 0
        if updated != original:
            changes[path] = updated
    # Parse every input before overwriting the first one.
    for path, text in changes.items():
        if args.write:
            path.write_bytes(text.encode('ascii'))
        print(path)
    return int(args.check and bool(changes))


if __name__ == '__main__':
    sys.exit(main())
