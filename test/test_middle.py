"""Native differential and pipeline checks for the Blade middle-end bodies."""
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

from test_frontend import MODULES, ROOT, TOOL, read, run, translate

MIDDLE = [ROOT / 'src' / (s + '.blade') for s in ('check', 'mir', 'vcgen')]


def fn(body, params='(x u32)', result='u32', uses='', spec='', name='f', steps=10000,
       stack=128, heap=0):
    return f'''(fn {name} (params {params}) {result} (uses {uses})
    (bounds (stack {stack}) (heap {heap}) (steps {steps})) {spec} (body {body}))'''


def module(*decls):
    return '(module T (export f) (import) ' + ' '.join(decls) + ')'


CONTRACT = '(spec (requires (< x 100)) (ensures (> result x)))'
ARRAY = '(a (slice u32)) (i u64)'
MUT = '(a (mut-slice u32)) (i u64)'
LOOP = '''(var i u64 0)
    (while (< i 10) (invariant (<= i 10)) (decreases (- 10 i))
      (body (set! i (+ i 1)))) (return i)'''


def examples():
    # Expected VC kinds are in program order. A reported site must replay.
    yield module(fn('(return x)')), [], False
    yield module('(const C u32 9)', fn('(return (/ x C))')), [3], False
    yield module(fn('(return x)', spec='(spec (requires true) (ensures (== result (old x))))')), [9], False
    yield module(fn('(return (+ x 1))')), [1], True
    yield module(fn('(return (+ x 1))', spec=CONTRACT)), [1, 9], False
    yield module(fn('(return x)', spec=CONTRACT)), [9], True
    yield module(fn('(return (/ 10 x))')), [3], True
    yield module(fn('(return (% x 5))')), [3], False
    yield module(fn('(return (/ x y))', '(x i8) (y i8)', 'i8')), [3, 1], True
    yield module(fn('(return (<< x 32))')), [4, 1], True
    yield module(fn('(return (>> x 31))')), [4], False
    yield module(fn('(return (at a i))', ARRAY, uses='(read a)')), [2], True
    yield module(fn('(return (at a i))', ARRAY, uses='(read a)',
                    spec='(spec (requires (< i (len a))) (ensures true))')), [2, 9], False
    yield module(fn('(put a i 7) (return 0)', MUT, uses='(write a)')), [2], True
    yield module(fn('(assert (!= x 0)) (return x)')), [10], True
    yield module(fn('(var y u32 x) (when (< x 5) (body (set! y 5))) (return y)',
                    spec='(spec (requires true) (ensures (>= result 5)))')), [9], False
    yield module(fn('''(var y u32 x) (if (== x 0) (body (set! y 2)) (body (set! y 1)))
                       (return (/ 100 y))''')), [3], False
    yield module(fn('(return (or (== x 0) (== (/ x x) 1)))', result='bool')), [3], False
    yield module(fn('(return (and (!= x 0) (== (/ x x) 1)))', result='bool')), [3], False
    yield module(fn(LOOP, result='u64')), [5, 6, 1, 7, 8, 1], False
    yield module(fn(LOOP.replace('(<= i 10)', '(< i 10)'), result='u64')), [5, 6, 1, 7, 8, 1], True
    yield module(fn(LOOP.replace('(+ i 1)', '(+ i 0)'), result='u64')), [5, 6, 1, 7, 8, 1], True
    yield module(fn('(var y u64 0) (for i 0 10 (body (set! y (+ y i)))) (return y)',
                    result='u64', spec='(spec (requires true) (ensures (== result 45)))')), [1, 1, 9], False
    yield module(fn('(return x)', name='id', stack=8, steps=8), fn('(return (id x))')), [], False
    yield module(fn('(var v u32 0) (when true (body (let r (ref v)))) (set! v x) (return v)')), [], False
    yield module(fn('(let b (move a)) (return (at b i))', MUT, uses='(read a)')), [2], True
    yield module('(struct Pair (layout 8 4) (inv (<= self.a (field self b))) (a u32 0) (b u32 4))', fn('(return (+ 1 2))')), [1], False
    yield module(fn('(return 0xffffffffffffffff)', result='u64')), [], False


