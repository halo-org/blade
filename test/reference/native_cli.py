"""Shared host checks for private seed builds and the native CLI."""
from contextlib import contextmanager
from itertools import permutations
import os
from pathlib import Path
import re
from statistics import median
from struct import pack
import subprocess
from tempfile import TemporaryDirectory
from time import perf_counter_ns

if not __debug__:
    raise RuntimeError('Run without -O to enable test assertions')

ROOT = Path(__file__).resolve().parents[2]


@contextmanager
def workspace(parent=None):
    with TemporaryDirectory(dir=parent) as tmp:
        yield Path(tmp)


def checked(*cmd, data=None, status=0, error=b'', timeout=8, stdout=subprocess.PIPE, **options):
    """Require an exact status and stderr. Pass error=None to inspect diagnostics separately."""
    p = subprocess.run(cmd, input=data, stdout=stdout, stderr=subprocess.PIPE, timeout=timeout, **options)
    if p.returncode != status or (error is not None and p.stderr != error):
        raise AssertionError((cmd, data and data[:80], status, p.returncode,
                              (p.stdout or b'')[:256], p.stderr[:512]))
    return p


def median_ns(samples, expected, fn, *args, **kwargs):
    """Time the call, then check each result outside the measured interval."""
    times = []
    for _ in range(samples):
        start = perf_counter_ns()
        value = fn(*args, **kwargs)
        times.append(perf_counter_ns() - start)
        assert value == expected, (fn, args[:1])
    return median(times)


def header(entry, segments=1):
    return pack('<16sHHIQQQI6H', bytes.fromhex('7f454c46020101'), 2, 62, 1,
                entry, 64, 0, 0, 64, 56, segments, 0, 0, 0)


def elf(code):
    size = 120 + len(code)
    load = pack('<II6Q', 1, 5, 0, 0x400000, 0x400000, size, size, 4096)
    return header(0x400078) + load + code


def read_exe(path):
    # One static RX segment, no writable storage. Check every header byte.
    image = path.read_bytes()
    assert os.access(path, os.X_OK) and image == elf(image[120:]), path
    return image


def forms(data):
    # For structural comparisons on already parsed files. Keep quoted text intact.
    stack = [[]]
    tokens = re.findall(r'"(?:\\.|[^"\\])*"|[()]|[^\s()"]+|"', data.decode('ascii'))
    assert '"' not in tokens, 'unclosed string'
    for atom in tokens:
        if atom == '(':
            stack.append([])
        elif atom == ')':
            assert len(stack) > 1, 'unmatched close'
            form = tuple(stack.pop())
            stack[-1].append(form)
        else:
            stack[-1].append(atom)
    assert len(stack) == 1, 'unclosed form'
    return stack[0]


