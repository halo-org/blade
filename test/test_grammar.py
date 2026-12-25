"""Check EBNF predictions, native acceptance, erasure slots and canonical output."""
import os
from pathlib import Path
from random import Random
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT/'grammar/tool'
sys.path.insert(0, str(TOOL))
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
    yield from ['', ';comment', '()', '(module)', '((module X))', '(opaque A (export a))',
                '(module X (import) (export) (meta a true))', '(module X (export) (import))',
                '(module X (export) (const x u8 1))', '(module X (export (f)) (import))',
                '(module X (export) (import) prose)', function()+' extra', function()+function(),
                function()[:-1], function()+')', function()+'; notes', '// notes\n'+function(),
                '/* note */'+function(), '(module X (export a) (import ;bad\n) (meta a 1))']
    for decl in ['(axiom)', '(axiom hw)', '(axiom "mmio" true)', '(meta "description")',
                 '(meta target)', '(type T)', '(const N 0)', '(record X (a u8))',
                 '(struct S (a u64 0))', '(struct S (layout 8 8) (a u64))',
                 '(struct S (layout 8) (a u64 0))', '(enum E u8 (A))', '(enum E u8)',
                 '(type S (slice u32 64))', '(type A (array u8))', '(type S (mut-slice))',
                 '(type V (vec u32 x))', '(type T (ref u8 4))', '(fn f (params) u64 (body))',
                 '(fn run (params) u64 (bounds) (uses) (body))']:
        yield module(decl)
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
    for slots in ['', SPEC, PROOF, SPEC+PROOF]:
        yield function(slots=slots)
    for op in '+ - * / % == != < <= > >= & | ^ << >> and or at'.split():
        yield function(f'(return ({op} n 0x1F))')
    yield function(r'(return "a (b); \"ok\"\\\n")')
    yield module('(const heap-size u64 0x1000) (type io.byte_slice (slice u8))')
    yield module('(enum Value u32 (Nil 0) (Number 1 u64)) (axiom clock (monotone ticks))')
    yield module('(struct S (layout 16 8) (ptr u64 0) (size u64 8))')
    yield module('(fn run (params (os linux) (a (mut-slice u8))) u64 (uses linux (write a)) '
                 +BOUNDS+' (body (let fd (openat os 0 "x" 0 0)) (let p (mmap os 4096)) '
                 '(let n (read fd a)) (call write 1 a) (call close fd) (call munmap p 4096) '
                 '(when (== (argc) 1) (body (call exit_group 2))) (return (argv 0))))')
    yield function('(var arr (array u8 8)) (var i u64 0) (while (< i n) (invariant (<= i n)) '
                   '(decreases (- n i)) (body (put arr i 0) (set! i (+ i 1)))) (return i)')
    yield function('(var s T) (set! (field s x) n) (assert true) (by simp) (return (f (ref s)))')
    yield function('(for i 0 n (body)) (set! (at a 0) 1) (return (foo-bar.baz_2 n))')


def run_cli(exe, *args, data='', expected=0):
    r = subprocess.run([exe, *args], input=data.encode(), capture_output=True, timeout=12)
    assert r.returncode == expected, (args, r.returncode, data[:250], r.stderr)
    return r.stdout.decode()


def verify(exe, bench):
    full = predict.Grammar('blade.ebnf')
    core = predict.Grammar('blade_core.ebnf')
    assert full.count <= 45 and core.count <= 45
    assert predict.header(full) == (TOOL/'table.h').read_text(), 'regenerate: python3 grammar/tool/predict.py'
    assert len(FILES) == 5
    print(f'grammar_productions={full.count} core_productions={core.count} LL1_conflicts=0')
    bad = list(negatives())
    assert len(bad)==len(set(bad)) and len(bad)>=50
    good = list(positives())
    for source in bad+good:
        ok = source in good
        for mode, grammar in [('parse',full),('core',core)]:
            assert grammar.accepts(tokens(source))==ok, (mode,source)
            run_cli(exe, mode, '-', data=source, expected=0 if ok else 1)
    run_cli(exe,'parse','-',data=function('(return '+'(not '*260+'true'+')'*261),expected=1)
    run_cli(exe,'check','-',data=function(),expected=1)
    run_cli(exe,'check',*FILES)
    rng = Random(17)
    total=0
    for f in FILES:
        src=f.read_text()
        ts=tokens(src)
        total += len(ts)+sum(t.startswith('(') for t in ts)
        assert full.accepts(ts)
        in_core = f.stem!='sha256'
        assert core.accepts(ts)==in_core
        run_cli(exe,'core',f,expected=0 if in_core else 1)
        fmt=run_cli(exe,'fmt',f)
        assert fmt==src==run_cli(exe,'fmt','-',data=fmt)
        perturbed = ''.join(rng.choice([' ', '\r\n', '\t']) +
                            ('( '+t[1:] if t.startswith('(') else t) for t in ts)
        assert run_cli(exe,'fmt','-',data=perturbed)==src
        assert run_cli(exe,'audit','-',data=perturbed)==run_cli(exe,'audit',f)
    audit=run_cli(exe,'audit',*FILES)
    assert audit.count('(fn ')==audit.count('(spec')==6 and '(axiom put8 ' in audit
    assert not any(t in audit for t in ['(proof','(body','(invariant'])
    assert run_cli(exe,'audit','-',data=function())==run_cli(exe,'audit','-',data=function(slots=PROOF))
    print(f'negative_rejections={len(bad)} tests_passed={len(bad)+len(good)+len(FILES)} spec_audit_lines={len(audit.splitlines())}')
    grammar_examples.run()
    if bench:
        metrics = run_cli(exe,'bench',*FILES)
        assert f'total_tokens_5_progs={total}\n' in metrics
        print(metrics,end='')


def verify_scanners(temp, flags, bench):
    # Compile the same parser with each scanner backend. Compare full
    # preorder nodes and rejection offsets, not just exit statuses.
    def build(*args):
        subprocess.run([os.environ.get('CC','cc'), *flags, *args], cwd=TOOL, check=True)

    objects = []
    for mode in ('scalar', 'sse2'):
        obj = temp/f'{mode}.o'
        name = f'-Dparse=parse_{mode}'
        build(name, f'-DS1_{mode.upper()}', '-c', 'parse.c', '-o', obj)
        objects.append(obj)
        if bench:
            exe = temp/mode
            build(name, 'main.c', 'format.c', obj, '-o', exe)
            metrics = run_cli(exe, 'bench', *FILES)
            rate = re.search(r'^parse_mb_s=([\d.]+)$', metrics, re.M).group(1)
            print(f'parse_mb_s_{mode}={rate}')
    probe = temp/'compare'
    build('-I.', ROOT/'test/grammar_scanners.c', 'parse.c', *objects, '-o', probe)
    subprocess.run([probe, *FILES], check=True, timeout=90)


def main():
    with TemporaryDirectory() as temp:
        exe = Path(temp)/'s1'
        flags = ['-std=c11','-Wall','-Wextra','-Werror','-pedantic','-O3']
        if '--sanitize' in sys.argv:
            flags += ['-O1','-g','-fsanitize=address,undefined','-fno-sanitize-recover=all']
        subprocess.run([os.environ.get('CC','cc'),*flags,'main.c','format.c','parse.c','-o',exe],
                       cwd=TOOL,check=True)
        verify(exe, '--bench' in sys.argv)
        verify_scanners(Path(temp), flags, '--bench' in sys.argv)


if __name__ == '__main__':
    main()
