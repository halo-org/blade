"""Validate canonical S1, then run its benchmark bodies against full ref_c workloads.

This test-only lowering covers the corpus's executable subset, not proof checking.
Both runs use SplitMix64 and fold from bench.h. Their inputs and workspace
arrays are independently populated and compared byte for byte.
"""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
TOOL = HERE.parents[1] / 'grammar/tool'
REF = HERE.parent / 'ref_c'
FILES = 'quicksort sha256 byte_scan sexpr_parse btree_ops simd_dot sat_tiny mini_compile'.split()


def read(src):
    # Only called on input already validated by the grammar tool.
    stack = [[]]
    for tok in re.findall(r'"(?:[^"\\]|\\.)*"|[()]|[^()\s]+', src):
        if tok == '(':
            stack.append([])
        elif tok == ')':
            item = stack.pop()
            stack[-1].append(item)
        else:
            stack[-1].append(tok)
    [module], = stack
    return module


def decl(t, name):
    if isinstance(t, str):
        return ('void' if t == 'unit' else t) + ' ' + name
    if t[0] == 'array':
        return decl(t[1], f'{name}[{t[2]}]')
    if t == ['vec', 'f32', '8']:
        return 'f32x8 ' + name
    if t[0] in ('ref', 'slice', 'mut-slice'):
        return ('const ' if t[0] == 'slice' else '') + decl(t[1], '*' + name)
    raise ValueError(t)


class Evaluator:
    def __init__(self, module):
        self.imports = module[3][1:]
        self.functions = {d[1] for d in module[4:] if d[0] == 'fn'}

    def expr(self, x):
        if isinstance(x, str):
            return x
        op, *args = x
        a = [self.expr(v) for v in args]
        if op in '+ - * / % ^ & | << >> < <= > >= == != and or'.split():
            op = {'and': '&&', 'or': '||'}.get(op, op)
            return f'({a[0]} {op} {a[1]})'
        if op in ('u8', 'u32', 'u64', 'i32', 'f32'):
            return f'(({op})({a[0]}))'
        if op == 'not':
            return f'(!{a[0]})'
        if op == 'select':
            return f'({a[0]} ? {a[1]} : {a[2]})'
        if op == 'at':
            return f'{a[0]}[{a[1]}]'
        if op == 'ref':
            return f'(&{a[0]})'
        if op == 'field':
            return f'{a[0]}->{a[1]}'
        if op == 'window':
            return f'({a[0]} + {a[1]})'
        if op == 'items':
            return '{' + ','.join(a) + '}'
        if op == 'add32':
            return '((u32)(' + ' + '.join(a) + '))'
        if op in self.functions:
            op = 's1_' + op
        elif op not in self.imports:
            raise ValueError(x)
        return op + '(' + ', '.join(a) + ')'

    def statement(self, x):
        op, *a = x
        e = self.expr
        if op == 'body':
            return '{\n' + '\n'.join(map(self.statement, a)) + '\n}'
        if op == 'let':
            return f'__auto_type {a[0]} = {e(a[1])};'
        if op == 'var':
            return decl(a[1], a[0]) + (' = ' + e(a[2]) if len(a) == 3 else '') + ';'
        if op == 'set!':
            return f'{e(a[0])} = {e(a[1])};'
        if op == 'put':
            return f'{e(a[0])}[{e(a[1])}] = {e(a[2])};'
        if op == 'return':
            return 'return;' if a[0] == 'unit' else f'return {e(a[0])};'
        if op == 'assert':
            return f'check({e(a[0])}, "S1 assertion");'
        if op == 'call':
            return e(a) + ';'
        if op in ('when', 'if', 'while'):
            kind = 'while' if op == 'while' else 'if'
            bodies = [self.statement(b) for b in a[1:] if b[0] == 'body']
            return f'{kind} (!!{e(a[0])}) ' + ' else '.join(bodies)
        if op == 'for':
            i = a[0]
            return (f'for (u32 {i} = {e(a[1])}; {i} < {e(a[2])}; ++{i}) '
                    + self.statement(a[-1]))
        raise ValueError(x)

    def definition(self, x):
        op, name, *a = x
        if op == 'fn':
            clauses = {c[0]: c[1:] for c in a[2:-1]}
            assert {'spec', 'uses', 'bounds'} <= clauses.keys()
            if name == 'benchmark':
                result, = [v for v in clauses['spec'][1][1:] if v[:2] == ['==', 'result']
                           and isinstance(v[2], str)]
                yield '#define SPEC_RESULT UINT64_C(' + result[2] + ')'
            reads = {n for cap, *names in clauses['uses'] if cap == 'read' for n in names}
            params = ', '.join(('const ' if n in reads and t[0] == 'ref' else '') + decl(t, n)
                               for n, t in a[0][1:])
            yield f'static {a[1] if a[1] != "unit" else "void"} s1_{name}({params})'
            yield self.statement(a[-1])
        elif op == 'const':
            yield f'static const {decl(a[0], name)} = {self.expr(a[1])};'
        elif op == 'struct':
            yield 'typedef struct {'
            for n, t, _ in a[1:]:
                yield decl(t, n) + ';'
            yield f'}} {name};'
            yield f'_Static_assert(sizeof({name}) == {a[0][1]}, "size");'
            yield f'_Static_assert(_Alignof({name}) == {a[0][2]}, "align");'
            for n, _, offset in a[1:]:
                yield f'_Static_assert(offsetof({name},{n}) == {offset}, "offset");'
        else:
            raise ValueError(x)


def compare(path, tmp):
    module = read(path.read_text())
    oracle = Evaluator(module)
    lines = ['#define TEST_' + path.stem, '#include "oracle.h"']
    for d in module[4:]:
        lines.extend(oracle.definition(d))
    lines.extend([f'#include "{path.stem}.c"', '#include "compare.h"'])
    src, exe = tmp / 'eval.c', tmp / 'eval'
    src.write_text('\n'.join(lines) + '\n')
    subprocess.run([os.getenv('CC', 'cc'), '-std=gnu11', '-O2', '-Wall', '-Werror',
                    '-ffp-contract=off', '-march=native', '-I', HERE, '-I', REF,
                    *shlex.split(os.getenv('CFLAGS', '')),
                    src, '-o', exe], check=True)
    checksum = subprocess.check_output([exe], text=True).strip()
    print(f'{path.name}: {checksum}', flush=True)


def main():
    subprocess.run(['make', '-C', TOOL, 's1'], check=True)
    files = [HERE / (name + '.blade') for name in FILES]
    tool = TOOL / 's1'
    subprocess.run([tool, 'check', *files], check=True)
    lines = audit = 0
    with tempfile.TemporaryDirectory() as d:
        for path in files:
            data = path.read_bytes()
            assert subprocess.check_output([tool, 'fmt', path]) == data
            spec = subprocess.check_output([tool, 'audit', path])
            assert b'(spec' in spec and b'(body' not in spec
            audit += len(spec.splitlines())
            lines += len(data.splitlines())
            compare(path, Path(d))
    print(f'total_blade_loc={lines} total_spec_audit_lines={audit}')
    print(f'grammar_valid_count={len(files)} canon_fmt_exact=1')


if __name__ == '__main__':
    main()