class Blade:
    def __init__(self, tmp):
        work = Path(tmp) / 'cli'
        checked(ROOT / 'bootstrap.sh', work, timeout=60)
        self.exe = work / 'blade_rel'
        self.input = work / 'input.blade'
        self.reader = None

    def run(self, mode, *paths, data=None, expected=0):
        if data is not None:
            assert not paths, 'choose paths or in-memory input'
            self.input.write_bytes(data)
            paths = (self.input,)
        p = checked(self.exe, mode, *paths, status=expected, error=None, timeout=12)
        assert not expected or not p.stdout, (mode, paths, p.stdout[:250])
        return p.stdout

    def text(self, mode, *paths, data=None, expected=0):
        encoded = data.encode() if data is not None else None
        return self.run(mode, *paths, data=encoded, expected=expected).decode()

    def canonical(self, paths, core=True):
        if core:
            for mode in ('check', 'core'):
                self.run(mode, *paths)
        # check/core enforce syntax, not whitespace. Never assume otherwise.
        for path in paths:
            assert self.run('fmt', path) == path.read_bytes(), f'{path}: noncanonical bytes'

    def headers(self, path):
        if self.reader is None:
            reader = self.exe.parent / 'headers'
            reader.unlink(missing_ok=True)
            modules = [ROOT / 'compiler' / 'syntax' / f'{m}.blade' for m in ('lex', 'parse', 'fmt')]
            self.run('--internal-release', *modules, ROOT/'test/blade/compiler/headers.blade', '-o', reader)
            self.reader = reader
        with path.open('rb') as src:
            data = checked(self.reader, stdin=src, timeout=12).stdout
        (_, _, _, _, *decls), = forms(path.read_bytes())
        expected = []
        contracts = {d[1] for d in decls if d[0] == 'contract'}
        for d in decls:
            if d[0] == 'contract':
                expected.append(d)
                continue
            if d[0] == 'fn' and d[1] in contracts:
                expected.append(d[:3])
                continue
            if d[0] == 'fn':
                # Function bodies are sequences, not necessarily a (body ...)
                # slot. Retain formals, result type and header clauses only.
                end = 5 if d[2][:1] == ('generic',) else 4
                while end < len(d) and isinstance(d[end], tuple) and d[end][0] in (
                        'ct', 'stack-fuel', 'intrinsic', 'uses', 'bounds', 'spec'):
                    end += 1
                expected.append(d[:end])
            elif d[0] == 'axiom' or (d[0] == 'struct' and any(x[0] == 'inv' for x in d[2:])):
                expected.append(d)
        assert forms(data) == expected, f'{path}: header omission or implementation leak'
        return data


def check_inspection(exe, library, client):
    expected = {
        ('--describe', 'Ops.plus'): '(describe Ops.plus export (fn plus ((x u64)) u64 '
                                    '(bounds (stack 80) (steps 20))))',
        ('--callers', 'Ops.plus'): '(callers Ops.plus Cli.main)',
        ('--callers', 'Cli.main'): '(callers Cli.main)',
        ('--effects', 'Cli.main'): '(effects Cli.main (uses))',
    }
    for order in ((library, client), (client, library)):
        for args, answer in expected.items():
            out = checked(exe, 'inspect', *args, *order).stdout
            assert forms(out) == forms(answer.encode()), (args, order, out)
        # --affected must preserve input order, not traversal order.
        names = {library: ('module', 'Ops', ('export', 'plus')),
                 client: ('module', 'Cli', ('export', 'main'))}
        for target in ('Ops', 'Ops.plus'):
            out = checked(exe, 'inspect', '--affected', target, *order).stdout
            assert forms(out) == [('affected', target, *(names[f] for f in order))]


def check_edits(exe, library, client):
    # Check reported byte spans against raw CRLF input. Independently apply
    # each edit, then compare the parsed output of --index and execute it.
    expected = {(library, 'return'): (b'(+ x 7)', b'0', 0),
                (library, 'arithmetic'): (b'+', b'-', 23),
                (client, 'return'): (b'(plus 30)', b'0', 0)}
    return edit_orders(exe, (library, client), expected)


def edit_orders(exe, paths, expected):
    work = paths[0].parent
    count = 0
    for order in permutations(paths):
        rows = forms(checked(exe, 'mutate', '--all', *order).stdout)
        seen = set()
        for n, row in enumerate(rows, 1):
            kind, number, file, location, op, change = row
            assert (kind, number, file[0], location[0], change[0]) == (
                'mutation', str(n), 'file', 'at', 'replace')
            assert 1 <= int(file[1]) <= len(order)
            path = order[int(file[1]) - 1]
            before, after, status = expected[path, op]
            assert (path, op) not in seen
            seen.add((path, op))
            data = path.read_bytes()
            keyword = b'return ' if op == 'return' else b'+'
            prefix = data[:data.index(keyword)]
            line = prefix.count(b'\n') + 1
            column = len(prefix.rsplit(b'\n', 1)[-1]) + 1
            assert location == ('at', str(line), str(column)), row
            start, end = map(int, change[1:3])
            assert data[start:end] == before and change[3] == f'"{after.decode()}"'
            patched = data[:start] + after + data[end:]
            emitted = checked(exe, 'mutate', '--index', str(n), *order).stdout
            assert forms(emitted) == forms(patched), row
            candidate = work / 'mutant.blade'
            candidate.write_bytes(emitted)
            inputs = [candidate if f == path else f for f in order]
            image = work / 'mutant'
            image.unlink(missing_ok=True)
            checked(exe, 'build', '--nonfunc', *inputs, '-o', image)
            checked(exe, 'verify', image)
            assert checked(image, status=status).stdout == b'', row
            count += 1
        assert seen == expected.keys()
        for index in ('0', str(len(rows) + 1)):
            result = checked(exe, 'mutate', '--index', index, *order, status=1, error=None)
            assert not result.stdout and result.stderr.startswith(b'error[E001]:'), index
    return count


