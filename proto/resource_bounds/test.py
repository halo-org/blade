#!/usr/bin/env python3
"""Run all checks and benchmark the same 24-function module, excluding file I/O."""

from copy import deepcopy
import json
from pathlib import Path
from statistics import median
from time import perf_counter_ns

from verify import Cost, Reject, unique, verify


HERE = Path(__file__).resolve().parent
SUITE = json.loads((HERE / 'suite.json').read_text(), object_pairs_hook=unique)

# Independently calculated maximum live frame bytes, including return addresses.
STACK = {
    'swap': 16, 'compare': 32, 'scratch': 24, 'record': 16,
    'bubble_sort': 32 + 32, 'insertion_sort': 10 * 32,
    'merge_sort': 5 * 48, 'binary_search': 48 + 32,
    'binary_recursive': 7 * 24 + 32, 'tree_traversal': 8 * 32 + 16,
    'list_size': 13 * 16, 'even': 6 * 16 + 5 * 24, 'odd': 6 * 24 + 5 * 16,
    'signed_down': 10 * 32, 'fib': 16 * 16, 'gcd': 6 * 24,
    'heavy': 136, 'select': 24 + 136, 'caller': 16 + 24 + 16,
    'stack_join': 24 + 24 + 136, 'batch': 32 + 24, 'zero_trip': 8,
    'visit': 16 + 2 * 32 + 16, 'choice': 16 + 136,
}


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def bad(program, why, **kwargs):
    vcs = []
    try:
        verify(program, emit=vcs.append, **kwargs)
    except Reject as err:
        check(why in str(err), f'expected {why}, got {err}')
        if why == 'rank VC':
            check(vcs and not vcs[-1]['proved'], 'missing counterexample')
        return
    raise AssertionError(f'accepted {program}')


def change(name, **changes):
    module = deepcopy(SUITE)
    module['functions'][name].update(changes)
    return module


def single(*body):
    return {'functions': {'f': {'frame': 8, 'body': list(body)}}}


def loop(update, guard='i > 0', measure='i'):
    return single(['while', {'i': 3}, guard, measure, [[[], {'i': update}]]])


def nonterminating():
    # Each has a reachable infinite path, not merely a poor choice of ranking.
    yield loop('i')
    yield loop('i+1')
    yield loop('4-i')  # 3 -> 1 -> 3
    yield loop('i//2', 'i >= 0')
    yield loop('i-1', 'i <= 3')
    yield single(['while', {'lo': 0, 'hi': 8}, 'lo < hi', 'hi-lo', [
        [[], {'hi': '(lo+hi)//2'}], [[], {'lo': '(lo+hi)//2'}]]])
    yield change('fib', body=[['if', 'n > 1', [['call', 'fib', 'n-1'],
                                              ['call', 'fib', 'n']], []]])
    yield change('even', body=[['if', 'n < 10', [['call', 'odd', 'n+1']], []]])
    yield change('gcd', body=[['if', 'b != 0', [['call', 'gcd', 'b', 'a']], []]])
    yield change('list_size', cases={'Nil': [], 'Cons': [['call', 'list_size', 'depth']]})
    yield change('signed_down', body=[['if', 'n == 3', [
        ['while', {'i': 1}, 'i > 0', 'i', [[[['call', 'signed_down', 'n']], {'i': 0}]]]
    ], []]])


def invalid():
    for t in (['->', 'Bad', 'unit'], ['->', ['->', 'Bad', 'unit'], 'unit'],
              ['*', 'u8', ['->', ['+', 'unit', 'Bad'], 'u8']]):
        yield {'types': {'Bad': {'Make': [t]}}}, 'non-positive'
    yield {'types': {'A': {'A': [['->', 'B', 'unit']]}, 'B': {'B': ['A']}}}, 'non-positive'
    yield {'types': {'T': {'Make': ['Missing']}}}, 'unknown type'
    yield change('list_size', cases={'Nil': [], 'Cons': [['child', 0]]}), 'not a child'
    yield change('list_size', cases={'Nil': []}), 'non-exhaustive'
    yield change('tree_traversal', tree=['Tree', -1]), 'expected natural'
    yield change('fib', decreases=None), 'missing decreases'
    yield change('odd', budget={}), 'missing recursive stack budget'
    yield change('gcd', params={'a': [0, 12], 'b': [0, None]}), 'unbounded'
    yield change('signed_down', decreases='n'), 'rank VC'
    yield change('gcd', decreases='a+b'), 'rank VC'
    yield loop('i-1', 'i > 0', 'i-1'), 'rank VC'  # negative only on exit
    yield change('fib', budget={'stack': 255}), 'stack budget exceeded: 256 > 255'
    yield change('even', budget={'stack': 215}), 'stack budget exceeded: 216 > 215'
    yield change('tree_traversal', budget={'stack': 271}), 'stack budget exceeded: 272 > 271'
    yield change('caller', budget={'stack': 55}), 'stack budget exceeded: 56 > 55'
    yield change('batch', budget={'heap': 1087}), 'heap budget exceeded: 1088 > 1087'
    yield change('batch', budget={'allocs': 15}), 'allocs budget exceeded: 16 > 15'
    yield change('binary_search', budget={'iters': 6}), 'iters budget exceeded: 7 > 6'
    yield change('bubble_sort', budget={'work': 550}), 'work budget exceeded: 551 > 550'
    yield change('visit', body=[['call', 'tree_traversal', 8]]), 'out-of-domain'
    yield change('swap', budget={'gas': 0}), 'unknown budget'
    yield single(['work', '1//0']), 'arithmetic'
    yield single(['work', 'print(1)']), 'invalid expression'
    yield single(['alloc', -1]), 'expected natural'
    yield single(['call', 'absent']), 'unknown target'
    yield single(['if', 0, [['fake']], []]), 'invalid operation'
    yield single(['while', {'i': 0}, 1, 'i', [[[], {'j': 0}]]]), 'invalid update'


