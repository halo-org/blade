"""Migrate Blade modules to separate contracts, bodies and named proofs.

Print one module by default. Use --check to report pending migrations or
--write to replace files. Directories include .blade files recursively;
list other source files (such as .derive inputs) explicitly.

Pass a program and its dependencies together to migrate exported helper
contracts and propagate Linux and trust requirements. Only unambiguous
imports in this batch participate. Existing canonical declarations are
not rewritten. Loan types, including writable refs, are preserved verbatim.
Check the result with the compiler. In particular, review local shared
refs used for mutation, returned borrows and nested calls during a loan.
"""

import argparse
from collections import defaultdict, deque
from dataclasses import dataclass
from pathlib import Path
import re
import sys


# Keep offsets into the source. In particular, embedded fixture sources are
# string literals, not declarations, and local fn and handler op stay typed.
TOKEN = re.compile(r'''[ \t\r\n]+|[()]|"(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*'|[^() \t\r\n"']+''')


@dataclass(slots=True)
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
    ('DirectContext', 'marked-input', 'j'): ('u64',),
    ('DirectContext', 'declare-file', 'd'): ('u32',),
    ('DirectContext', 'bind-globals', 'key', 'head', 'link'): ('u32', 'u32', 'u32'),
    ('DirectContext', 'representation', 'd'): ('u64',),
    ('DirectContext', 'dotted-parts', 'a', 'b', 'text', 'n'): ('u64', 'u64', '(slice u8)', 'u64'),
    ('DirectContext', 'constant-rhs', 'd', 't'): ('u64', 'u32'),
    ('DirectAudit', 'public-view', 'd'): ('u64',),
    ('Diag', 'validate-attributes', 'label'): ('(slice u8)',),
    ('Mir', 'lower', 'src', 'checked'): ('(slice u8)', '(slice Fact)'),
}


SCALARS = {'u8', 'u16', 'u32', 'u64', 'i8', 'i16', 'i32', 'i64', 'bool', 'unit', 'f32', 'never'}
ATTRIBUTES = {'ct', 'stack-fuel', 'intrinsic', 'uses', 'bounds', 'spec', 'proof'}


# DirectContext.ambient, after resolving local and imported callables.
LINUX = {'clock_gettime', 'argc', 'argv', 'read', 'write', 'openat', 'close',
         'exit-group', 'mmap'}


def ambient(name):
    return name in LINUX or (len(name) == 8 and name.startswith('syscall'))


def qualified(owner, label):
    if not label:
        raise ValueError('expected an axiom name after trust')
    return label if '.' in label else owner + '.' + label


def uses_of(owner, parts):
    """Identity of ambient permissions, independent of the local spelling."""
    for part in parts:
        if part.atom == 'linux':
            yield 'linux'
        if part.head == 'trust':
            for label in part[1:]:
                yield qualified(owner, label.atom)


def calls(node, hidden=()):
    """Expression heads only: binders, type names and proof terms are not calls."""
    if not node or node.head in ('spec', 'proof', 'invariant', 'decreases'):
        return
    if node.head == 'fn':
        yield from calls(node[-1], hidden)
    elif node.head == 'with' and any(op.head == 'op' for op in node[2:]):
        for op in node[2:]:
            if op.head == 'op':
                yield from body_calls(op[4:], set(hidden))
    else:
        if node.head and node.head not in hidden:
            yield node.head
        start = 2 if node.head in ('let', 'mut', 'case', 'type', 'forall', 'exists') else 1
        for child in node[start:]:
            yield from calls(child, hidden)


def body_calls(body, hidden):
    for step in body:
        if step.head == 'fn' and step[1].atom:
            hidden.add(step[1].atom)
        yield from calls(step, hidden)
        if step.head == 'let' and step[2].head == 'fn':
            hidden.add(step[1].atom)


def public_dependencies(decl):
    """The signature, unlike the body, is part of the caller's public view."""
    if decl.head == 'instance' or (decl.head == 'contract' and decl[2].atom):
        yield decl[2].atom
    if decl.head == 'effect':
        for op in decl[2:]:
            yield from public_dependencies(op)
        return
    hidden = {'self'}
    for part in decl:
        if part.head == 'generic':
            for need in part[1:]:
                if need.head == 'needs':
                    hidden.add(need[1].atom)
                    if need[2].head == 'contract':
                        yield from public_dependencies(need[2])
                    elif need[2].head:
                        yield need[2].head
        elif part.head == 'spec':
            for clause in part[1:]:
                for expression in clause[1:]:
                    yield from calls(expression, hidden)
        elif part.head in ('requires', 'ensures'):
            for expression in part[1:]:
                yield from calls(expression, hidden)


