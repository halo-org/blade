"""S1 audit and resource regression for the self-hosted compiler."""
import argparse
from functools import cache
from pathlib import Path
import re
from struct import unpack_from
import subprocess
from tempfile import TemporaryDirectory

from native_cli import Blade, ROOT, forms, require
from test_lisp0 import build, check_elf

MODULES = 'arena lex parse fmt check mir vcgen kernel solver opt x64 elf64 tval direct wasm32 main'.split()


def walk(t):
    yield t
    if isinstance(t, tuple):
        for x in t:
            yield from walk(x)


def size(t):
    return sum(isinstance(x, str) for x in walk(t))


def audit(files):
    # Native audit checks public contracts and reachable trust. Also exercise
    # the uncompacted all-header projection used for the size budget.
    with TemporaryDirectory() as tmp:
        blade = Blade(tmp)
        blade.canonical(files)
        view = blade.run('audit', *files)
        require(b'(external ' not in view and b'(ambiguous ' not in view, 'open compiler imports')
        public_lines = len(view.splitlines())
        report = sum(len(blade.headers(path).splitlines()) for path in files)
    functions = {}
    exports = lines = 0
    for file in files:
        data = file.read_bytes()
        lines += len(data.splitlines())
        (_, module, visible, imports, *decls), = forms(data)
        imported = set(imports[1:])
        for d in decls:
            if d[0] != 'fn':
                continue
            key = (module, d[1])
            parts = {item[0]:item[1:] for item in d[4:]}
            parts['_exported'] = d[1] in visible
            parts['_imports'] = imported
            functions[key] = parts
            bounds = dict(parts['bounds'])
            require(int(bounds['stack']) > 0 and int(bounds['steps']) > 0,
                    f'{key}: missing resources')
            if d[1] in visible:
                exports += 1
                require('audit-waiver' not in parts.get('meta', ()), f'{key}: waived contract')
                require('spec' in parts, f'{key}: no contract')
                post = parts['spec'][-1]
                inputs = {p[0] for p in d[2][1:]}
                require(not inputs or any(t == name or t.startswith(name + '.')
                                          for t in walk(post) if isinstance(t, str) for name in inputs),
                        f'{key}: postcondition unrelated to inputs')
    require(100*report < 15*lines, f'audit too large: {report}/{lines}')
    print(f'modules={len(files)} exported_contracts={exports} total_src_loc={lines} '
          f'spec_audit_lines={report} public_trust_view_lines={public_lines} core_canon_pass=1')
    return functions


