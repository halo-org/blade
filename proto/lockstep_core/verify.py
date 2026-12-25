"""Run with python3 verify.py on Linux x86-64; no assembler or linker needed."""

from itertools import product
import json
from pathlib import Path
import random
import re
import struct
from subprocess import run
from tempfile import TemporaryDirectory

from check import CORE, GHOST, Check, Invalid, dump, parse
from lisp import compile_boot

HERE = Path(__file__).resolve().parent


def same(actual, expected):
    if actual != expected:
        raise AssertionError(f'{str(actual)[:160]} != {str(expected)[:160]}')


def execute(file, data=b''):
    proc = run([file], input=data, capture_output=True, timeout=3)
    same(proc.stderr, b'')
    return proc.returncode, proc.stdout


def install(file, data):
    file.write_bytes(data)
    file.chmod(0o700)
    return file


def lockstep(directory, source, checker):
    # Independent projection: annotations retained in Lisp input A, removed
    # by the typed subset checker in input B. Compare every machine byte.
    erased = checker.project(source)
    again = Check()
    same(again.project(erased), erased)
    same(again.erased, [])
    full = compile_boot(source)
    core = compile_boot(erased)
    same(core, full)

    # Neither compiler path should resolve or execute a ghost declaration,
    # even when it shadows a real name or embeds a second complete body.
    poisoned = parse(erased)
    for fn in poisoned[2:]:
        if fn[0] == 'fn':
            fn[-1:-1] = [parse('(spec (forall T (trait T (simd 4))))'),
                         parse('(proof (fn main (do (return 213))) (proof (do (set x 0))))')]
    source = dump(poisoned)
    same(Check().project(source), erased)
    same(compile_boot(source), full)
    return (install(directory / 'annotated', full), install(directory / 'erased', core))


def lexer_cases(rng):
    inputs = [b'', b'\t \r\n', b'123abc', b'a9_!', b'  _0', b'\xff', b'\x00',
              b'z' * 4096, b'9' * 4096, b' ' * 4096, b'18446744073709551616']
    for _ in range(80):
        inputs.append(bytes(rng.choices(b' aaB39_1!?\n\t', k=rng.randrange(100))))
    for data in inputs:
        src = data.lstrip(b' \t\r\n')
        if not src:
            yield data, (0, b'')
        elif m := re.match(rb'[a-zA-Z_][a-zA-Z_0-9]*', src):
            yield data, (1, m[0])
        elif m := re.match(rb'[0-9]+', src):
            yield data, (int(m[0]) & 255, b'')
        else:
            yield data, (2, src[:1])


def arena_cases(rng):
    inputs = [b'', bytes([0]), bytes([1, 8, 9, 7]), bytes([255] * 16),
              bytes([255] * 17), bytes([16] * 256), bytes([1] * 256)]
    for _ in range(60):
        inputs.append(bytes(rng.choices(range(64), k=rng.randrange(256))))
    for data in inputs:
        out = bytearray()
        for i, n in enumerate(data):
            out.extend(bytes(-len(out) % 8))
            if n == 0 or len(out) + n > 4096:
                yield data, (1, b'')
                break
            out.extend(bytes([n]) + bytes(n - 1))
            out[-1] = i
        else:
            yield data, (0, bytes(out))


def derives(tape):
    # First two bytes are goal endpoints. Postfix opcodes: reflexivity +
    # operand, symmetry, transitivity, axiom 1=2, axiom 2=3.
    stack = []
    stream = iter(tape[2:])
    try:
        for code in stream:
            if code == 0:
                v = next(stream)
                stack.append((v, v))
            elif code == 1:
                stack.append(stack.pop()[::-1])
            elif code == 2:
                mid, right = stack.pop()
                left, other = stack.pop()
                if mid != other:
                    return False
                stack.append((left, right))
            elif code in (3, 4):
                stack.append({3: (1, 2), 4: (2, 3)}[code])
            else:
                return False
            if len(stack) > 64:
                return False
    except (IndexError, StopIteration):
        return False
    return stack == [tuple(tape[:2])]


def checker_cases(rng):
    cases = [[], [1], [1, 1, 0], [1, 1, 0, 1], [5, 5, 0, 5, 1],
             [1, 3, 3, 4, 2], [3, 1, 3, 4, 2, 1], [1, 2, 3, 3, 2]]
    for depth in (64, 65):
        cases.append([2, 2] + [0, 2] * depth + [2] * (depth - 1))
    for n in range(4):
        for program in product(range(5), repeat=n):
            cases.append([1, 2, *program])
    for _ in range(30):
        cases.append([1, 3, *rng.choices(range(8), k=rng.randrange(20))])
    for case in cases:
        yield bytes(case), (0 if derives(case) else 1, b'')


def elf_cases(rng):
    ident = b'\x7fELF\x02\x01\x01'
    header = struct.pack('<16sHHIQQQIHHHHHH', ident, 2, 62, 1, 0x400078,
                         64, 0, 0, 64, 56, 1, 0, 0, 0)
    segment = struct.pack('<IIQQQQQQ', 1, 5, 0, 0x400000, 0x400000, 132, 132, 4096)
    code = bytes.fromhex('b8 3c000000 bf 2a000000 0f05')
    yield b'', (0, header + segment + code)