def check_diagnostics(compilers, work):
    # Compute locations from the deliberately noncanonical source, not from
    # formatted output. Refusing a file must not leave an executable behind.
    path = work / 'bad input.blade'
    out = work / 'refused'
    cases = ((b'123q', 3, 3), (b'unknown', 12, 0), (b'false', 21, 0))

    def check(prefix, value, code, delta):
        path.write_bytes(prefix + value + b')))\n')
        line = prefix.count(b'\n') + 1
        column = len(prefix) + delta - prefix.rfind(b'\n')
        where = f'  --> {path}:{line}:{column}'.encode()
        errors = set()
        for exe in compilers:
            p = checked(exe, 'build', path, '-o', out, status=code, error=None)
            assert not p.stdout and not out.exists()
            assert p.stderr.startswith(f'error[E{code:03}]:'.encode()), p.stderr
            assert p.stderr.splitlines()[1] == where, p.stderr[:200]
            errors.add(p.stderr)
        assert len(errors) == 1

    head = b'(module Bad (export main) (import)\r\n  (contract main (params) (returns u64) (uses))\r\n  (fn main ()'
    tail = b'    (return '
    for case in cases:
        check(head + b'\r\n' + tail, *case)

    # Move the failing byte over a page, alternating long and short columns.
    count = 0
    for offset in (4095, 4096, 4097, 8191, 8192, 8193):
        for value, code, delta in cases:
            for gap in (b' ', b'\r\n'):
                start = head + b'\n'
                spaces = offset - len(start + gap + tail) - delta
                prefix = start + b' ' * spaces + gap + tail
                assert len(prefix) + delta == offset
                check(prefix, value, code, delta)
                count += 1
    print(f'native_cli_page_diagnostics={count}')


def check_arity_spans(compilers, work):
    # Changing the source order must not swap the call and declaration
    # spans. Fuse the call head across a CRLF, vary both line numbers
    # and check the full underline of each identifier independently.
    library, client = work / 'arity ops.blade', work / 'arity call.blade'
    out = work / 'arity output'
    cases = 0
    for n in (1, 7, 8, 9, 15, 16, 17, 31, 32, 33):
        name = 'f' + 'x' * (n - 1)
        lib_line, call_line = n + 1, 40 - n
        library.write_text(f'(module Ops (export {name}) (import) '
                           f'(contract {name} (params (x u64)) (returns u64) (uses))' +
                           '\r\n' * (lib_line - 1) + f'  (fn {name} (x) (return x)))')
        for count in (0, 2, 5):
            client.write_text('(module Cli (export main) (import Ops) (contract main (params) (returns u64) (uses)) '
                              '(fn main () (return (' +
                              '\r\n' * (call_line - 1) + '    ' + name + ' 1' * count + '))))')
            errors = set()
            for exe in compilers:
                for order in ((library, client), (client, library)):
                    p = checked(exe, 'build', *order, '-o', out, status=34, error=None)
                    assert not p.stdout and not out.exists()
                    errors.add(p.stderr)
                    cases += 1
            assert len(errors) == 1
            lines = errors.pop().decode().splitlines()
            assert lines[0] == (f"error[E034]: wrong number of arguments in call to '{name}': "
                                f'expected 1, found {count}'), lines
            assert lines[1] == f'  --> {client}:{call_line}:5'
            assert f'  ::: {library}:{lib_line}:7' in lines
            assert any(line.endswith('|     ' + '^' * n + ' mismatched argument count here')
                       for line in lines), lines
            assert any(line.endswith('|       ' + '-' * n + ' declaration expects a different count')
                       for line in lines), lines
    assert cases == 120
    print(f'native_cli_arity_spans={cases}')