def resources(functions):
    # A step is a source operation, not a CPU cycle. Charge one full body
    # (including all alternatives) per iteration for local work; add the
    # callee budgets separately. These are structural ceilings, not timings.
    # A necessary (not sufficient) check for *all* procedures: even one
    # direct call must fit alongside the local expression tree.
    # The syntax-directed emitter has two mutually recursive components.
    # Members share a budget; charging the full component again on an
    # internal edge would demand a strictly decreasing cycle of integers.
    components = [{'expression', 'place', 'apply', 'invoke', 'argument', 'arith'},
                  {'block', 'statement'}]
    for (module, name), parts in functions.items():
        nodes = [node for node in walk(parts['body']) if isinstance(node, tuple)]
        for node in nodes:
            callee = node[1] if node[0] == 'call' else node[0]
            if not isinstance(callee, str) or callee == name:
                continue
            if (module, callee) in functions:
                key = (module, callee)
            else:
                candidates = [k for k in functions if k[1] == callee and functions[k]['_exported'] and k[0] in parts['_imports']]
                key = candidates[0] if candidates else None
            if key is not None:
                steps = int(dict(functions[key]['bounds'])['steps'])
                ceiling = int(dict(parts['bounds'])['steps'])
                if module == key[0] == 'Direct' and any(
                        {callee, name} <= group for group in components):
                    require(ceiling == steps and ceiling >= 257 * len(nodes),
                            f'{module}.{name}: inconsistent recursive budget for {callee}')
                    continue
                require(steps + len(nodes) <= ceiling,
                        f'{module}.{name}: inadequate steps for {callee}')

    def get(name, field):
        matches = [parts[field] for (_, f), parts in functions.items() if f == name and (parts['_exported'] or f == 'main')]
        if not matches:
            matches = [parts[field] for (_, f), parts in functions.items() if f == name]
        value, = matches
        return value

    def bound(name, field='steps'):
        return int(dict(get(name, 'bounds')).get(field, 0))

    def cost(*names):
        return sum(map(bound, names))

    def local(name):
        return size(get(name, 'body'))

    def mapped(tree, repeat=1):
        if isinstance(tree, str):
            return 0
        if tree[0] == 'mmap':
            return repeat * ((int(tree[1])+4095)//4096)*4096
        if tree[0] == 'for':
            # Only the procedure allocation loop maps memory. The 4608-byte
            # Proc array (72 bytes per row) caps successful allocations at 64.
            repeat *= 64
        return sum(mapped(x, repeat) for x in tree)

    compile_heap = mapped(get('compile', 'body'))
    require(compile_heap == bound('compile', 'heap'), 'compile mmap budget')
    core_heap = mapped(get('build-core', 'body'))
    require(core_heap == bound('build-core', 'heap'), f'build-core mmap budget {core_heap}')
    wasm_heap = mapped(get('wasm-build', 'body'))
    require(wasm_heap == bound('wasm-build', 'heap'), 'wasm-build mmap budget')
    # Single-module paths share input and image, only native needs a certificate.
    core_cli = mapped(get('main', 'body')[0])
    single_cli = mapped(get('main', 'body')) - core_cli
    wasm_cli = sum(mapped(stmt) for stmt in get('main', 'body')
                   if stmt[0] == 'let' or stmt[:2] == ('set!', ('field', 'image', 'data')))
    total = max(compile_heap + single_cli, core_heap + core_cli, wasm_heap + wasm_cli)
    require(total == bound('main', 'heap'), f'main mmap budget {total}')

    # Four words/record, <=30 decision literals. Each new clause can
    # restart up to 30 decisions; solving also replays the final certificate.
    records = 4096//4
    replay = max(cost('kprop', 'kflip'), bound('kbit'), bound('kderive'))
    verify = cost('kcontext', 'kbit') + local('verify') + max(
        bound('kdirect'), records*(replay + local('verify')))
    seed = 30*6*(cost('kderive', 'semit') + local('solve'))
    decision = cost('kprop', 'semit') + 31*local('solve') + max(
        cost('sanalyze', 'sjump', 'kflip', 'kflip'),
        cost('scycle', 'kflip'),
        cost('scycle', 'sconflict') + max(cost('sequalities', 'kderive'), bound('spick')))
    solve = cost('kcontext', 'kdirect', 'kbit') + verify + local('solve') + seed + 31*records*decision
    # One-based MIR, <=256 instructions, at most two goals per row.
    body = cost('vcgen') + local('verify-body') + 512*(solve + verify + local('verify-body'))
    backend = cost('link', 'prove', 'replay-image') + local('backend')
    compile_cost = (cost('lex', 'parse', 'check') + backend + (1+65535+256)*local('compile')
                    + 64*(cost('equal-bytes', 'lower') + body))
    main = (compile_cost + 3*cost('equal-bytes') + 2*cost('save')
            + (1+1048577)*local('main'))
    # At most 62 input files plus mode and output checks. Include the
    # argument-dispatch overhead even on the single-module path.
    core = 62*(cost('file') + local('build-core')) + cost('assemble') + local('build-core')
    wasm = cost('wasm-build', 'save') + 5*cost('equal-bytes') + (1+1048577)*local('main')
    main = max(main, wasm, core + cost('save')) + 65*cost('equal-bytes') + 66*local('main')
    for name, total in [('build-core', core), ('verify', verify), ('solve', solve), ('verify-body', body),
                        ('backend', backend), ('compile', compile_cost), ('main', main)]:
        require(bound(name) == total, f'{name}: {bound(name)} steps vs structural budget {total}')
    print(f'main_heap={bound("main", "heap")} main_step_ceiling={main}')


def native_stacks(image, declarations):
    data = bytearray(image.read_bytes())
    # Mask inline literals skipped over by boot.lisp's string-value. Without
    # this a linear disassembler would start decoding descriptor/payload bytes.
    for pos in range(120, len(data)-21):
        if data[pos] != 0xe9:
            continue
        skip, ptr, n = unpack_from('<IQQ', data, pos+1)
        if skip == 17+n and ptr == 0x400000 + pos + 21:
            data[pos+5:pos+5+skip] = b'\x90'*skip
    raw = image.with_suffix('.text')
    raw.write_bytes(data)
    text = subprocess.check_output([
        'objdump', '-D', '-b', 'binary', '-m', 'i386:x86-64',
        '--no-show-raw-insn', '--start-address=120', raw], text=True)
    asm = {int(pos, 16): (op, arg) for pos, op, arg in
           re.findall(r'(?m)^ *([0-9a-f]+):\s+(\w+)[ \t]*(.*)$', text)}
    starts = [p for p in asm if data.startswith(bytes.fromhex('554889e54881ec'), p)]
    # boot.lisp prepends functions as each module is registered.
    names = dict(zip(starts, reversed(declarations), strict=True))
    after = dict(zip(asm, list(asm)[1:]))
    # Each function includes the return address and excludes caller-owned
    # arguments. Compute maximum simultaneous consumption, not a frame sum.
    def frame(start):
        calls = {}
        pending, seen, high, recursion = [(start, 8)], {}, 0, 0
        while pending:
            pc, depth = pending.pop()
            if pc in seen:
                require(depth == seen[pc], f'unbalanced join at {pc:x}')
                continue
            seen[pc] = depth
            require(depth >= 8, 'stack underflow')
            op, arg = asm[pc]
            if op == 'ret':
                require(depth == 8, 'unbalanced return')
                continue
            if op == 'leave':
                depth = 8
            elif op == 'push':
                depth += 8
            elif op == 'pop':
                depth -= 8
            elif arg.endswith(',%rsp'):
                require(op in ('add','sub'), f'unexpected RSP write: {op} {arg}')
                depth += (1 if op == 'sub' else -1)*int(arg.split(',')[0][1:], 0)
            elif op == 'call':
                target = int(arg, 0)
                if target == start and names[start] != ('Direct','expression'):
                    require(names[start] in {('Fmt','emit'), ('Direct','width'),
                                             ('Direct','resolve-type'), ('Direct','scan-block'), ('Direct','branch-if'),
                                             ('Wasm32','w-block'),
                                             ('Wasm32','w-expr')},
                            f'unbounded recursion at {names[start]}')
                    recursion = max(recursion, depth)
                else:
                    require(target in names, f'missing call target {target:x}')
                    calls[target] = max(depth, calls.get(target, 0))
            elif op.startswith('j'):
                target = int(arg, 0)
                if target >= starts[0]:
                    pending.append((target, depth))
                if op == 'jmp':
                    continue
            high = max(high, depth)
            pending.append((after[pc], depth))
        # Array elements are scalar or named records; other self-recursion
        # is bounded by the parser's 256 open lists followed by one leaf.
        count = 1 if names[start] == ('Direct','width') else 256
        return high, calls, count*recursion

    frames = {pc: frame(pc) for pc in names}
    # Removing calls into expression and block breaks the two emitter
    # cycles. Each re-entry descends a syntax level, except resolving a
    # constant name to its literal (at most once, always a leaf).
    roots = {pc for pc, name in names.items()
             if name in {('Direct','expression'), ('Direct','block')}}
    previous = dict.fromkeys(roots, 0)

    @cache
    def peak(pc):
        high, calls, extra = frames[pc]
        for target, depth in calls.items():
            child = previous[target] if target in roots else peak(target)
            high = max(high, depth + child)
        return high + extra

    for _ in range(257):
        previous = {pc: peak(pc) for pc in roots}
        peak.cache_clear()
    return {name: peak(pc) for pc, name in names.items()}


def check_stacks(files, functions, boot):
    with TemporaryDirectory() as tmp:
        image = Path(tmp)/'compiler'
        subprocess.run([build(tmp), boot, *files, '-o', image], check=True, timeout=30)
        check_elf(image)
        stacks = native_stacks(image, functions)
    for key, peak in stacks.items():
        declared = int(dict(functions[key]['bounds'])['stack'])
        require(declared == peak, f'{key}: {declared} bytes vs stage-0 CFG peak {peak}')
    print(f'stage0_stack_checks={len(stacks)} main_bytes={stacks["Main", "main"]}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--boot', type=Path, help='also check stage-0 x86-64 stacks with boot.lisp')
    args = parser.parse_args()
    files = sorted((ROOT/'src').glob('*.blade'))
    require(set(MODULES) <= {p.stem for p in files}, 'missing compiler module')
    functions = audit(files)
    resources(functions)
    if args.boot:
        check_stacks(files, functions, args.boot)


if __name__ == '__main__':
    main()