def bindings(imports, local, *, reusable=False):
    # Independent fixtures may share a module name. Never merge their
    # authority. Only a unique, imported export supplies a binding.
    candidates = defaultdict(list)
    for module in imports:
        for key in module.reusable if reusable else module.exports:
            candidates[key].append((module, key))
            candidates[module.name + '.' + key].append((module, key))
    result = {k: v[0] for k, v in candidates.items() if len(v) == 1}
    for key in local.contracts if reusable else local.locals:
        result[key] = result[local.name + '.' + key] = local, key
    return result


def link(modules):
    """Propagate declared trust and Linux use back through the batch's call graph."""
    providers = defaultdict(list)
    for module in modules:
        providers[module.name].append(module)
    callers = defaultdict(set)
    pending = deque()
    for module in modules:
        imports = [m for name in module.imports for m in providers[name]]
        module.scope = bindings(imports, module)
        module.bases = bindings(imports, module, reusable=True)
        for name, decl in module.functions.items():
            required, calls = module.requirements(name, decl)
            for call in calls:
                if call in module.scope:
                    callers[module.scope[call]].add((module, name))
                elif ambient(call):
                    required.add('linux')
            module.caps[name] = required
            if required:
                pending.append((module, name))
    while pending:
        callee = pending.popleft()
        owner, key = callee
        labels = owner.caps[key]
        for module, name in callers[callee]:
            if not labels <= module.caps[name]:
                module.caps[name].update(labels)
                pending.append((module, name))


