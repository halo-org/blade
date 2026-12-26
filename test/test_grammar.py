"""Check EBNF predictions, native acceptance, erasure slots and canonical output."""
from random import Random
import re
import sys
from tempfile import TemporaryDirectory
from time import perf_counter
from statistics import median

from native_cli import Blade, ROOT, forms
import predict
import grammar_examples

FILES = sorted((ROOT/'grammar/examples').glob('*.blade'))
BOUNDS = '(bounds (stack 128) (heap 0) (steps 4096))'
SPEC = '(spec (requires (<= n 64)) (ensures (== result n)))'
PROOF = '(proof (show (<= n 64)) (by monotone n))'


def module(decl):
    return f'(module Sys (export run) (import io) {decl})'


def function(body='(return n)', slots='', bounds=BOUNDS):
    return module(f'(fn run (params (n u64)) u64 (uses) {bounds} {slots} (body {body}))')


def tokens(source):
    # Independent scanner; keep quotes and escaped characters, fuse form heads.
    ts = []
    i = 0
    while i < len(source):
        m = re.match(r'[ \n\t\r]+|\([ \n\t\r]*[^() \t\n\r]+|\)|"(?:[^"\\]|\\.)*"|[^() \n\t\r"]+',
                     source[i:])
        if not m:
            return []
        s = m[0]
        i += len(s)
        if s[0] in ' \t\n\r':
            continue
        if s[0] == '(':
            s = '('+s[1:].lstrip(' \t\n\r')
        elif i < len(source) and source[i] not in '() \t\n\r':
            return []
        ts.append(s)
    return ts


def negatives():
    for d in ['(effect E)', '(effect E (op f (params)))', '(op f (params) u64)',
              '(effect E (op f (params) u64 (body (return 0))))']:
        yield module(d)
    for expr in ['(handle x)', '(handle x (with E))', '(handle x (with E (state s)))',
                 '(handle x (with E (op f (params) u64)))',
                 '(handle x (with E (state) (op f (params) u64 (body))))']:
        yield function(f'(return {expr})')
    yield function('(escape)')
    for header in ['(pure) (pure) (export) (import)', '(pure true) (export) (import)',
                   '(export) (pure) (import)', '(export) (import) (pure)']:
        yield f'(module X {header} (meta k 0))'
    yield from ['', ';comment', '()', '(module)', '((module X))', '(opaque A (export a))',
                '(module X (import) (export) (meta a true))', '(module X (export) (import))',
                '(module X (export) (const x u8 1))', '(module X (export (f)) (import))',
                '(module X (export) (import) prose)', function()+' extra', function()+function(),
                function()[:-1], function()+')', function()+'; notes', '// notes\n'+function(),
                '/* note */'+function(), '(module X (export a) (import ;bad\n) (meta a 1))']
    for decl in ['(axiom)', '(axiom hw)', '(axiom "mmio" true)', '(meta "description")',
                 '(meta target)', '(type T)', '(const N 0)', '(record X (a u8))',
                 '(struct S (generic T) (v T 0))', '(struct S (generic) (v T))',
                 '(enum E (generic T) (Some 0 T))', '(enum E (generic) u8 (V 0))',
                 '(struct S (a u64 0))', '(struct S (layout 8 8) (a u64))',
                 '(struct S (layout 8 8) (inv) (x u64 0))', '(struct S (layout 8 8) (inv true))',
                 '(struct S (layout 8) (a u64 0))', '(enum E u8 (A))', '(enum E u8)',
                 '(type S (slice u32 64))', '(type A (array u8))', '(type S (mut-slice))',
                 '(type V (vec u32 x))', '(type T (ref u8 4))', '(fn f (params) u64 (body))',
                 '(fn run (params) u64 (bounds) (uses) (body))']:
        yield module(decl)
    for decl in ['(meta note true)', '(const N u64 0)', '(type U u64)',
                 '(struct S (layout 8 8) (x u64 0))', '(enum E u8 (A 0))']:
        yield module(decl+' (axiom late true)')
    yield function()[:-1]+' (axiom late true))'
    for slot in [SPEC+SPEC, PROOF+PROOF, PROOF+SPEC, '(spec)', '(proof)',
                 '(spec (requires true))', '(spec (requires) (ensures true))',
                 '(spec (ensures true) (requires true))', '(proof (return n))', '(proof (by))',
                 '(body)', '(requires true)', '(invariant true)', '(uses)']:
        yield function(slots=slot)
    for bad in ['(stack x)', '', '(bounds (heap 0) (stack 1) (steps 10))',
                '(bounds (stack 0) (heap 0))', '(bounds (stack -1) (heap 0) (steps 1))']:
        yield function(bounds=bad)
    for stmt in ['(let x)', '(var x)', '(set x 1)', '(set! 3 n)', '(set! (old n) n)',
                 '(return)', '(return n n)', '(while n)', '(if true (body))', '(when 1 (return n))',
                 '(cond)',
                 '(cond (body))',
                 '(cond (on true (body)))',
                 '(cond (on (body)) (body))',
                 '(cond (on true 0 (body)) (body))',
                 '(cond (on true (body)) (body) (body))',
                 '(on true (body))',
                 '(match)',
                 '(match n)',
                 '(match (case A (body)))',
                 '(match n (case (body)))',
                 '(match n (case A x y (body)))',
                 '(match n (case A x))',
                 '(match n (case A (body)) (body))',
                 '(case A (body))',
                 '(for i 0 (body))', '(for i 0 n (invariant) (body))', '(call)', '(call 1)',
                 '(proof (by ok))', '(put n i)', '(assert)', '(by)', '(meta ct true)']:
        yield function(stmt)
    for expr in ['0x', '0Xff', '0xz', '00', '012', '-2', '1abc', 'x-y.', 'a..b', 'x-',
                 'a--b', 'a#', 'nil', '#t', '"unterminated', '"bad\\q"', '"raw\nline"',
                 '"a"b', '"\x00"', 'a\x00', '(1 2)', '(+ 1)', '(- n 1 2)', '(not true false)',
                 '(old)', '(or true false true)', '(len a b)', '(at x)', '(ref a b)', '(= a b)',
                 '(field n 1)', '(true)', '(false)', '(body n)', '(! n)', '(| n)']:
        yield function(f'(return {expr})')