def rejected():
    for body in ('(return unknown)', '(return true)', '(let z 2) (let z 3) (return x)',
                 '(return (+ x true))', '(let v x) (set! v x) (return v)',
                 '(var v u32 0) (let r (ref v)) (set! v x) (return v)',
                 '(var v u32 x) (let r (borrow_mut v)) (return v)',
                 '(var v u32 x) (let r (ref v)) (let q (borrow_mut v)) (return x)',
                 '(return (ref x))', '(return 4294967296)', '(return 18446744073709551616)',
                 '(when true (body (let y 3))) (return y)', '(return (bad x))'):
        yield module(fn(body))
    yield module(fn('(return x)', stack=3))
    yield module('(const C u8 256)', fn('(return x)'))
    yield module(fn('(return x)', spec='(spec (requires (== result x)) (ensures true))'))
    yield module(fn('(for i i 4 (body)) (return x)'))
    yield module(fn('(return x)', heap=8))
    yield module(fn('(return x)', steps=1))
    yield module('(struct S (layout 8 8) (inv (< self.typo 1)) (x u64 0))', fn('(return x)'))
    yield module(fn(LOOP, result='u64', steps=100))
    yield module(fn(LOOP.replace('(decreases (- 10 i))', ''), result='u64'))
    yield module(fn('(return (at a i))', ARRAY))
    yield module(fn('(put a i 1) (return 0)', MUT, uses='(read a)'))
    yield module(fn('(put a i 1) (return 0)', ARRAY, uses='(write a)'))
    yield module(fn('(let b (move a)) (return (at a i))', MUT, uses='(write a)'))
    yield module(fn('(let b (ref a)) (put a i 1) (return 0)', MUT, uses='(write a)'))
    yield module(fn('(return 0)', '(a (mut-slice u32)) (b (mut-slice u32))',
                    uses='(write a b)', name='both', stack=32, steps=8),
                 fn('(return (both a a))', MUT, uses='(write a)'))
    yield module(fn('(return x)', name='id', stack=8, steps=8), fn('(return (id true))'))
    for fields in ('(a u32 0) (b u32 0)', '(a u32 1)', '(a u32 8)', '(a u32 0) (a u32 4)'):
        yield module('(struct Pair (layout 8 4) ' + fields + ')', fn('(return x)'))


def bootstrap(tmp, boot, positive, negative):
    from test_lisp0 import build
    vm = build(tmp / 'vm')
    binary = tmp / 'checker'
    subprocess.run([vm, boot, *MODULES, *MIDDLE, ROOT / 'test/middle_driver.blade',
                    '-o', binary], check=True, timeout=30)
    cases = [(text, 2 if fails else 0) for text, _, fails in positive]
    cases.extend((text, 1) for text in negative)
    for text, expected in cases:
        p = subprocess.run([binary], input=text.encode(), capture_output=True, timeout=5)
        assert p.returncode == expected, (text, expected, p.returncode, p.stderr[:500])
    print(f'{len(cases)} bootstrapped native fixtures, ELF bytes={binary.stat().st_size}')


def verify(tmp):
    flags = [os.environ.get('CC', 'cc'), '-O2', '-std=gnu11', '-Wall', '-Wextra', '-Werror']
    s1, native = tmp / 's1', tmp / 'middle'
    subprocess.run([*flags, 'parse.c', 'format.c', 'main.c', '-o', s1], cwd=TOOL, check=True)
    for mode in ('core', 'check'):
        subprocess.run([s1, mode, *MIDDLE], check=True)
    translated = ['SLICE(u64); typedef uint16_t v_u16;']
    for path in MODULES + MIDDLE:
        translated.extend(translate(read(path)))
    (tmp / 'translated.h').write_text('\n'.join(translated))
    if '--sanitize' in sys.argv:
        flags.extend(['-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-g'])
    subprocess.run([*flags, '-I', tmp, ROOT / 'test/middle_native.c', '-o', native], check=True)
    arithmetic = int(subprocess.check_output([native, 'arithmetic']))
    assert arithmetic == 2 * 256 * 256 * 7
    loc = spec = 0
    for path in MIDDLE:
        data = path.read_bytes()
        assert run(native, 'fmt', data) == data
        assert run(native, 'audit', data) == run(s1, 'audit', data)
        nesting = 0
        for line in data.decode().splitlines():
            loc += 1
            if nesting or line.strip().startswith('(spec'):
                spec += 1
                nesting += line.count('(') - line.count(')')
        assert nesting == 0
    positive, negative = list(examples()), list(rejected())
    for text, kinds, fails in positive:
        rows = run(native, 'fmt', text.encode())
        p = subprocess.run([native], input=rows, capture_output=True, timeout=5)
        assert not p.returncode, (text, p.stderr[:500])
        lines = p.stdout.decode().splitlines()
        assert [int(s.split()[1]) for s in lines if s.startswith('V ')] == kinds, (text, lines)
        assert (lines[-1] != 'B 0') == fails, (text, lines)
    for text in negative:
        p = subprocess.run([native], input=text.encode(), capture_output=True, timeout=5)
        assert p.returncode == 1, (text, p.returncode, p.stderr[:500])
    if '--boot' in sys.argv:
        bootstrap(tmp, sys.argv[sys.argv.index('--boot') + 1], positive, negative)
    print(f'{len(positive)} pipelines, {len(negative)} rejections, {arithmetic} arithmetic cases')
    print(f'checker_mir_vcgen_loc={loc} spec_lines={spec} core_subset_valid=1')


if __name__ == '__main__':
    with TemporaryDirectory() as directory:
        verify(Path(directory))
