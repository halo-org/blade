"""Check Direct release code shapes, dynamic traps and proof mutations."""
from pathlib import Path
from tempfile import TemporaryDirectory

from test_bootstrap import BOUNDS, ROOT, SOURCES, run

GUARD = bytes.fromhex('48 39 d1 0f 83')  # cmp rcx,rdx; jae trap
LOOP = bytes.fromhex('4d 39 ca 0f 83')   # cmp r10,r9; jae exit


def program(body, helpers=''):
    return f'''(module Cases (export main) (import) {helpers}
      (fn main (params) u64 (uses linux)
        (bounds (stack 8192) (heap 8192) (steps 100000))
        (body {body})))'''


def pair(tmp, source, expected):
    src = tmp/'cases.blade'
    src.write_text(source)
    images = []
    for mode in 'dev', 'release':
        elf = tmp / mode
        run(tmp/'blade_rel', '--mode=' + mode, src, '-o', elf)
        run(elf, expected=expected)
        images.append(elf.read_bytes())
    return images


def loops(tmp):
    good = '''(let s (mmap 16)) (var h u64 0)
        (for i 0 (len s) (body (put s i i) (set! h (+ h (at s i)))))
        (return h)'''
    dev, rel = pair(tmp, program(good), 120)
    assert dev.count(GUARD) == 2 and GUARD not in rel and LOOP in rel
    for width in (8, 16, 32, 64):
        _, rel = pair(tmp, program(good.replace('(mmap 16)', f'(view-as u{width} (mmap {2*width}))')), 120)
        assert GUARD not in rel and LOOP in rel
    pair(tmp, program(good.replace('mmap 16', 'mmap 0')), 0)
    prefix = '(let s (mmap 3)) (let short (mmap 1)) '
    for body in [
        '(put s (+ i 1) 0)',              # offset, not the guarded value
        '(put short i 0)',                # different descriptor
        '(set! i 3) (put s i 0)',         # dirty induction variable
        '(let i 3) (put s i 0)',          # shadowed index
        '(let s short) (put s i 0)',      # shadowed slice
        '(set! s short) (put s i 0)',     # reassignment
        '(call shrink s short) (put s i 0)',
        '(let x (at s (+ i 1))) (put s i x)',  # mixed safe and unsafe sites
    ]:
        helpers = f'''(fn shrink (params (a (mut-slice u8)) (b (mut-slice u8))) unit
                        (uses (write a) (read b)) {BOUNDS} (body (set! a b) (return unit)))'''
        src = program(prefix + f'(for i 0 (len s) (body {body})) (return 0)', helpers)
        _, rel = pair(tmp, src, 255)
        assert GUARD in rel, body
    _, rel = pair(tmp, program(prefix + '(for i 0 4 (body (put s i 1))) (return 0)'), 255)
    assert GUARD in rel
    # Slice parameters point to descriptors. A second parameter may alias
    # the first and shorten it inside the loop despite distinct names.
    helper = f"""(fn alias (params (a (mut-slice u8)) (b (mut-slice u8))
                                   (small (mut-slice u8))) u64
        (uses (read a small) (write b)) {BOUNDS}
        (body (for i 0 (len a) (body (set! b small) (let x (at a i)))) (return 0)))"""
    _, rel = pair(tmp, program(prefix + '(return (alias s s short))', helper), 255)
    assert GUARD in rel
    return program(good)


def arithmetic(tmp):
    tests = [
        '(== (* a 8) 808)', '(== (/ a 8) 12)', '(== (% a 8) 5)',
        '(== (% wide 4294967296) 101)', '(== (% wide 9223372036854775808) 101)',
        '(== (/ wide 9223372036854775808) 1)', '(== (% a 1) 0)',
        '(== (i64 (/ neg 2)) (i64 (- 0 (argc))))', '(== (% neg 2) (i64 0xffffffffffffffff))',
        '(== (* narrow 256) 0)', '(== (+ (+ a (* a 4)) 7) 512)',
        # A literal whose bytes resemble a shift must not trigger LEA folding.
        '(== (+ a (* 0x02e0c148 1)) (+ a 0x02e0c148))',
    ]
    checks = ' '.join(f'(when (not {expr}) (body (return {i})))'
                      for i, expr in enumerate(tests, 1))
    _, rel = pair(tmp, program(f'''(var a u64 101) (var wide u64 0x8000000000000065)
        (var neg i64 0xfffffffffffffffd) (var narrow u8 101)
        {checks} (when (< a 100) (body (return 42))) (return 0)'''), 0)
    for pattern in ('48 c1 e0 03', '48 c1 e8 03', '25 07 00 00 00',
                    '48 8d 44 81 07', '48 83 f8 64 0f 83'):
        assert bytes.fromhex(pattern) in rel, pattern
    for expr in ('(/ (argc) 0)', '(% (argc) 0)', '(>> (u8 (argc)) 8)', '(<< (argc) 64)'):
        pair(tmp, program(f'(return {expr})'), 255)


def leaves(tmp):
    funcs = f'''(fn pick (params (p bool) (x u64) (y u64)) u64 (uses) {BOUNDS}
                  (body (when p (body (return x))) (return y)))
                (fn get (params (a (slice u8)) (j u64)) u8 (uses (read a)) {BOUNDS}
                  (body (return (at a j))))'''
    body = '(return (pick (== (argc) 1) (get "abc" 2) (get "abc" 0)))'
    _, rel = pair(tmp, program(body, funcs), 99)
    assert bytes.fromhex('48 0f 45 c1') in rel and bytes.fromhex('49 89 e3') in rel
    # No lazy evaluation: even an unselected argument can trap.
    pair(tmp, program(body.replace('"abc" 0', '"abc" 3'), funcs), 255)
    protected = funcs.replace('(body (return (at a j)))',
        '(spec (requires (< j (len a))) (ensures (== result (at a j)))) (body (return (at a j)))')
    _, rel = pair(tmp, program(body, protected), 99)
    assert bytes.fromhex('49 89 e3') not in rel


def mutations(tmp, source):
    direct = ROOT/'src/direct.blade'
    test = tmp/'case.blade'
    test.write_text(source)
    for old, new, status in [
        ('(Inst 15 1 0 8 3)', '(Inst 16 1 0 8 3)', 6),  # weak guard
        ('(Inst 2 5 0 1 0)', '(Inst 2 5 0 2 0)', 6),   # wrong increment
        ('0xca394d 3', '0xd1394d 3', 8),              # reversed compare
    ]:
        text = direct.read_text()
        assert text.count(old) == 1
        mutant = tmp/direct.name
        mutant.write_text(text.replace(old, new))
        sources = [mutant if p == direct else p for p in SOURCES]
        run(tmp/'blade1', '--mode=dev', *sources, '-o', tmp/'mutant')
        out = tmp/'rejected'
        run(tmp/'mutant', '--mode=release', test, '-o', out, expected=status)
        assert not out.exists()


if __name__ == '__main__':
    with TemporaryDirectory() as d:
        tmp = Path(d)
        run(ROOT/'bootstrap.sh', tmp)
        good = loops(tmp)
        arithmetic(tmp)
        leaves(tmp)
        mutations(tmp, good)
        print('loop_traps=10 proof_mutations_rejected=3 release_shapes=1')