def differential(a, b):
    # Directly profile every concrete trace. Unequal strides and frames expose
    # call-graph summaries that mix incompatible argument values across an SCC.
    steps = {'f': a, 'g': b}
    locals_ = {'f': 8, 'g': 40}
    fns = {}
    for f, g in [('f', 'g'), ('g', 'f')]:
        d = steps[f]
        fns[f] = dict(params={'n': [0, 12]}, frame=locals_[f], decreases='n',
                      budget={'stack': 1024}, body=[['alloc', 'n'], [
                          'if', f'n >= {d}', [['call', g, f'n-{d}']], []]])
    verified = verify({'functions': fns})
    for root in fns:
        traces = []
        for n in range(13):
            f, stack, heap, count = root, 0, 0, 0
            while True:
                stack += locals_[f] + 8
                heap += n
                count += 1
                if n < steps[f]:
                    break
                n -= steps[f]
                f = 'g' if f == 'f' else 'f'
            traces.append((stack, count, heap, 0, 3 * count - 1))
        check(verified[root] == tuple(map(max, zip(*traces))), (root, a, b))


def run():
    vcs = []
    result = verify(SUITE, emit=vcs.append)
    check(STACK.keys() == result.keys(), 'stack oracle missing functions')
    hits = sum(result[f].stack == expected for f, expected in STACK.items())
    check(hits == len(STACK), {f: result[f] for f in STACK if result[f].stack != STACK[f]})
    checks = [
        (all(vc['proved'] for vc in vcs) and any(' < ' in vc['goal'] for vc in vcs), 'VCs'),
        (result['batch'] == Cost(56, 16, 1088, 16, 49), 'batch'),
        (result['choice'] == Cost(152, 2, 64, 0, 22), 'choice'),
        (result['tree_traversal'] == Cost(272, 128, 2048, 0, 765), 'tree'),
        (result['merge_sort'].heap == 512 and result['merge_sort'].allocs == 15, 'merge'),
        (result['bubble_sort'] == Cost(64, 0, 0, 77, 551), 'bubble'),
        (result['binary_search'] == Cost(80, 0, 0, 7, 22), 'binary'),
        (result['insertion_sort'] == Cost(320, 0, 0, 45, 253), 'insertion'),
        (result['zero_trip'] == Cost(8, 0, 0, 0, 1), 'zero'),
        (verify(single(['while', {'a': 2, 'b': 3}, 'a > 0', 'a', [
            [[['alloc', 'b']], {'a': 'a-1', 'b': 'a'}]]]))['f'].heap == 5, 'simultaneous'),
        (verify(change('fib', params={'n': [0, 100]}, budget={'stack': 1600}))['fib'].work
         > 2**64, 'no cost wrap'),
        (verify(loop('i-1'))['f'].iters == 3, 'finite loop'),
    ]
    for ok, label in checks:
        check(ok, label)
    bad(SUITE, 'state limit', limit=25)
    count = len(STACK) + len(checks) + 1
    for a in range(1, 4):
        for b in range(1, 4):
            differential(a, b)
            count += 1
    caught = 0
    for program in nonterminating():
        bad(program, 'rank VC')
        caught += 1
    for program, why in invalid():
        bad(program, why)
        count += 1
    print('tests_passed', count + caught)
    print('nonterm_caught', caught)
    print('stack_bound_accuracy_pct', hits * 100 / len(STACK))
    print('rank_vcs', len(vcs))


def bench():
    samples = []
    for _ in range(11):
        start = perf_counter_ns()
        for _ in range(25):
            verify(SUITE)
        samples.append((perf_counter_ns() - start) / 25 / len(STACK) / 1000)
    print('verifier_loc', len((HERE / 'verify.py').read_text().splitlines()))
    print('verify_us_per_fn', round(median(samples), 3))


if __name__ == '__main__':
    run()
    bench()