def sample_modules(directory, metrics):
    cases = {'arena': arena_cases, 'lexer': lexer_cases, 'checker': checker_cases,
             'elf': elf_cases}
    files = sorted((HERE / 'samples').glob('*.blade'))
    same({p.stem for p in files}, set(cases))
    rng = random.Random(33)
    used, removed = set(), []
    runs = 0
    for path in files:
        checker = Check()
        binaries = lockstep(directory, path.read_text(), checker)
        used.update(checker.used)
        removed.extend(checker.erased)
        for data, expected in cases[path.stem](rng):
            for binary in binaries:
                result = execute(binary, data)
                same(result, expected)
                if path.stem == 'elf':
                    same(execute(install(directory / 'child', result[1])), (42, b''))
            runs += 1
    same(used, CORE)
    same(set(removed), set(GHOST))
    grammar = set(re.findall(r'"([^"\n]+)"', (HERE / 'core.ebnf').read_text()))
    same(grammar - set('( ) word bool bytes linux true false spec proof'.split()), CORE)
    metrics.update(core_constructs_count=len(used), erased_proof_constructs_count=len(removed),
                   erased_kinds_count=len(set(removed)), sample_modules_passed=len(files),
                   sample_input_pairs=runs)


def program(body='(return 0)', locals_='', before='', ghost=''):
    return f'''(module Probe {before}
        (fn main ((os linux)) word (locals {locals_}) {ghost} (do {body})))'''


def exclusions():
    invalid = [program() + ')', program()[:-1], program() + program(),
               program(ghost='(proof (x)) (spec (y))'), program(ghost='(spec)'),
               program(ghost='(spec (x)) (spec (y))'), program(ghost='(spec x)'),
               program(ghost='(proof (assume (== x 7)))', body='(return x)'),
               program(ghost='(do (return 1))'), program('(proof (x)) (return 0)'),
               program('(if true (do (spec (x))) (do)) (return 0)'),
               program('(return (proof (return 0)))'), program(''),
               program(locals_='(x word) (x word)'), program(locals_='(p linux)'),
               program(locals_='(a (array 0))'), program(locals_='(x (ref R))'),
               program(before='(fn leak () bytes (locals (a (array 1))) (do (return (view a))))'),
               program(before='(struct X (s bytes)) (fn leak ((p (ref X))) word '
                              '(locals (a (array 2))) (do (set (field p s) (view a)) (return 0)))'),
               program(before='(struct A (a A))'), program(before='(enum E (Bad word))'),
               program(before='(struct A (x bool) (x word))'),
               program(before='(trait T (fn f))'), program(before='(impl T word)'),
               program(before='(fn id ((x T)) T (locals) (do (return x)))'),
               program('(set os 1) (return 0)'), program('(while true (do)) (return 0)'),
               program('(if 1 (do) (do)) (return 0)'), program('(return 0 1)'),
               program('(return (tag E A 1))', before='(enum E (A))')]
    invalid += [program(f'(return {expr})') for expr in (
        '(simd 1 2)', '(forall T 0)', '(generic id word)', '(call (fn f) 0)',
        '(call main os)', '(call unknown)', '(mmap 0 8)', '(write 0 0)', '(read os 0)',
        '(view os)', '(field os x)', '(+ 1 true)', '(len os)', '18446744073709551616',
        '(unsafe x)', '(- 1)', 'true', '0xffg', 'missing')]
    for source in invalid:
        try:
            Check().project(source)
        except Invalid:
            continue
        raise AssertionError(f'not rejected: {source}')
    return len(invalid)


def edge_cases(directory):
    small = '(a (array 1))'
    probes = [
        (program('(return (at (view a) 1))', small), 255),
        (program('(put (view a) 0 256) (return 1)', small), 255),
        (program('(return (len (window (view a) (- 0 1) 2)))', small), 255),
        (program('(return (len (window (view a) 1 (- 0 1))))', small), 255),
        (program('(return (len (window (view a) 1 0)))', small), 0),
        (program('(return (>> 1 64))'), 255),
        (program('(return (>> (- 0 1) 63))'), 1),
        (program('(return (+ 0xffffffffffffffff 2))'), 1),
        (program('(while 2 true (do)) (return 0)'), 255),
        (program('(while 0 false (do)) (return 7)'), 7),
        (program('(return (len (mmap os 0)))'), 0),
        (program('(return (payload e B))', '(e E)', '(enum E (A) (B word))'), 255),
        (program('(return 81)', ghost='(spec (ensures true))'), 81),
        (program('(return 82)', ghost='(proof (by trivial))'), 82),
        (program('(set (field x a) 13) (set y (call f x)) (return (field y a))',
                 '(x X) (y X)', '(struct X (a word) (b bool)) '
                 '(fn f ((v X)) X (locals) (do (return v)))'), 13),
    ]
    seen = set()
    for source, expected in probes:
        for binary in lockstep(directory, source, Check()):
            same(execute(binary), (expected, b''))
            seen.add(binary.read_bytes())
    same(len(seen), len(probes))
    return len(probes)


def main():
    lines = (HERE / 'boot.lisp').read_text().splitlines()
    sloc = sum(bool(line.partition(';')[0].strip()) for line in lines)
    if len(lines) >= 1500:
        raise AssertionError('Lisp budget exceeded')
    metrics = dict(est_boot_lisp_loc=sloc, boot_physical_lines=len(lines),
                   negative_cases_rejected=exclusions())
    with TemporaryDirectory() as tmp:
        sample_modules(Path(tmp), metrics)
        metrics['edge_case_pairs'] = edge_cases(Path(tmp))
    print(json.dumps(metrics, sort_keys=True))


if __name__ == '__main__':
    main()