def check_chain(compilers, library):
    # Put an adapter between the original caller and callee. Callers are
    # direct edges, but affected modules are a transitive, ordered subset.
    work = library.parent
    adapter, root = work / 'lift ops.blade', work / 'root cli.blade'
    prefix = (b'(module Lift (export bump) (import Ops)\r\n'
              b' (contract bump (params (x u64)) (returns u64) (uses) (bounds (stack 192) (steps 128))) '
              b'(fn bump (x)\r\n'
              b'    (return ')
    adapter.write_bytes(prefix + b'(+ (plus x) 11))))\r\n')
    root.write_bytes(b'(module Cli (export main) (import Lift)\n\n'
                     b'  (contract main (params) (returns u64) (uses) (bounds (stack 512) (steps 512))) '
                     b'(fn main () (return (bump 30))))\n')
    names = {library: ('module', 'Ops', ('export', 'plus')),
             adapter: ('module', 'Lift', ('export', 'bump')),
             root: ('module', 'Cli', ('export', 'main'))}
    paths = tuple(names)
    queries = edits = rejected = 0
    for exe in compilers:
        for order in permutations(paths):
            for i, path in enumerate(paths):
                _, module, (_, fn) = names[path]
                target = f'{module}.{fn}'
                incoming = [('Lift.bump',), ('Cli.main',), ()][i]
                callers = checked(exe, 'inspect', '--callers', target, *order)
                assert forms(callers.stdout) == [('callers', target, *incoming)]
                for name in (module, target):
                    affected = checked(exe, 'inspect', '--affected', name, *order)
                    expected = [names[p] for p in order if p in paths[i:]]
                    assert forms(affected.stdout) == [('affected', name, *expected)]
                queries += 3
        edits += edit_orders(exe, paths, {
            (library, 'return'): (b'(+ x 7)', b'0', 11),
            (library, 'arithmetic'): (b'+', b'-', 34),
            (adapter, 'return'): (b'(+ (plus x) 11)', b'0', 0),
            (adapter, 'arithmetic'): (b'+', b'-', 26),
            (root, 'return'): (b'(bump 30)', b'0', 0)})

    # The offending module moves, but its diagnostic and raw byte column
    # must not vary with discovery order or the compiler used to build it.
    out = work / 'refused'
    for value, code, offset in [(b'123q', 3, 3), (b'0xGG', 3, 2), (b'01', 3, 0),
                                (b'unknown', 12, 0), (b'18446744073709551616', 14, 0),
                                (b'false', 21, 0), (b'(plus false)', 21, 6), (b'(plus)', 34, 1)]:
        adapter.write_bytes(prefix + value + b')))\r\n')
        where = f'{adapter}:3:{len(prefix.splitlines()[-1]) + 1 + offset}'.encode()
        errors = set()
        for order in permutations(paths):
            for exe in compilers:
                result = checked(exe, 'build', *order, '-o', out, status=code, error=None)
                assert not result.stdout and not out.exists()
                assert result.stderr.startswith(f'error[E{code:03}]:'.encode()), result.stderr
                assert result.stderr.splitlines()[1].strip() == b'--> ' + where, result.stderr
                errors.add(result.stderr)
                rejected += 1
        assert len(errors) == 1, errors
    assert (queries, edits, rejected) == (108, 60, 96)
    print(f'cli_chain_queries={queries} cli_chain_edits={edits} cli_chain_diagnostics={rejected}')


