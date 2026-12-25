"""Audit .blade directories (default: Core); no arguments runs gate regression tests."""
import argparse
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
S1 = ROOT/'grammar/tool/s1'
TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|[()]|[^\s()"]+')


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def native(mode, data):
    p = subprocess.run([S1, mode, '-'], input=data, capture_output=True)
    require(p.returncode == 0, f'{mode}: {p.stderr.decode().strip()}')
    return p.stdout


def forms(data):
    # Only consume S1-validated output. Quoted parentheses are data.
    stack = [[]]
    for atom in TOKEN.findall(data.decode('ascii')):
        if atom == '(':
            stack.append([])
        elif atom == ')':
            t = tuple(stack.pop())
            stack[-1].append(t)
        else:
            stack[-1].append(atom)
    return stack[0]


def render(t):
    return t if isinstance(t, str) else '('+' '.join(map(render, t))+')'


def walk(t):
    yield t
    if isinstance(t, tuple):
        for x in t:
            yield from walk(x)


def size(t):
    return sum(isinstance(x, str) for x in walk(t))


def constant(t):
    """Three-valued syntactic check. Unknown is not a proof of validity."""
    if isinstance(t, str):
        return {'true':True, 'false':False}.get(t)
    if len(t) == 2 and t[0] == 'not':
        v = constant(t[1])
        return None if v is None else not v
    if len(t) == 3:
        op, x, y = t
        if x == y and op in ('==', '<=', '>=', 'implies', '!=', '<', '>'):
            return op not in ('!=', '<', '>')
        if op in ('or', 'and') and (x == ('not', y) or y == ('not', x)):
            return op == 'or'
        if op in ('and', 'or', 'implies'):
            a, b = constant(x), constant(y)
            if op == 'and':
                return False if False in (a, b) else True if a and b else None
            if op == 'implies' and a is not None:
                a = not a
            return True if a or b else False if a is False and b is False else None
    return None


def contract(fn):
    head = fn[:4] + tuple(f for f in fn[4:] if f[0] in ('meta', 'uses', 'bounds'))
    parts = {s[0]:s[1:] for s in fn[4:]}
    meta, body = parts.get('meta', ()), parts['body']
    waived = (len(meta) == 2 and meta[0] == 'audit-waiver' and
              isinstance(meta[1], str) and meta[1].startswith('"') and meta[1][1:-1].strip())
    # A pure projection, literal or small boolean predicate is trivial.
    simple = (not parts.get('uses') and len(body) == 1 and body[0][0] == 'return'
              and size(body) <= 10 and all(t[0] in ('not', 'or', 'and', '==', '!=', '<', '<=', '>=', '>')
                                          for t in walk(body[0][1]) if isinstance(t, tuple)))
    spec = parts.get('spec')
    if spec:
        # Bound both atom count and bytes: one enormous string must not
        # bypass the budget. Even a waiver is subject to these limits.
        require(size(spec) <= min(256, 4*size(head)) and
                len(render(spec)) <= min(2048, 4*len(render(head))),
                fn[1]+': oversized spec/header ratio')
    if not (simple or waived):
        require(spec, fn[1]+': missing spec')
        pre, post = spec if len(spec) == 2 else ((), spec[0])
        require(not any(constant(x) is False for x in pre[1:]), fn[1]+': impossible precondition')
        terms = [constant(x) for x in post[1:]]
        require(False not in terms and None in terms, fn[1]+': constant postcondition')


def inspect(data, core):
    # No comment stripping or newline conversion: the grammar rejects prose
    # and the original bytes must be the unique canonical rendering.
    formatted = native('fmt', data)
    require(formatted == data, 'noncanonical bytes')
    if core:
        native('core', data)
    (_, name, export, imports, *decls), = forms(formatted)
    raw = native('audit', data)
    headers = forms(raw)
    symbols = {}
    prefix = True
    for d in decls:
        require(prefix or d[0] != 'axiom', 'axiom after declaration')
        prefix = d[0] == 'axiom'
        if d[0] == 'meta':
            continue
        require(d[1] not in symbols, 'duplicate '+d[1])
        symbols[d[1]] = d
    visible = set(export[1:])
    require(visible <= symbols.keys(), 'undeclared export')
    for key in sorted(visible):
        if symbols[key][0] == 'fn':
            contract(symbols[key])
    expected = [tuple(x for x in d if not isinstance(x, tuple) or x[0] not in ('proof', 'body'))
                for d in decls if d[0] in ('fn', 'axiom') or (d[0]=='struct' and d[3][0]=='inv')]
    require(headers == expected, 'S1 audit omitted or leaked a declaration slot')
    view = [render(d) for d in decls if d[0] in ('struct', 'enum', 'type', 'const') and d[1] in visible]
    chunks = re.split(r'(?m)(?=^\()', raw.decode('ascii'))[1:]
    view.extend(chunk.rstrip() for h, chunk in zip(headers, chunks, strict=True)
                if h[0] == 'fn' and h[1] in visible)
    return name, set(imports[1:]), decls, view


def trust_refs(decls):
    # Ordinary by-lemmas are not axioms. Trust must be named explicitly,
    # including proof-only references and dependencies in axiom statements.
    for d in decls:
        for t in walk(d):
            if not isinstance(t, tuple):
                if t.startswith('axiom.'):
                    yield t[6:]
                continue
            if len(t) > 1 and t[0] in ('by', 'call') and t[1] in ('trust', 'axiom', 'assume', 'admit', 'sorry'):
                t = t[1:]
            require(t[0] not in ('assume', 'admit', 'sorry'), 'unchecked assumption')
            if t[0] in ('trust', 'depends') or (t[0] == 'axiom' and t is not d):
                require(len(t) > 1 and all(isinstance(x, str) for x in t[1:]), 'invalid trust marker')
                yield from t[1:]


def gate(paths, core=True, external=()):
    files = sorted({f for p in paths for f in (p.rglob('*.blade') if p.is_dir() else [p])})
    require(files, 'no .blade files')
    modules, axioms = {}, {}
    for file in files:
        try:
            name, imports, decls, view = inspect(file.read_bytes(), core)
        except ValueError as e:
            raise ValueError(f'{file}: {e}') from e
        require(name not in modules, 'duplicate module '+name)
        modules[name] = (imports, decls, view)
        axioms[name] = {d[1]:d[2:] for d in decls if d[0] == 'axiom'}
    result = []
    for name in sorted(modules):
        # Take the conservative import closure, not merely visible calls.
        # Include all private and unused assumptions once per root, even in cycles.
        seen, todo = set(), [name]
        while todo:
            m = todo.pop()
            if m in seen:
                continue
            require(m in modules or m in external, 'missing import '+m)
            seen.add(m)
            if m in modules:
                todo.extend(modules[m][0]-seen)
        reachable = [(m, a) for m in seen if m in modules for a in axioms[m]]
        for ref in trust_refs(modules[name][1]):
            hits = [(m, a) for m, a in reachable if ref in (a, m+'.'+a)]
            require(len(hits) == 1, name+': undeclared or ambiguous axiom '+ref)
        result.append('module '+name)
        result.extend(modules[name][2])
        result.append('trust '+name)
        result.extend('  (external '+m+')' for m in sorted(seen-modules.keys()))
        result.extend('  '+render(('axiom', m, a, *axioms[m][a])) for m, a in sorted(reachable))
    return '\n'.join(result)


def regression():
    good = caught = 0

    def reject(paths, message):
        nonlocal caught
        try:
            gate(paths)
        except ValueError as e:
            require(message in str(e), f'expected {message}: {e}')
            caught += 1
        else:
            raise AssertionError('accepted '+message)

    examples = ROOT/'grammar/examples'
    files = sorted(examples.glob('*.blade'))
    require(len(files) == 5, 'missing examples')
    full = gate([examples], core=False, external={'vec', 'std'})
    require('(axiom Elf64 put8 ' in full and '(external vec)' in full, 'missing trust')
    require('(body' not in full and '(proof' not in full, 'leaked implementation')
    good += len(files)
    for f in files:
        if f.name == 'sha256.blade':  # intentionally full S1: explicit SIMD vectors
            reject([f], 'core:')
        else:
            gate([f])
            good += 1

    def fn(post='(> result n)', body='(return (+ n 1))', meta='', uses='',
           pre='true', extra='', proof='', imports=''):
        spec = '' if post is None else f'(spec (requires {pre}) (ensures {post}))'
        return f'''(module App (export run) (import {imports}) {extra}
          (fn run (params (n u64)) u64 {meta} (uses {uses})
           (bounds (stack 128) (heap 0) (steps 256)) {spec} {proof} (body {body})))'''

    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        sample = root/'app.blade'

        def write(source, path=sample):
            path.write_bytes(native('fmt', source.encode()))

        waiver = '(meta audit-waiver "entry status checked by caller")'
        ax = '(axiom device (mapped 0x1000))'
        for source in [fn(), fn(None, '(return n)'), fn('true', meta=waiver), fn(None, meta=waiver),
                       fn(meta='(meta ct true)'), fn('true (> result n)'),
                       fn(extra=r'(const data bytes "// ; (proof) \" /*")'),
                       fn(extra=ax, uses='(trust device)'), fn(extra=ax, proof='(proof (by trust device))'),
                       fn('(and true (> result n))'), fn(proof='(proof (show true))')]:
            write(source)
            gate([root])
            good += 1
        for source, reason in [
            (fn(None), 'missing spec'), (fn('true'), 'constant postcondition'),
            (fn('false (> result n)'), 'constant postcondition'),
            (fn('false'), 'constant postcondition'), (fn('(== result result)'), 'constant postcondition'),
            (fn('(or ok (not ok))'), 'constant postcondition'),
            (fn('(implies false (> result n))'), 'constant postcondition'),
            (fn(pre='false'), 'impossible precondition'),
            (fn('true', meta='(meta audit-waiver "  ")'), 'constant postcondition'),
            (fn('(matches result \"'+'x'*3000+'\")'), 'oversized spec'),
            (fn('(> result n) '*80), 'oversized spec'), (fn(imports='Missing'), 'missing import'),
            (fn(extra='(type Lane (vec u32 4))'), 'core:'),
            (fn(uses='(trust ghost)'), 'undeclared or ambiguous'),
            (fn(proof='(proof (by axiom.ghost))'), 'undeclared or ambiguous'),
            (fn(extra='(axiom io (depends ghost))'), 'undeclared or ambiguous'),
            (fn(proof='(proof (by admit))'), 'unchecked assumption'),
            (fn(extra=ax+ax), 'duplicate device'), (fn().replace('(export run)', '(export lost)'), 'undeclared export')]:
            write(source)
            reject([root], reason)
        write(fn())
        canonical = sample.read_bytes()
        for changed in [canonical.rstrip(), canonical+b' ', canonical.replace(b'\n', b'\r\n')]:
            sample.write_bytes(changed)
            reject([root], 'noncanonical bytes')
        for prefix in [b'; prose\n', b'// prose\n', b'/* prose */\n']:
            sample.write_bytes(prefix+canonical)
            reject([root], 'fmt:')
        sample.write_text(fn()[:-1]+ax+')')
        reject([root], 'fmt:')
        sample.write_text(fn(''))
        reject([root], 'fmt:')
        # Trust through a private import and a cycle, plus a disconnected module.
        (root/'lib').mkdir()
        write(fn(imports='IO', uses='(trust Port.clock)'))
        write('(module IO (export) (import Port) (axiom read (depends Port.clock)))', root/'io.blade')
        write('(module Port (export) (import IO) (axiom clock (mmio 8)))', root/'lib/port.blade')
        write('(module Other (export) (import) (axiom secret true))', root/'other.blade')
        app = gate([root]).split('module IO')[0]
        require(app.count('(axiom Port clock ')==1 and app.count('(axiom IO read ')==1
                and 'secret' not in app, 'wrong trust closure')
        good += 1
    print(f'gate_loc={len(Path(__file__).read_text().splitlines())} checks_passed={good+caught} '
          f'anti_slop_violations_caught={caught}')


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('paths', nargs='*', type=Path)
    cli.add_argument('--full', action='store_true', help='allow full S1, including vector types')
    cli.add_argument('--external', action='append', default=[], help='report an opaque external import')
    args = cli.parse_args()
    try:
        subprocess.run(['make', '-s', '-C', S1.parent, 's1'], check=True)
        if args.paths:
            print(gate(args.paths, not args.full, args.external))
        else:
            regression()
    except (OSError, ValueError, subprocess.CalledProcessError, RecursionError) as e:
        print('audit gate:', e, file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