def positives():
    yield module('(effect E (op f (params (a u64)) u64 (uses) (spec (ensures (== result a)))))')
    yield function('(return (handle (E.f) (with E (state s) (op f (params) u64 (body (escape n))))))')
    yield module('(struct S (layout 8 8) (handle u64 0)) (fn f (params (handle u64)) u64 '
                 + BOUNDS + ' (body (return (escape (state (with (op (effect handle))))))))')
    yield '(module X (pure) (export) (import) (meta k 0))'
    yield module('(struct S (layout 8 8) (pure u64 0)) (fn f (params (pure u64)) u64 '
                 + BOUNDS + ' (body (return (pure pure))))')
    yield module('(struct R (generic T) (inv (<= self.n 4)) (n u8) (items (array T 4))) '
                 '(instance Bytes R u8)')
    yield module('(enum Result (generic T E) u16 (Ok 0 T) (Err 1 E)) '
                 '(instance Outcome Result u64 u32)')
    yield function('(cond (on false (body)) (on (== n 1) (body (return 2))) (body (return 3)))')
    yield function('(match (f n) (case None (body)) (case Some x (body (return x))))')
    yield function('(match n (case A (body (cond (on true (body)) (body)))))')
    yield module('(struct S (layout 8 8) (inv (< self.x 11) (ok self)) (x u64 0)) '
                 '(fn run (params (s S)) u64 (bounds (stack 64) (steps 64)) '
                 '(spec (ensures (== result s.x))) (body (set! s.x E.Zero) (return s.x)))')
    for slots in ['', SPEC, PROOF, SPEC+PROOF]:
        yield function(slots=slots)
    for op in '+ - * / % == != < <= > >= & | ^ << >> and or at'.split():
        yield function(f'(return ({op} n 0x1F))')
    yield function(r'(return "a (b); \"ok\"\\\n")')
    yield module('(const heap-size u64 0x1000) (type io.byte_slice (slice u8))')
    yield module('(axiom clock (monotone ticks))')
    yield module('(axiom hw true) (axiom clock (monotone ticks)) (enum Value u32 (Nil 0) (Number 1 u64))')
    yield module('(struct S (layout 16 8) (ptr u64 0) (size u64 8))')
    yield module('(fn run (params (os linux) (a (mut-slice u8))) u64 (uses linux (write a)) '
                 +BOUNDS+' (body (let fd (openat os 0 "x" 0 0)) (let p (mmap os 4096)) '
                 '(let n (read fd a)) (call write 1 a) (call close fd) (call munmap p 4096) '
                 '(when (== (argc) 1) (body (call exit_group 2))) (return (argv 0))))')
    yield function('(var arr (array u8 8)) (var i u64 0) (while (< i n) (invariant (<= i n)) '
                   '(decreases (- n i)) (body (put arr i 0) (set! i (+ i 1)))) (return i)')
    yield function('(var s T) (set! (field s x) n) (assert true) (by simp) (return (f (ref s)))')
    yield function('(for i 0 n (body)) (set! (at a 0) 1) (return (foo-bar.baz_2 n))')


def run_cli(blade, mode, *paths, data=None, expected=0):
    encoded = data.encode() if data is not None else None
    return blade.run(mode, *paths, data=encoded, expected=expected).decode()