def check_diamond(cli, compilers, library):
    # Two siblings share a leaf. Both must appear as callers, while the
    # root reached through both paths must appear only once in --affected.
    work = library.parent
    left, right, root = (work / f'{name} input.blade' for name in ('left', 'right', 'top'))
    paths = (library, left, right, root)
    exports = dict(zip(paths, [('Ops', 'plus'), ('Left', 'raisea'), ('Right', 'raiseb'),
                               ('Top', 'main')], strict=True))
    for path, n in [(left, 5), (right, 11)]:
        module, fn = exports[path]
        path.write_bytes(f'(module {module} (export {fn}) (import Ops)\r\n'
                         f' (contract {fn} (params (x u64)) (returns u64) (uses) (bounds (stack 192) (steps 128))) '
                         f'(fn {fn} (x)\r\n'
                         f'    (return (+ (plus x) {n}))))\r\n'.encode())
    root.write_bytes(b'(module Top (export main) (import Left Right)\r\n'
                     b'  (contract main (params) (returns u64) (uses) (bounds (stack 512) (steps 512))) '
                     b'(fn main ()\r\n'
                     b'    (return (+ (raisea 40) (raiseb 20)))))\r\n')
    incoming = {library: {left, right}, left: {root}, right: {root}, root: set()}
    names = {p: ('module', m, ('export', f)) for p, (m, f) in exports.items()}
    edits = {
        (library, 'return'): (b'(+ x 7)', b'0', 16),
        (library, 'arithmetic'): (b'+', b'-', 62),
        (left, 'return'): (b'(+ (plus x) 5)', b'0', 38),
        (left, 'arithmetic'): (b'+', b'-', 80),
        (right, 'return'): (b'(+ (plus x) 11)', b'0', 52),
        (right, 'arithmetic'): (b'+', b'-', 68),
        (root, 'return'): (b'(+ (raisea 40) (raiseb 20))', b'0', 0),
        (root, 'arithmetic'): (b'+', b'-', 14),
    }
    queries = mutations = rejected = 0
    image = work / 'diamond'
    for exe in compilers:
        for order in permutations(paths):
            image.unlink(missing_ok=True)
            checked(exe, 'build', '--nonfunc', *order, '-o', image)
            assert checked(image, status=90).stdout == b''
            for path, (module, fn) in exports.items():
                target = f'{module}.{fn}'
                direct = ['.'.join(exports[p]) for p in order if p in incoming[path]]
                out = checked(exe, 'inspect', '--callers', target, *order).stdout
                assert forms(out) == [('callers', target, *direct)], (order, out)
                affected = {path, root} | incoming[path]
                for name in (target, module):
                    expected = [names[p] for p in order if p in affected]
                    out = checked(exe, 'inspect', '--affected', name, *order).stdout
                    assert forms(out) == [('affected', name, *expected)], (order, out)
                queries += 3
        mutations += edit_orders(exe, paths, edits)

    # Every reported edit changes only the body and leaves the parsed
    # public header byte-identical. A bound is part of the header instead.
    for path in paths:
        original = path.read_bytes()
        baseline = cli.headers(path)
        for op in ('arithmetic', 'return'):
            before, after, _ = edits[path, op]
            assert original.count(before) == 1
            cli.input.write_bytes(original.replace(before, after))
            assert cli.headers(cli.input) == baseline
        cli.input.write_bytes(re.sub(rb'\(steps \d+\)', b'(steps 777)', original))
        assert cli.headers(cli.input) != baseline

    # Break the call to the second sibling. The name and expression errors
    # start at different byte columns despite the shared CRLF line prefix.
    original = root.read_bytes()
    prefix, tail = original.split(b'(raiseb 20)')
    image.unlink()
    for text, code, offset in [(b'(unknown 20)', 12, 1), (b'(raiseb 2q)', 3, 9),
                               (b'(raiseb false)', 21, 8), (b'(raiseb)', 31, 1)]:
        root.write_bytes(prefix + text + tail)
        line = prefix.count(b'\n') + 1
        col = len(prefix.rsplit(b'\n', 1)[-1]) + offset + 1
        where = f'--> {root}:{line}:{col}'.encode()
        errors = set()
        for exe in compilers:
            for order in permutations(paths):
                p = checked(exe, 'build', *order, '-o', image, status=code, error=None)
                assert not p.stdout and not image.exists()
                assert p.stderr.startswith(f'error[E{code:03}]:'.encode()), p.stderr
                assert p.stderr.splitlines()[1].strip() == where, p.stderr
                errors.add(p.stderr)
                rejected += 1
        assert len(errors) == 1
    assert (queries, mutations, rejected) == (576, 384, 192)
    print(f'cli_diamond_queries={queries} cli_diamond_edits={mutations} '
          f'cli_diamond_diagnostics={rejected} cli_diamond_header_checks=12')


