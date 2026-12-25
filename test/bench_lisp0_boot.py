"""Compare Lisp0 VMs and an opt-in P1_04 compiler on identical input.

python3 test/bench_lisp0_boot.py PRIOR_LISP0.asm P1_04_BOOT.lisp
All VMs are assembled with the checked-out seed. The compiler edits are
made in temporary storage, never in a checked-out compiler or test input.
"""
from pathlib import Path
from statistics import median
import sys
import tempfile
from time import perf_counter_ns

from test_lisp0 import FIXTURES, assemble, build, executable, run, walk_fixture


def adapt(source):
    # Exact P1_04 bindings: reject a different pass rather than timing a
    # partially applied change or silently deleting unrelated definitions.
    for old, new in [
        ('''(define assoc (lambda (k xs) (if (null? xs) #f
  (if (= k (car (car xs))) (car xs) (assoc k (cdr xs))))))''', '(define assoc assq)'),
        ('''(define le (lambda (n width) (if (= width 0) nil
  (begin (byte (% n 256)) (le (/ n 256) (- width 1))))))''',
         '(define le (lambda (n width) (set! pc (store-le! image pc n width))))'),
        ('(read-all-from-bytes (protect (read-file path) 0 #f 0 0))',
         '(read-s1 (read-file path))'),
    ]:
        if source.count(old) != 1:
            raise ValueError(f'expected one P1_04 form: {old}')
        source = source.replace(old, new)
    return source


def compare(tmp, baseline, boot):
    vm = build(tmp)
    prior = executable(tmp/'prior', assemble(tmp/'asm0', baseline.read_bytes()))
    tuned = tmp/'tuned.lisp'
    tuned.write_text(adapt(boot.read_text()))
    walk, checksum = walk_fixture(tmp)
    image = tmp/'scale'
    variants = {
        'main_fib28': (prior, FIXTURES/'fib.lisp'), 'fib28': (vm, FIXTURES/'fib.lisp'),
        'main_read_5kloc': (prior, *walk), 'read_5kloc': (vm, *walk),
        'main_boot': (prior, boot, walk[1], '-o', image),
        'unchanged_boot': (vm, boot, walk[1], '-o', image),
        'adapted_boot': (vm, tuned, walk[1], '-o', image),
    }
    # The generated main calls all 499 numbered functions in order.
    answer = 3
    for i in range(499):
        answer = (((answer ^ i) + 1)*9 ^ 2) & ((1 << 64)-1)
    expected = None
    elapsed = {name: [] for name in variants}
    for i in range(11):
        for name in (variants if i % 2 == 0 else reversed(variants)):
            image.unlink(missing_ok=True)
            start = perf_counter_ns()
            result = run(*variants[name])
            elapsed[name].append(perf_counter_ns()-start)
            if name.endswith('boot'):
                if expected is None:
                    expected = image.read_bytes()
                assert not result.stdout and image.read_bytes() == expected
                run(image, status=answer & 255)
            else:
                assert result.stdout == (checksum if 'read' in name else b'317811\n')
    ms = {name: median(ns)/1e6 for name, ns in elapsed.items()}
    for name, value in ms.items():
        print(f'{name}_ms={value:.6f}')
    for name in ('fib28', 'read_5kloc', 'unchanged_boot', 'adapted_boot'):
        base = ms['main_boot' if name.endswith('boot') else 'main_'+name]
        print(f'speedup_vs_main_{name}={base/ms[name]:.5f}')
    print(f'compiled_bytes={len(expected)} exit={answer & 255}')


if __name__ == '__main__':
    if len(sys.argv) != 3 or not __debug__:
        sys.exit(__doc__)
    with tempfile.TemporaryDirectory() as temp:
        compare(Path(temp), Path(sys.argv[1]), Path(sys.argv[2]))
