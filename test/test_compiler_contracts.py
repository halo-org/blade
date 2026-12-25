"""S1 audit and resource regression for the self-hosted compiler."""
import argparse
from functools import cache
from pathlib import Path
import re
from struct import unpack_from
import subprocess
from tempfile import TemporaryDirectory

from test_audit_gate import ROOT, S1, constant, forms, gate, native, require, size, walk
from test_lisp0 import build, check_elf

MODULES = 'arena lex parse fmt check mir vcgen kernel solver opt x64 elf64 tval main'.split()


def audit(files):
    # The generic gate checks canonical bytes, header fidelity, reachable trust
    # and nontrivial contracts. Here *even trivial exports* must have a post.
    public_lines = len(gate(files).splitlines())
    functions = {}
    exports = lines = report = 0
    for file in files:
        data = file.read_bytes()
        native('--core', data)
        native('check', data)
        raw = native('--audit', data)
        require(raw == native('audit', data), 'inconsistent audit commands')
        lines += len(data.splitlines())
        report += len(raw.splitlines())
        (_, module, visible, _, *decls), = forms(data)
        for d in decls:
            if d[0] != 'fn':
                continue
            key = (module, d[1])
            parts = {item[0]:item[1:] for item in d[4:]}
            functions[key] = parts
            bounds = dict(parts['bounds'])
            require('uses' in parts and int(bounds['stack']) > 0 and int(bounds['steps']) > 0,
                    f'{key}: missing resources')
            if d[1] in visible:
                exports += 1
                require('audit-waiver' not in parts.get('meta', ()), f'{key}: waived contract')
                require('spec' in parts, f'{key}: no contract')
                pre, post = parts['spec']
                require(not any(constant(x) is False for x in pre[1:]), f'{key}: vacuous')
                require(post[1:] and all(constant(x) is None for x in post[1:]),
                        f'{key}: constant postcondition')
                inputs = {p[0] for p in d[2][1:]}
                require(not inputs or not inputs.isdisjoint(walk(post)),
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
    for (module, name), parts in functions.items():
        nodes = [node for node in walk(parts['body']) if isinstance(node, tuple)]
        for node in nodes:
            callee = node[1] if node[0] == 'call' else node[0]
            if not isinstance(callee, str) or callee == name:
                continue
            candidates = [key for key in functions if key[1] == callee]
            if candidates:
                key = (module, callee) if (module, callee) in functions else candidates[0]
                steps = int(dict(functions[key]['bounds'])['steps'])
                require(steps + len(nodes) <= int(dict(parts['bounds'])['steps']),
                        f'{module}.{name}: inadequate steps for {callee}')

    def get(name, field):
        value, = (parts[field] for (_, f), parts in functions.items() if f == name)
        return value

    def bound(name, field='steps'):
        return int(dict(get(name, 'bounds'))[field])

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
    require(compile_heap + mapped(get('main', 'body')) == bound('main', 'heap'), 'main mmap budget')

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
    for name, total in [('verify', verify), ('solve', solve), ('verify-body', body),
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
    @cache
    def peak(start):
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
                if target == start:
                    require(names[start] == ('Fmt','emit'), 'unbounded recursion')
                    recursion = max(recursion, depth)
                else:
                    require(target in names, f'missing call target {target:x}')
                    high = max(high, depth + peak(target))
            elif op.startswith('j'):
                target = int(arg, 0)
                if target >= starts[0]:
                    pending.append((target, depth))
                if op == 'jmp':
                    continue
            high = max(high, depth)
            pending.append((after[pc], depth))
        # Up to 256 open lists followed by one leaf, starting at indent 0.
        return high + 256*recursion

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
    subprocess.run(['make', '-s', '-C', S1.parent, 's1'], check=True)
    files = sorted(ROOT/'src'/f'{name}.blade' for name in MODULES)
    functions = audit(files)
    resources(functions)
    if args.boot:
        check_stacks(files, functions, args.boot)


if __name__ == '__main__':
    main()