def check_graphs(compilers, work):
    # The same files take turns as shared ancestors, disconnected leaves
    # and intermediate nodes. File order determines only the result order.
    graphs = [
        ((), (), (0,), (1, 2), (2, 3), (3, 4)),
        ((), (0,), (0,), (0,), (1, 2, 3), (0, 4)),
        ((), (0,), (1,), (), (3,), (3, 4)),
    ]
    paths = [work / f'graph node {i}.blade' for i in range(6)]
    mods = ['Leaf', 'East', 'West', 'North', 'South', 'Root']
    functions = ['zero', 'one', 'two', 'three', 'four', 'main']
    names = [('module', m, ('export', f)) for m, f in zip(mods, functions, strict=True)]
    targets = [f'{m}.{f}' for m, f in zip(mods, functions, strict=True)]
    image = work / 'graph result'
    queries = builds = 0
    for parents in graphs:
        values, ancestors = [], []
        for i, deps in enumerate(parents):
            # Evaluate in dependency order, independent of CLI traversal.
            values.append(i + 1 + sum(values[d] for d in deps))
            ancestors.append({i}.union(*(ancestors[d] for d in deps)))
            imports = ' '.join(mods[d] for d in deps)
            calls = ' '.join(f'({functions[d]})' for d in deps)
            expr = f'(+ {i + 1} {calls})' if deps else str(i + 1)
            paths[i].write_text(
                f'(module {mods[i]} (export {functions[i]}) (import {imports})\r\n'
                f'  (contract {functions[i]} (params) (returns u64) (uses) (bounds (stack {128 << i}) '
                f'(steps {64 << (2 * i)}))) (fn {functions[i]} () (return {expr})))\r\n')
        for direction in (1, -1):
            for start in range(6):
                order = [(start + direction * i) % 6 for i in range(6)]
                inputs = [paths[i] for i in order]
                images = []
                for exe in compilers:
                    image.unlink(missing_ok=True)
                    checked(exe, 'build', '--nonfunc', *inputs, '-o', image)
                    checked(exe, 'verify', image)
                    assert not checked(image, status=values[-1]).stdout
                    images.append(image.read_bytes())
                    builds += 1
                    for i, target in enumerate(targets):
                        direct = [targets[j] for j in order if i in parents[j]]
                        transitive = [names[j] for j in order if i in ancestors[j]]
                        out = checked(exe, 'inspect', '--callers', target, *inputs)
                        assert forms(out.stdout) == [('callers', target, *direct)], out.stdout
                        for name in (target, mods[i]):
                            out = checked(exe, 'inspect', '--affected', name, *inputs)
                            assert forms(out.stdout) == [('affected', name, *transitive)], out.stdout
                        queries += 3
                assert images[0] == images[1], (parents, order)
    assert (queries, builds) == (1296, 72)
    print(f'cli_graph_queries={queries} cli_graph_builds={builds}')