def verify(exe, bench):
    full = predict.Grammar('blade.ebnf')
    core = predict.Grammar('blade_core.ebnf')
    assert full.count <= 45 and core.count <= 45
    predict.check_tables([forms((ROOT/'src'/f'{m}.blade').read_bytes())[0] for m in ('lex', 'parse')])
    assert len(FILES) == 5
    print(f'grammar_productions={full.count} core_productions={core.count} LL1_conflicts=0')
    bad = list(negatives())
    assert len(bad)==len(set(bad)) and len(bad)>=50
    good = list(positives())
    for source in bad+good:
        ok = source in good
        for mode, grammar in [('fmt',full),('core',core)]:
            assert grammar.accepts(tokens(source))==ok, (mode,source)
            run_cli(exe, mode, data=source, expected=0 if ok else 3)
    run_cli(exe,'fmt',data=function('(return '+'(not '*260+'true'+')'*261),expected=3)
    assert run_cli(exe, 'fmt', data=function()) != function()
    marked = '(module X (pure) (export) (import) (meta k 0))'
    assert run_cli(exe, 'fmt', data=marked) == '(module X\n  (pure)\n  (export)\n  (import)\n\n  (meta k 0))\n'
    exe.canonical(FILES, core=False)
    # Blank lines appear before declarations, function bodies, and after loops followed by statements.
    src = function(
        '(when true (body (assert true) (for i 0 n (body (assert true))))) '
        '(for i 0 n (body (assert true))) (while false (body (assert true))) (return n)',
        SPEC+PROOF)
    src = src.replace('(import io)', '(import io) (axiom hw true) (meta note true)')
    formatted = run_cli(exe, 'fmt', data=src.replace(' ', '\n\n\n'))
    assert re.findall(r'\n\n +[(](\w+)', formatted) == ['axiom', 'meta', 'fn', 'body', 'while', 'return']
    assert '\n\n\n' not in formatted and '(when true\n        (body' in formatted
    assert '          (assert true)\n          (for i 0 n\n' in formatted
    # Flat single-action guards stay on one line up to 88 columns including closes.
    guard_src = function(
        '(when true (body (call step n))) '
        '(when true (body (set! n 1))) '
        '(when true (body (put a 0 1))) '
        '(when true (body (assert true))) '
        '(when true (body (let k 1))) '
        '(when true (body (return 1) (return 2))) '
        '(cond (on (== n 0) (body (return 0))) (body (return n))) '
        '(match x (case A (body (return 1))) (case B v (body (return v)))) '
        '(when (== n 0) (body (return n)))')
    guard_fmt = run_cli(exe, 'fmt', data=guard_src)
    assert guard_fmt == run_cli(exe, 'fmt', data=guard_fmt)
    for flat in [
        '      (when true (body (call step n)))',
        '      (when true (body (set! n 1)))',
        '      (when true (body (put a 0 1)))',
        '      (when true (body (assert true)))',
        '        (on (== n 0) (body (return 0)))',
        '        (case A (body (return 1)))',
        '        (case B v (body (return v))))',
        '      (when (== n 0) (body (return n))))))',
    ]:
        assert flat in guard_fmt, flat
    assert '      (when true\n        (body\n          (let k 1)))' in guard_fmt
    assert '      (when true\n        (body\n          (return 1)\n          (return 2)))' in guard_fmt
    # Exact 88 vs 89 column boundary, including indent and trailing closes.
    fit88 = run_cli(exe, 'fmt', data=function(f'(when x (body (return {"a" * 54})))'))
    over89 = run_cli(exe, 'fmt', data=function(f'(when x (body (return {"a" * 55})))'))
    line88 = f'      (when x (body (return {"a" * 54})))))' + ')'
    assert len(line88) == 88 and line88 in fit88
    assert f'      (when x\n        (body\n          (return {"a" * 55}))))))' in over89
    rng = Random(17)
    total=0
    for f in FILES:
        src=f.read_text()
        ts=tokens(src)
        total += len(ts)+sum(t.startswith('(') for t in ts)
        assert full.accepts(ts)
        in_core = f.stem!='sha256'
        assert core.accepts(ts)==in_core
        run_cli(exe,'core',f,expected=0 if in_core else 4)
        fmt=run_cli(exe,'fmt',f)
        assert fmt==src==run_cli(exe,'fmt',data=fmt)
        perturbed = ''.join(rng.choice([' ', '\r\n', '\t']) +
                            ('( '+t[1:] if t.startswith('(') else t) for t in ts)
        assert run_cli(exe,'fmt',data=perturbed)==src
        assert run_cli(exe,'audit',data=perturbed)==run_cli(exe,'audit',f)
    audit=run_cli(exe,'audit',*FILES)
    assert audit.count('(fn ')==audit.count('(spec')==6 and '(axiom put8 ' in audit
    assert not any(t in audit for t in ['(proof','(body','(invariant'])
    assert run_cli(exe, 'audit', data=function(slots=SPEC)) == run_cli(exe, 'audit', data=function(slots=SPEC+PROOF))
    print(f'negative_rejections={len(bad)} tests_passed={len(bad)+len(good)+len(FILES)} spec_audit_lines={len(audit.splitlines())}')
    grammar_examples.run()
    if bench:
        samples = []
        for _ in range(11):
            start = perf_counter()
            exe.canonical(FILES, core=False)
            samples.append(1000 * (perf_counter() - start))
        print(f'total_tokens_5_progs={total} native_fmt_5_files_ms={median(samples):.3f}')


def main():
    with TemporaryDirectory() as temp:
        verify(Blade(temp), '--bench' in sys.argv)


if __name__ == '__main__':
    main()
