"""Canonical S1 corpus and negative construction tests. Run via make check."""
from collections import Counter
from pathlib import Path
import re
from statistics import median
import subprocess
import sys
from time import perf_counter_ns

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from rules import Reject, construct, structural
from test_audit_gate import ROOT, S1, forms, native


INTERFACES = {'increment': (('u8',), 'u8'), 'log': (('u8',), 'unit')}
CATEGORIES = {'prose', 'precedence', 'format', 'unused', 'shadow', 'coercion',
              'ignored', 'match', 'dead', 'tautology'}
BOUND = '(uses) (bounds (stack 64) (heap 0) (steps 100))'
ENUM = '(enum Flag u8 (Off 0) (On 1))'
STRINGS = re.compile(rb'"(?:\\.|[^"\\])*"')
COMMENTS = re.compile(rb';|//|/\*|#|--')


def check(ok, detail):
    if not ok:
        raise ValueError(detail)


def module(body='(return x)', params='(x u8)', result='u8', imports='', extra='', post=''):
    spec = f'(spec (requires true) (ensures {post}))' if post else ''
    return (f'(module M (export test) (import {imports}) {extra}'
            f' (fn test (params {params}) {result} {BOUND} {spec} (body {body})))').encode()


def cases():
    caught = Counter()

    def invalid(category, data):
        # Require native grammar rejection, not a later type or style error.
        process = subprocess.run([S1, 'parse', '-'], input=data, capture_output=True)
        check(process.returncode == 1 and b'invalid S1 syntax' in process.stderr,
              f'expected syntax rejection: {data!r}')
        caught[category] += 1

    def typed(category=None, **kwargs):
        # These examples must be well-formed S1. Normalize them first so a
        # parse error or formatting failure can never stand in for a rule.
        source = native('fmt', module(**kwargs))
        try:
            construct(forms(source)[0], INTERFACES)
        except Reject as err:
            check(category and str(err) == category, f'{source!r}: {err} != {category}')
            caught[category] += 1
        else:
            check(not category, f'accepted {category}: {source!r}')

    canonical = native('fmt', module())
    for prose in (b'; docs', b'// docs', b'# docs', b'/* docs */', b'-- docs'):
        invalid('prose', canonical + prose + b'\n')
    # Comment-like source bytes inside metadata are data, not comments.
    quoted = native('fmt', module(extra='(meta note "// ; (#) -- /*")'))
    check(not COMMENTS.search(STRINGS.sub(b'', quoted)), 'quoted comment marker')
    for text in ('x + x * 2', '(x + 2)', '(+ x 1 2)', '(* x)', '(== x x x)'):
        invalid('precedence', module(body=f'(return {text})'))
    typed(body='(return (+ x (* x 2)))')
    typed(body='(return (* (+ x 2) x))')
    for drift in (b' '+canonical, canonical.rstrip(), canonical.replace(b'\n', b'\r\n'),
                  canonical.replace(b'module M', b'module   M'), canonical+b'\n'):
        check(drift != canonical and native('fmt', drift) == canonical, 'not normalization')
        result = subprocess.run([S1, 'check', '-'], input=drift, capture_output=True)
        check(result.returncode == 1 and b'not canonical' in result.stderr, 'drift not rejected')
        caught['format'] += 1

    typed(imports='increment log', body='(call log x) (return (increment x))')
    typed(body='(let y x) (return y)')
    typed('unused', imports='log')
    typed('unused', body='(let y x) (return x)')
    typed('unused', body='(var y u8 0) (set! y x) (return x)')
    typed('unused', params='(x u8) (y u8)')
    typed(body='(if (== x 0) (body (let a 1) (return (u8 a))) (body (let a x) (return a)))')
    typed('shadow', body='(let x 1) (return x)')
    typed('shadow', body='(when (== x 1) (body (let x 1))) (return x)')
    typed('shadow', body='(for x 0 8 (body (return (u8 x)))) (return x)')
    typed('shadow', params='(x u8) (x u8)')
    typed(params='(x i64)', body='(return (u8 x))')
    typed('coercion', params='(x u64)')
    typed('coercion', params='(x i8)')
    typed('coercion', body='(return (+ x 256))')
    typed('coercion', body='(var y i8 x) (return (u8 y))')
    typed('coercion', params='(x u16)', imports='increment', body='(return (increment x))')
    helper = f'(fn get (params) u8 {BOUND} (body (return 0)))'
    typed(extra=helper, body='(return (+ x (get)))')
    typed('ignored', extra=helper, body='(call get) (return x)')
    typed('ignored', imports='increment', body='(call increment x) (return x)')
    typed(params='(x Flag)', extra=ENUM, body='(return (match x (On 1) (Off 0)))')
    for arms in ('', '(Off 0)', '(Off 0) (Off 1)', '(On 1) (Off 0) (Other 2)', '(On 1) (_ 0)'):
        typed('match', params='(x Flag)', extra=ENUM, body=f'(return (match x {arms}))')
    typed(body='(when (== x 0) (body (return 1))) (return x)')
    for body in ('(return x) (return 0)', '(return x) (let dead 2)',
                 '(if (== x 1) (body (return 1)) (body (return x))) (return 2)',
                 '(when false (body (return 0))) (return x)',
                 '(while false (body)) (return x)', '(for i 1 1 (body)) (return x)'):
        typed('dead', body=body)
    typed(post='(== result x)')
    for term in ('true', '(== result result)', '(>= x x)', '(or (== x 0) (not (== x 0)))',
                 '(implies (== x 1) (== x 1))', '(implies false (== result 0))', '(<= result 255)', '(>= result 0)'):
        typed('tautology', post=term)
    check(set(caught) == CATEGORIES, f'incomplete coverage: {caught}')
    print(f'lint_classes_enforced={len(caught)}')
    print(f'negative_anti_patterns_caught={sum(caught.values())}')


def corpus():
    # Discover every source, not a whitelist of known passing examples.
    files = sorted(p for p in ROOT.rglob('*.blade')
                   if p.relative_to(ROOT).parts[0] not in ('.git', 'build', 'tmp'))
    for directory in ('grammar/examples', 'src', 'bench/blade'):
        check(any(p.is_relative_to(ROOT/directory) for p in files), f'missing {directory}')
    for path in files:
        try:
            data = path.read_bytes()
            first = native('fmt', data)
            check(first == data == native('fmt', first), 'formatter drift')
            check(not COMMENTS.search(STRINGS.sub(b'', data)), 'prose outside string')
            structural(forms(data)[0])
        except ValueError as err:
            raise ValueError(f'{path.relative_to(ROOT)}: {err}') from err
    print(f'main_blade_files_checked={len(files)}')
    return files


def benchmark(files):
    # Time the real CLI (read, parse, format, round-trip validation, output).
    # Repeat the corpus within each process to amortize startup overhead.
    data = b''.join(f.read_bytes() for f in files)
    repeat = max(1, (2 << 20) // len(data))
    command = [S1, 'fmt', *(files * repeat)]
    expected = data * repeat
    elapsed = []
    for _ in range(7):
        start = perf_counter_ns()
        out = subprocess.run(command, check=True, capture_output=True)
        elapsed.append(perf_counter_ns() - start)
        check(out.stdout == expected, 'formatter benchmark mismatch')
    print(f'fmt_mb_s={len(expected)*1000/median(elapsed):.6f}')


if __name__ == '__main__':
    if sys.argv[1:] not in ([], ['--bench']):
        raise SystemExit('usage: check.py [--bench]')
    cases()
    files = corpus()
    if len(sys.argv) > 1:
        benchmark(files)