def check_contract_graph(compilers, work):
    # An unused import affects module queries but not function queries.
    # A private helper is a direct caller, and two calls are still one edge.
    cases = {
        'Leaf': [('seed', 128, 64, '7', 7), ('spare', 128, 64, '11', 11)],
        'Lift': [('inc', 256, 192, '(+ (seed) 1)', 8), ('value', 384, 480, '(+ (inc) (inc))', 16)],
        'More': [('unused', 128, 64, '1', 1)],
        'Root': [('main', 512, 640, '(+ (value) 9)', 25)],
    }
    imports = {'Leaf': '', 'Lift': 'Leaf', 'More': 'Leaf', 'Root': 'Lift More'}
    paths, reports, exports = {}, {}, {}
    for module, functions in cases.items():
        names = tuple(f[0] for f in functions if f[0] != 'inc')
        exports[module] = ('module', module, ('export', *names))
        source = f"(module {module} (export {' '.join(names)}) (import {imports[module]})"
        lines = []
        for fn, stack, steps, expr, answer in functions:
            source += (f'\r\n (contract {fn} (params) (returns u64) (uses) (bounds (stack {stack}) (steps {steps})) '
                       f'(ensures (== result {answer}))) (fn {fn} () {expr})')
            visibility = 'export' if fn in names else 'private'
            lines += [f'{visibility} fn {module}.{fn}', f'  bounds [proved] (stack {stack})',
                      f'  bounds [proved] (steps {steps})', f'  ensures [proved] (== result {answer})']
        paths[module] = work / f'contract {module}.blade'
        paths[module].write_bytes((source + ')\r\n').encode())
        reports[module] = '\n'.join(lines) + '\n'

    affected = {'Leaf': set(cases), 'Leaf.seed': {'Leaf', 'Lift', 'Root'}, 'Leaf.spare': {'Leaf'},
                'More': {'More', 'Root'}, 'More.unused': {'More'}, 'Lift.inc': {'Lift', 'Root'}}
    callers = {'Lift.inc': ('Lift.value',), 'Leaf.seed': ('Lift.inc',), 'More.unused': ()}
    summary = ('proved_clauses=6 unproved_clauses=0 unproved_export_clauses=0 '
               'proved_bounds=12 unproved_bounds=0\n')
    image = work / 'contract graph'
    damaged = work / 'truncated graph'
    queries = audits = verified = rejected = 0
    for order in permutations(cases):
        files = [paths[m] for m in order]
        report = ''.join(reports[m] for m in order) + summary
        for compiler in compilers:
            for target, modules in affected.items():
                visible = exports
                if target.startswith('Leaf.'):
                    # Only the queried export of Leaf is affected.
                    fn = target.split('.')[1]
                    visible = exports | {'Leaf': ('module', 'Leaf', ('export', fn))}
                expected = [visible[m] for m in order if m in modules]
                out = checked(compiler, 'inspect', '--affected', target, *files)
                assert forms(out.stdout) == [('affected', target, *expected)], out.stdout
                queries += 1
            for target, direct in callers.items():
                out = checked(compiler, 'inspect', '--callers', target, *files)
                assert forms(out.stdout) == [('callers', target, *direct)], out.stdout
                queries += 1
            for flag in ('--status', '--strict'):
                out = checked(compiler, 'audit', flag, '--nonfunc', *files)
                assert out.stdout == report.encode(), out.stdout
                audits += 1
            image.unlink(missing_ok=True)
            checked(compiler, 'build', '--nonfunc', *files, '-o', image)
            assert not checked(image, status=25).stdout
            damaged.write_bytes(image.read_bytes()[:-1])
            for verifier in compilers:
                assert not checked(verifier, 'verify', image).stdout
                p = checked(verifier, 'verify', damaged, status=8, error=None)
                assert not p.stdout and p.stderr.startswith(b'error[E008]:') and b'BLADETV1' in p.stderr
                verified += 1

        # Even an uncalled export has proof obligations. Neither audit
        # mode nor checked build may silently ignore its false postcondition.
        path = paths['Leaf']
        original = path.read_bytes()
        path.write_bytes(original.replace(b'result 11', b'result 12'))
        image.unlink()
        column = original.splitlines()[2].index(b'==') + 1
        for compiler in compilers:
            for cmd in [('audit', '--status', '--nonfunc', *files),
                        ('audit', '--strict', '--nonfunc', *files),
                        ('build', '--nonfunc', *files, '-o', image)]:
                p = checked(compiler, *cmd, status=6, error=None)
                assert not p.stdout and not image.exists()
                assert p.stderr.decode().splitlines()[:2] == [
                    'Unproved VC: ensures spare: ==', f'  --> {path}:3:{column}'], p.stderr
                rejected += 1
        path.write_bytes(original)
    assert (queries, audits, verified, rejected) == (432, 96, 96, 144)
    print(f'contract_queries={queries} exact_audits={audits} verify_pairs={verified} '
          f'false_contract_rejections={rejected}')