class Migration:
    def __init__(self, source):
        self.source = source
        self.module = parse(source)
        if len(self.module) < 5 or not {'import', 'export'} <= {d.head for d in self.module}:
            raise ValueError('incomplete module header')
        self.name = self.module[1].atom
        self.foreign = {d[1].atom for d in self.module if d.head == 'axiom' and
                        any(x.head in ('extern', 'callback') for x in d[2:])}
        self.records = {d[1].atom: [member for member in d[2:] if member.head not in
                                    ('open-record', 'layout', 'inv', 'generic')]
                        for d in self.module if d.head == 'struct'}
        self.aliases = {d[1].atom: d[2].atom for d in self.module if d.head in ('type', 'instance')}

        self.imports = next(names(d) for d in self.module if d.head == 'import')
        exports = next(d for d in self.module if d.head == 'export')
        self.exports = names(exports) - {None}
        self.reusable = {item[1].atom for item in exports[1:] if item.head == 'contract'}
        self.public = self.exports | self.reusable
        self.locals = {d[1].atom: d for d in self.module
                       if d.head in ('fn', 'instance', 'effect', 'struct', 'enum', 'type')}
        self.functions = {key: d for key, d in self.locals.items() if d.head in ('fn', 'instance')}
        self.contracts = {d[1].atom: d for d in self.module if d.head == 'contract'}
        self.proofs = {d[1].atom: d for d in self.module if d.head == 'proof'}
        self.scope = None
        self.bases = None
        self.caps = {}
        self.expose_helpers()

    def expose_helpers(self):
        """Mark dependencies of public specifications, not implementation calls."""
        pending = list(self.public)
        while pending:
            name = pending.pop()
            decl = self.contracts.get(name) or self.locals.get(name)
            if not decl:
                continue
            for callee in public_dependencies(decl):
                target = callee.removeprefix(self.name + '.')
                if target in self.public:
                    continue
                if target in self.functions or target in self.contracts:
                    self.public.add(target)
                    pending.append(target)

    def requirements(self, name, decl):
        if decl.head == 'instance':
            return set(), {decl[2].atom}
        sig = self.contracts.get(name, decl)
        owner = self
        if sig.head == 'contract' and sig[2].atom in self.bases:
            owner, base = self.bases[sig[2].atom]
            sig = owner.contracts[base]
        row = next((x for x in sig if x.head == 'uses'), ())
        required = set(uses_of(owner.name, row))
        proof = self.proofs.get(name) or next((x for x in decl if x.head == 'proof'), ())
        for step in proof:
            if step.head == 'by' and step[1].atom == 'trust':
                required.update(qualified(self.name, label.atom) for label in step[2:])
        if sig is decl:
            start = 4 + (decl[2].head == 'generic')
            while start < len(decl) and decl[start].head in ATTRIBUTES:
                start += 1
        else:
            start = 3
        hidden = set()
        if sig[2].head == 'generic':
            hidden.update(need[1].atom for need in sig[2] if need.head == 'needs')
        return required, body_calls(decl[start:], hidden)

    def resolve_type(self, ty):
        key = ty[1].atom if ty.head in ('ref', 'mut-ref') else ty.atom
        module = self
        seen = set()
        while key in module.scope:
            module, key = module.scope[key]
            if (module, key) in seen:
                break
            seen.add((module, key))
            if key not in module.aliases:
                return module, module.locals.get(key)
            key = module.aliases[key]
        return self, None

    def raw(self, node):
        return self.source[node.start:node.end]

    def indent(self, node):
        line = self.source.rfind('\n', 0, node.start) + 1
        return re.match(r'[ \t]*', self.source[line:node.start])[0]

    def project(self, pattern, ty, root, projections):
        if pattern.head == 'mut':
            pattern = pattern[1]
        if pattern.atom:
            if pattern.atom != '_':
                projections[pattern.atom] = root
            return
        owner, decl = self.resolve_type(ty)
        fields = owner.records.get(decl[1].atom) if decl else None
        if fields is None or len(pattern) != len(fields):
            raise ValueError(f'cannot resolve fields of {self.raw(ty)} in a clause')
        for part, field in zip(pattern, fields):
            owner.project(part, field[1], f'{root}.{field.head}', projections)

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
        variables = names(declaration[2]) if declaration[2].head == 'generic' else set()
        binders, members = [], []
        projections, renamed = {}, {}
        removed = set()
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
            _, decl = self.resolve_type(ty)
            aggregate = (ty.atom and ty.atom not in variables and decl
                         and decl.head in ('struct', 'enum'))
            mode = modes.get(key)
            if ty.atom in SCALARS or (aggregate and decl.head == 'enum'
                                      and not any(len(v) == 3 for v in decl[3:])):
                # A tag-only enum has scalar representation, not a loan.
                if mode:
                    removed.add(key)
            elif ty.head in ('mut-ref', 'mut-slice') and mode != 'write':
                removed.add(key)
                missing['write'].append(param)
            elif aggregate and mode != 'read':
                # Copying a record is a read. Nested loans still carry their own
                # permissions. Keep explicit write on refs and fixed-size arrays.
                removed.add(key)
                missing['read'].append(param)
            elif not mode and ty.head in ('slice', 'ref', 'array', 'vec'):
                write = ty.head == 'ref' and any(
                    modes.get(name) == 'write' and path.startswith(param + '.')
                    for name, path in projections.items())
                missing['write' if write else 'read'].append(param)
        return members, binders, projections, renamed, missing, removed

    def signature(self, declaration, head, indent):
        name = declaration[1].atom
        fn = declaration.head == 'fn'
        generic = declaration[2].head == 'generic'
        i = 2 + generic
        params, result = declaration[i:i+2]
        last = i + 1
        attrs = {}
        for item in declaration[i+2:]:
            if item.head not in ATTRIBUTES:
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
        members, binders, projections, renamed, missing, removed = self.parameters(
            declaration, params, attrs)
        child = indent + '  '
        clauses = []
        if generic:
            clauses.append(self.generic(declaration[2], child))
        clauses.extend([group('(params', members, child), f'(returns {self.raw(result)})'])
        if external:
            clauses.append(self.raw(body[0]))
        if 'uses' in attrs or external or (fn and name in self.public):
            row = []
            if fn:
                extra = self.caps[name] - set(uses_of(self.name, attrs.get('uses', ())))
                if 'linux' in extra:
                    row.append('linux')
                    extra.remove('linux')
                if extra:
                    row.append('(trust ' + ' '.join(sorted(extra)) + ')')
            for part in attrs.get('uses', ())[1:]:
                if (projections or removed) and part.head in ('read', 'write'):
                    roots = [renamed.get(x.atom, self.raw(x)) for x in part[1:]
                             if x.atom not in projections and x.atom not in removed]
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
        if self.scope is None:
            link([self])
        edits = []
        for decl in self.module:
            if decl.head == 'fn' and decl[1].atom not in self.contracts:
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
    modules = {}
    changes = {}
    try:
        for path in sorted(paths):
            modules[path] = Migration(path.read_bytes().decode('ascii'))
        link(modules.values())
        for path, module in modules.items():
            updated = module.convert()
            if not (args.write or args.check):
                sys.stdout.buffer.write(updated.encode('ascii'))
                return 0
            if updated != module.source:
                changes[path] = updated
    except (OSError, ValueError, IndexError, StopIteration) as exc:
        parser.error(f'{path}: {exc or "incomplete declaration"}')
    # Parse every input before overwriting the first one.
    for path, text in changes.items():
        if args.write:
            path.write_bytes(text.encode('ascii'))
        print(path)
    return int(args.check and bool(changes))


if __name__ == '__main__':
    sys.exit(main())