def check_headers(cli):
    for path in sorted((ROOT / 'grammar/examples').glob('*.blade')):
        assert cli.headers(path)
    # Invariants may follow layout information; ordinary records are not
    # exported by the header reader. A proof/body change must be invisible.
    source = b"""(module Headers (export) (import)
      (struct Plain (x u64))
      (struct Pair (open-record) (layout 16 8) (inv (<= self.a self.b))
        (a u64 0) (b u64 8))
      (contract id (generic T) (params (arg T)) (returns T))
      (fn id (arg) arg)
      (contract answer (params) (returns u64) (bounds (stack 64) (steps 32))
        (ensures (<= result 10)))
      (fn answer () (let x 5) (return (+ x 1)))
      (proof answer (show true)))"""
    cli.input.write_bytes(source)
    baseline = cli.headers(cli.input)
    assert b'Pair' in baseline and b'Plain' not in baseline
    cli.input.write_bytes(source.replace(b'(show true)', b'(by fresh)').replace(b'(+ x 1)', b'x'))
    assert cli.headers(cli.input) == baseline
    cli.input.write_bytes(source.replace(b'result 10', b'result 11'))
    assert cli.headers(cli.input) != baseline


def check_cli(cli):
    work = cli.exe.parent
    library, client = work / 'math ops.blade', work / 'use ops.blade'
    library.write_bytes(b'(module Ops (export plus) (import)\r\n'
                        b'  (contract plus (params (x u64)) (returns u64) (uses) (bounds (stack 80) (steps 20))) '
                        b'(fn plus (x) (return (+ x 7))))\r\n')
    client.write_bytes(b'(module Cli (export main) (import Ops)\r\n'
                       b'  (contract main (params) (returns u64) (uses) (bounds (stack 256) (steps 256))) '
                       b'(fn main () (return (plus 30))))\r\n')
    compilers = (work / 'blade1', cli.exe)
    for exe in compilers:
        for path in (library, client):
            formatted = checked(exe, 'fmt', path).stdout
            assert forms(formatted) == forms(path.read_bytes())
            assert formatted == cli.run('fmt', data=formatted)
        image = work / 'native program'
        image.unlink(missing_ok=True)
        checked(exe, 'build', '--nonfunc', library, client, '-o', image)
        for verifier in compilers:
            checked(verifier, 'verify', image)
        assert checked(image, status=37).stdout == b''
        check_inspection(exe, library, client)
        check_edits(exe, library, client)
    check_diagnostics(compilers, work)
    check_arity_spans(compilers, work)
    check_chain(compilers, library)
    check_diamond(cli, compilers, library)
    check_graphs(compilers, work)
    check_contract_graph(compilers, work)
    check_headers(cli)
    print('native_cli: 2 compilers, 24 queries, 12 edits, 6 diagnostic and 8 header checks')


if __name__ == '__main__':
    with workspace() as directory:
        check_cli(Blade(directory))
