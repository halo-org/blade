"""Check EBNF predictions, native acceptance, erasure slots and canonical output."""
from ast import literal_eval
from itertools import chain
from random import Random
import re
import sys

from native_cli import Blade, checked, median_ns, workspace
import predict
import grammar_examples

FILES = grammar_examples.FILES
BOUNDS = '(bounds (stack 128) (heap 0) (steps 4096))'
SPEC = '(requires (<= n 64)) (ensures (== result n))'
PROOF = '(proof run (show (<= n 64)) (assert (== result n)))'


def module(decl):
    return f'(module Sys (export run) (import io) {decl})'


def function(body='(return n)', slots='', bounds=BOUNDS, proof=''):
    signature = f'(contract run (params (n u64)) (returns u64) (uses) {bounds} {slots})'
    return module(f'{signature} (fn run (n) {body}) {proof}')


TOKEN = re.compile(r"""\((?=[ \n\t\r]*[()])|[ \n\t\r]+|\([ \n\t\r]*[^() \t\n\r]+|\)|"(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*'|[^() \n\t\r"']+""")


def tokens(source):
    # Independent scanner; keep quotes and escaped characters, fuse form heads.
    ts = []
    i = 0
    while i < len(source):
        m = TOKEN.match(source, i)
        if not m:
            return []
        s = m[0]
        i = m.end()
        if s[0] in ' \t\n\r':
            continue
        if s[0] == '(':
            s = '('+s[1:].lstrip(' \t\n\r')
        elif i < len(source) and source[i] not in '() \t\n\r':
            return []
        ts.append(s)
    return ts


def concise_pairs():
    # One edit per pair, e.g. distinguish a destructuring parameter from
    # a list of typed parameters, and a field projection from an index.
    cases = [
        (module('(contract f (params (pair Pair)) (returns u64)) (fn f (((mut x) (y _))) x)'), '(y _)', '(y)'),
        (function('(let ((mut a) (_ b)) n) b'), '(mut a)', '(mut (a b))'),
        (function('(match n (case (Some ((mut x) _)) x))'), '((mut x) _)', '((mut x))'),
        (function('(match n (case (or A B) n) (case _ 0))'), '(or A B)', '(or A (B _))'),
        (function('(fn f ((a u64) (b u64)) (+ a b)) (f n n)'), '(b u64)', 'b'),
        (module('(contract f (params (r (mut-ref Row))) (returns u64)) (fn f (r) r.n)'), '(mut-ref Row)', '(mut-ref (ref Row))'),
        (module('(contract run (params (f (mut-ref Frame)) (reply u64)) (returns u64) (uses (write f))) (fn run (f reply) '
                '(resume f reply (handle (fetch reply) '
                '(with Bus (op ask ((x u64)) u64 (escape x))))))'),
         '(escape x)', '(escape (let y x))'),
        (function('(touch (mut-ref (at rows n cell))) n'), '(at rows n cell)', '(at rows n 0)'),
        (function('(set! (at rows n cell) n) n'), '(at rows n cell)', '(at rows n (cell n))'),
    ]
    for good, before, after in cases:
        assert good.count(before) == 1
        yield good, good.replace(before, after)


def negatives():
    for declaration in ['(macro f ())', '(macro f (x (rest xs) y) x)',
                        '(macro f ((rest x) (rest y)) x)', '(macro f ((rest)) x)',
                        '(test name (assert true))', '(test "empty" ())',
                        '(test "bad" ((g)) (assert true))']:
        yield module(declaration)
    for statement in ['(mut x)', '(mut x n n)', '(defer)', '(return (mut x n))']:
        yield function(statement)
    for declaration in ['(fn f (params) u64 0)', '(fn f (params (x u64)) u64 x)',
                        '(fn f ())', '(fn f () u64 (body 0))',
                        '(effect E (op f (params) u64))',
                        '(fn f (generic T (needs add (params (x T)) T)) () T 0)']:
        yield module(declaration)
    for body in ['(for i 0 n)', '(when n (body (return n)))', '(while n (body))',
                 '(for i 0 n (body (assert true)))', '(match n (case Some x (body x)))',
                 '(match n (case (Some x)))', '(match n (case (or A B)))',
                 '(handle x (with E (op f () u64 (body 0))))']:
        yield function(body)
    for obsolete in ['(call sink n)', '(var x u64 n)', '(put a 0 n)',
                     '(return (field p x))', '(set! (field p x) n)']:
        yield function(obsolete)
    yield module('(fn f ((x u64)) u64 (uses) (bounds (stack 32) (steps 16)) x)')
    yield module('(effect E (op read ((p T)) u64))')
    yield module('(contract f (generic T (needs less ((x T) (y T)) bool)) (params (x T)) (returns T))')
    yield function(slots='(spec (ensures (== result n)))')
    yield function('(spec (ensures (== result n))) n')
    for proof in ['(proof run)', '(proof run (return n))', '(proof run (by))', '(proof (by ok))']:
        yield function(proof=proof)
    yield module('(meta checked-slices true)')
    yield module('(fn f () u64 (meta ct true) 0)')
    yield module('(const X u64 (comptime))')
    yield module('(const X u64 (comptime 1 2))')
    yield function('(let () n) n')
    yield function('(let (x) n) x')
    yield function('(let ((a b)) n) a')
    yield function('(let (x 4) n) x')
    yield function('(match n (case (Some) 0))')
    yield function('(match n (case (or A) 0))')
    yield function('(match n (case (or A 1) 0))')
    yield function('(match n (case (or A (Some x)) 0))')
    yield module('(fn f (((x y))) x)')
    for bad in ['(fn x)', '(fn ((x)) 0)', '(fn (x (y u64)) x)', '(fn () x y)',
                '(fn ((x u64)))', '(fn name (params) true)', '(())']:
        yield function(bad)
    yield module('(ct)')
    yield module('(contract f (params) (returns u64) (ct true))')
    yield module('(contract f (params) (returns u64) (stack-fuel x))')
    yield module('(contract f (params) (returns u64) (intrinsic))')
    yield module('(contract f (params) (returns u64) (checked-slices))')
    yield module('(checked-slices true)')
    yield module('(arm64-linux false)')
    yield module('(rows)')
    yield module('(source M)')
    yield function('(let (mut) n) n')
    yield function('(let (mut x y) n) n')
    yield function('(let x (type u64 n n)) x')
    yield function('(at xs 0 n n)')
    yield function('(set! (at xs 0 1) n) n')
    yield module('(type Invalid (mut-ref Item Extra))')
    yield function('(return (mut-ref a b))')
    for d in ['(effect E)', '(effect E (op f ()))', '(op f () u64)',
              '(effect E (op f () u64 (return 0)))']:
        yield module(d)
    for expr in ['(handle x)', '(handle x (with E))', '(handle x (with E (state s)))',
                 '(handle x (with E (op f () u64)))',
                 '(handle x (with E (state) (op f () u64 unit)))']:
        yield function(f'(return {expr})')
    yield function('(if true)')
    for bad in ['(if true n n n)', '(f n (let x 0))', '(when true (body n))', '(cond (on true) n)',
                '(handle x (with E (op f () u64 (let x))))']:
        yield function(bad)
    for header in ['(pure) (pure) (export) (import)', '(pure true) (export) (import)',
                   '(export) (pure) (import)', '(export) (import) (pure)']:
        yield f'(module X {header} (checked-slices))'
    yield from ['', ';comment', '()', '(module)', '((module X))', '(opaque A (export a))',
                '(module X (import) (export) (checked-slices))', '(module X (export) (import))',
                '(module X (export) (const x u8 1))', '(module X (export (f)) (import))',
                '(module X (export) (import) prose)', function()+' extra', function()+function(),
                function()[:-1], function()+')', function()+'; notes', '// notes\n'+function(),
                '/* note */'+function(), '(module X (export a) (import ;bad\n) (checked-slices))']
    for decl in ['(struct S (open-record) (open-record) (n u64))',
                 '(struct S (open-record true) (n u64))', '(struct S (n u64) (open-record))',
                 '(axiom)', '(axiom hw)', '(axiom "mmio" true)', '(meta "description")',
                 '(meta checked-slices)', '(type T)', '(const N 0)', '(record X (a u8))',
                 '(struct S (generic T) (v T 0))', '(struct S (generic) (v T))',
                 '(enum E (generic T) (Some 0 T))', '(enum E (generic) u8 (V 0))',
                 '(struct S (a u64 0))', '(struct S (layout 8 8) (a u64))',
                 '(struct S (layout 8 8) (inv) (x u64 0))', '(struct S (layout 8 8) (inv true))',
                 '(struct S (layout 8) (a u64 0))', '(enum E u8 (A))', '(enum E u8)',
                 '(type S (slice u32 64))', '(type A (array u8))', '(type S (mut-slice))',
                 '(type V (vec u32 x))', '(type T (ref u8 4))', '(contract f (params) (returns u64) (bounds (stack 8) (steps 1)) (requires))',
                 '(contract run (params) (returns u64) (bounds) (uses))']:
        yield module(decl)
    for decl in ['(checked-slices)', '(const N u64 0)', '(type U u64)',
                 '(struct S (layout 8 8) (x u64 0))', '(enum E u8 (A 0))']:
        yield module(decl+' (axiom late true)')
    yield function()[:-1]+' (axiom late true))'
    for slot in [SPEC+SPEC, PROOF+PROOF, PROOF+SPEC, '(spec)', '(proof)',
                 '(spec (requires true))', '(spec (requires) (ensures true))',
                 '(spec (ensures true) (requires true))', '(proof (return n))', '(proof (by))',
                 '(body)', '(requires)', '(invariant true)', '(uses)']:
        yield function(slots=slot)
    for bad in ['(stack x)', '(bounds (steps))', '(bounds (heap 0) (stack 1) (steps 10))',
                '(bounds (stack 0) (heap 0))', '(bounds (stack -1) (heap 0) (steps 1))']:
        yield function(bounds=bad)
    for stmt in ['(let x)', '(var x)', '(set! x 1 n) (return n)', '(set! 3 n)', '(set! (old n) n)',
                 '(return)', '(return n n)', '(while n)', '(if true (body))', '(when 1)',
                 '(cond)', '(cond (body))', '(cond (on true (body)))',
                 '(cond (on (body)) (body))', '(cond (on true 0 (body)) (body))',
                 '(cond (on true (body)) (body) (body))', '(on true (body))', '(match)',
                 '(match n)', '(match (case A (body)))', '(match n (case (body)))',
                 '(match n (case A x y (body)))', '(match n (case A))',
                 '(match n (case A (body)) (body))', '(case A (body))',
                 '(for i 0 (body))', '(for i 0 n (invariant) (body))', '(call)', '(call 1)',
                 '(proof (by ok))', '(put n i)', '(assert)', '(by)', '(meta ct true)']:
        yield function(stmt)
    for expr in ['0x', '0Xff', '0xz', '00', '012', '-2', '1abc', 'x-y.', 'a..b', 'x-',
                 'a--b', 'a#', 'nil', '#t', '"unterminated', '"bad\\q"', '"raw\nline"',
                 '"a"b', '"\x00"', 'a\x00', '(1 2)', '(+ 1)', '(- n 1 2)', '(not true false)',
                 '(old)', '(or false)', '(len a b)', '(at x)', '(ref a b)', '(= a b)',
                 '(field n 1)', '(true)', '(false)', '(body (return))', '(! n)', '(| n)']:
        yield function(f'(return {expr})')


def positives():
    yield function('(mut x n) (mut y (type u64 x)) (set! y 1) y')
    yield function('(defer (set! n 0) (close n)) n')
    yield function('(test n) (macro n) (rest n) n')
    yield module('(const X u64 (comptime (+ 20 22)))')
    yield module('(const T (array u8 8) (comptime (body (let (mut t) (type (array u8 8))) '
                 '(for i 0 8 (set! (at t i) (u8 i))) t)))')
    yield function('(let (a b) n) (+ a b)')
    yield function('(let ((mut l) (h _)) n) (+ h l)')
    yield function('(let ((a _) (_ b)) (type Box n)) (+ a b)')
    yield function('(match n (case None 0) (case (Some x) x))')
    yield function('(match n (case (or Add Sub Mul) 1) (case (or Div Rem) 2) (case _ 0))')
    yield function('(match n (case (Some (a b)) (let c (+ a b)) c) (case None 0))')
    yield module('(contract f (params (pair Pair) (box Box)) (returns u64)) '
                 '(fn f ((x y) ((a _) (_ d))) (+ a d x y))')
    yield function('(fn zero () 0) (fn above ((x u8)) (> x 5)) (return (zero))')
    yield function('(fold n 0 (fn ((a u64) (x u8)) (+ a (u64 x))))')
    yield function('(fold n 0 (fn (a x) (+ a (u64 x))))')
    yield function('(fn large (r) (> r.id n)) (large n)')
    yield function('(fn f (  (x u64) ) (spec (ensures (== result x))) x) (f n)')
    yield module('(contract f (params) (returns u64) (ct) (intrinsic sha256-block)) (fn f () 0)')
    yield module('(contract f (params) (returns u64) (stack-fuel 1)) (fn f () 0)')
    yield module('(checked-slices) (linear-memory) (arm64-linux "p")')
    yield '(module M (export) (import) (arm64 (ret 30)))'
    yield module('(struct Row (rows u64) (source u64))')
    yield function('(source n) (arm64 n)')
    yield function('(let (mut i) n) (set! i 2) i')
    yield function('(let x (type u64 n)) (let (mut y) (type u8 2)) x')
    yield function('(let (mut xs) (type (array Row 2))) (set! (at xs 0 n) n) (at xs 0 n)')
    yield module('(contract swap (params (a (mut-ref Item)) (b (ref Item))) (returns unit)) '
                 '(fn swap (a b) (swap (mut-ref x) (ref y)))')
    yield module('(contract f (params) (returns u64)) (fn f () unit)')
    for slots, proof in [('', ''), (SPEC, ''), ('', PROOF), (SPEC, PROOF)]:
        yield function(slots=slots, bounds='', proof=proof)
    yield module('(struct S (open-record) (n u64))')
    yield module('(struct S (open-record) (generic T) (n T))')
    yield module('(struct S (open-record) (layout 8 8) (n u64 0))')
    for expr in ['(return (body n))', '(if true n 3)', '(cond (on true n) 0)',
                 '(let v (match n (case A x) (case (B y) y))) v', '(f n) (return n)']:
        yield function(expr)
    for expr in ['n', '(let x n) (+ x 1)', '(f n)', '(op n)', '(escape n)', '(return (escape n n))']:
        yield function(expr)
    yield module('(struct S (x u8) (y u64))')
    yield module('(struct S (inv (< self.x 8)) (x u8))')
    for op in '+ * & | ^ and or'.split():
        yield function(f'(return ({op} n n n n))')
    yield function('(return (or true false true))')
    yield module('(effect E (contract f (params (a u64)) (returns u64) (uses) '
                 '(ensures (== result a))))')
    for body in ['unit', '1', '(let x 1) (+ x 1)']:
        yield function(f'(handle x (with E (op f () u64 {body})))')
    yield function('(return (handle (E.f) (with E (state s) (op f () u64 (escape n)))))')
    # A user-defined resume is still an ordinary call.
    yield module('(contract resume (params (x u64)) (returns u64)) (fn resume (x) x) '
                 '(contract run (params) (returns u64)) (fn run () (resume 42))')
    yield module('(struct S (layout 8 8) (handle u64 0)) '
                 '(contract f (params (handle u64)) (returns u64) ' + BOUNDS + ') '
                 '(fn f (handle) (return (escape (state (with (op (effect handle)))))))')
    yield '(module X (pure) (export) (import) (checked-slices))'
    yield module('(struct S (layout 8 8) (pure u64 0)) '
                 '(contract f (params (pure u64)) (returns u64) ' + BOUNDS + ') '
                 '(fn f (pure) (return (pure pure)))')
    yield module('(struct R (generic T) (inv (<= self.n 4)) (n u8) (items (array T 4))) '
                 '(instance Bytes R u8)')
    yield module('(enum Result (generic T E) u16 (Ok 0 T) (Err 1 E)) '
                 '(instance Outcome Result u64 u32)')
    yield function('(cond (on false (body)) (on (== n 1) (body (return 2))) (body (return 3)))')
    yield function('(match (f n) (case None unit) (case (Some x) (return x)))')
    yield function('(match n (case A (cond (on true (body)) (body))))')
    yield module('(struct S (layout 8 8) (inv (< self.x 11) (ok self)) (x u64 0)) '
                 '(contract run (params (s S)) (returns u64) (bounds (stack 64) (steps 64)) '
                 '(ensures (== result s.x))) (fn run (s) (set! s.x E.Zero) (return s.x))')
    for slots, proof in [('', ''), (SPEC, ''), ('', PROOF), (SPEC, PROOF)]:
        yield function(slots=slots, proof=proof)
    for op in '+ - * / % == != < <= > >= & | ^ << >> and or at'.split():
        yield function(f'(return ({op} n 0x1F))')
    yield function(r'(return "a (b); \"ok\"\\\n")')
    yield module('(const heap-size u64 0x1000) (type io.byte_slice (slice u8))')
    yield module('(axiom clock (monotone ticks))')
    yield module('(axiom hw true) (axiom clock (monotone ticks)) (enum Value u32 (Nil 0) (Number 1 u64))')
    yield module('(struct S (layout 16 8) (ptr u64 0) (size u64 8))')
    yield module('(contract run (params (os linux) (a (mut-slice u8))) (returns u64) '
                 '(uses linux (write a)) ' + BOUNDS + ') '
                 '(fn run (os a) (let fd (openat os 0 "x" 0 0)) (let p (mmap os 4096)) '
                 '(let n (read fd a)) (let _ (write 1 a)) (let _ (close fd)) (let _ (munmap p 4096)) '
                 '(when (== (argc) 1) (let _ (exit_group 2))) (return (argv 0)))')
    yield function('(let (mut arr) (type (array u8 8))) (let (mut i) (type u64 0)) '
                   '(while (< i n) (invariant (<= i n)) '
                   '(decreases (- n i)) (set! (at arr i) 0) (set! i (+ i 1))) (return i)')
    yield function('(let (mut s) (type T)) (set! s.x n) (assert true) (by simp) (return (f (ref s)))')
    yield function('(for i 0 n unit) (set! (at a 0) 1) (return (foo-bar.baz_2 n))')


def grammar_controls(grammar):
    assert grammar.count == 84
    # None of the old heads may have an action, even in unreachable contexts.
    rows = grammar.machine()
    for word in ('call', 'put', 'var', 'field', 'meta', 'input-node'):
        index = grammar.terms.index(f'"({word}"')
        assert all(row[index] == 0 for row in rows), word
    # Introduce FIRST/FIRST and FIRST/FOLLOW collisions. Each must
    # fail during table construction, not just reject a particular input.
    for rule, extra in [('parameter', ['member', 'member']), ('options?', ['nativeattr']),
                        ('state?', ['method']), ('proof?', ['item']),
                        ('binding', ['name', 'binding']), ('step', ['decreases', 'step'])]:
        altered = grammar.rules | {rule: grammar.rules[rule] + [extra]}
        try:
            predict.predict(altered, grammar.terms)
        except AssertionError as error:
            assert str(error).startswith(f'LL(1) conflict: {rule} on '), error
        else:
            raise AssertionError(f'accepted ambiguous {rule}')


def legacy_controls(exe, grammars):
    pairs = [('call sink n', '(sink n)'), ('put xs 0 n', '(set! (at xs 0) n)'),
             ('var x u64 n', '(let (mut x) (type u64 n))'), ('field p x', 'p.x'),
             ('meta checked-slices true', '(checked-slices)')]
    commands = [('fmt',), ('core',), ('inspect',), ('audit', '--status'), ('mutate', '--all')]
    for legacy, modern in pairs:
        head = legacy.split()[0]
        wrapper = module if head == 'meta' else function
        clean = wrapper(modern)
        for grammar in grammars:
            assert grammar.accepts(tokens(clean)), clean
        for mode in ('fmt', 'core'):
            exe.text(mode, data=clean)
        for gap in ('', ' \r\n  '):
            source = wrapper(f'({gap}{legacy})')
            for grammar in grammars:
                assert not grammar.accepts(tokens(source)), source
            exe.input.write_text(source)
            prefix = source[:source.index(legacy)]
            line, col = prefix.count('\n') + 1, len(prefix.rsplit('\n', 1)[-1]) + 1
            for command in commands:
                p = checked(exe.exe, *command, exe.input, status=3, error=None)
                assert not p.stdout and p.stderr.decode().splitlines()[:2] == [
                    f"error[E003]: syntax error: unexpected '{head}'",
                    f'  --> {exe.input}:{line}:{col}'], (command, source, p.stderr)
    print(f'legacy_rejections={2 * len(pairs) * len(commands)}')


def canonical_tokens(stream):
    """The writer moves ct to the end of options and emits stack-fuel first."""
    stack = [[]]
    for token in stream:
        if token.startswith('('):
            stack.append([[token]])
        elif token == ')':
            form = stack.pop()
            if form[0] == ['(contract']:
                for index in range(1, len(form) - 1):
                    key, following = form[index][0], form[index + 1][0]
                    if (key == '(ct' and following in ('(extern', '(uses', '(bounds') or
                            key == '(intrinsic' and following == '(stack-fuel'):
                        form[index], form[index + 1] = form[index + 1], form[index]
            stack[-1].append(list(chain.from_iterable(form)) + [token])
        else:
            stack[-1].append([token])
    assert len(stack) == 1
    return list(chain.from_iterable(stack[0]))


def check_machine(exe, full, core):
    valid, invalid = predict.check_predictions(full)
    core_valid, core_invalid = predict.check_predictions(core)
    # A shared continuation can be reached through a vec alternative in
    # Full but through a different prefix in Core. Exercise both witnesses.
    assert all(full.accepts(stream) for stream in core_valid)
    valid |= core_valid
    assert not (valid & core_invalid)
    # A few synthetic expansions spelling '(' followed by a name re-lex
    # as a fused head. Compare the actual scanner stream to native output.
    for accepted, streams in [(True, valid), (False, invalid | core_invalid)]:
        for stream in sorted(streams):
            source = ' '.join(stream)
            scanned = tokens(source)
            expected = full.accepts(scanned)
            if expected != accepted:
                # A bare group token followed by x fuses into a legal call.
                assert '( x' in source and '(x' in scanned and not accepted, source
            formatted = exe.text('fmt', data=source, expected=0 if expected else 3)
            if expected:
                assert tokens(formatted) == canonical_tokens(scanned), (source, formatted)
    for declaration in ['(macro twice (x) (+ x x))', '(macro zero () 0)',
                        '(macro sum (x y (rest tail)) (+ x y tail))',
                        '(macro all ((rest args)) (run args))',
                        '(test "greets" (assert true))',
                        '(test "all rows fit" ((g (ref Generator))) (assert (fits g)))']:
        source = module(declaration)
        stream = tokens(source)
        assert full.accepts(stream) and core.accepts(stream)
        formatted = exe.text('fmt', data=source)
        assert tokens(formatted) == stream and exe.text('fmt', data=formatted) == formatted
    # Exercise the single Full-only type production in every generated
    # context, including nested types, independent of the table numbering.
    different = [stream for stream in valid if not core.accepts(stream)]
    assert different and all('(vec' in stream for stream in different)
    for stream in sorted(different):
        exe.text('core', data=' '.join(stream), expected=4)
    print(f'native_machine_accepts={len(valid)} native_machine_rejects={len(invalid | core_invalid)} '
          f'full_only={len(different)}')


def lexical_boundaries(exe, grammars):
    # A quoted atom may touch a parenthesis but never a bare atom. Exercise
    # tiny byte literals one character at a time, including escaped quotes.
    examples = ['""', r'"\n"', r'"\\"', r'"\""', '"# ; ( )"']
    examples += [f'"{chr(i)}"' for i in range(32, 127) if chr(i) not in '"\\']
    examples += [r'"\r"', r'"\t"', r"'\n'", r"'\r'", r"'\t'", r"'\\'", r"'\''", r"'\0'"]
    examples += [f"'{chr(i)}'" for i in range(32, 127) if chr(i) not in "'\\"]
    for literal in examples:
        source = function(f'(return {literal})')
        scanned = tokens(source)
        assert all(g.accepts(scanned) for g in grammars), literal
        formatted = exe.text('fmt', data=source)
        assert tokens(formatted) == scanned and literal in formatted
        bad = function(f'(return {literal}x)')
        assert not tokens(bad)
        exe.text('fmt', data=bad, expected=3)
    for escape in 'abefvx0123456789':
        source = function(f'(return "\\{escape}")')
        assert all(not g.accepts(tokens(source)) for g in grammars)
        exe.text('fmt', data=source, expected=3)
    for malformed in ["''", "'ab'", "'a", "'" * 3, "'\n'", r"'\q'", r"'\x00'", r"'\1'", r"'\"'", "'a''b'"]:
        source = function(f'(return {malformed})')
        assert all(not g.accepts(tokens(source)) for g in grammars)
        exe.text('fmt', data=source, expected=3)
    # Check the direct and comptime readers, then compare portable and
    # instruction-level targets byte for byte against decimal immediates.
    native = r"""(module Values (export main) (import)
        (const Controls u64 (comptime (+ '\t' '\r' '\n')))
        (contract main (params) (returns u64) (uses))
        (fn main () (mut x 'a') (set! x (+ x Controls)) (- x 129)))"""
    assert exe.text('test', data=native) == ''
    for target, source in [
            ('wasm32', r"""(module Scan (export run) (import)
                (contract run (params) (returns u32) (uses) (bounds (stack 128) (steps 512)))
                (fn run ()
                    (mut x (type u32 'a')) (set! x (+ x '\t' '\n' '\r' '\0')) x))"""),
            ('arm64', r"""(module Hello (export) (import)
                (arm64 (movz 0 'a' 0) (movz 8 '\t' 0) (svc)
                       (bytes ' ' 'A' '\\' '\'' '\0' '\n' '\r' '\t')))""")]:
        decimal = re.sub(r"'(?:\\.|[^'\\])'", lambda m: str(ord(literal_eval(m[0]))), source)
        images = []
        for i, text in enumerate((source, decimal)):
            exe.input.write_text(text)
            image = exe.input.with_name(f'{target}-{i}')
            exe.run('build', f'--target={target}', exe.input, '-o', image)
            images.append(image.read_bytes())
        assert images[0] and images[0] == images[1], target
    print(f'quoted_atom_pairs={len(examples)}')


def nesting_edges(exe, grammars):
    # The grammar itself has no nesting limit. The native stack permits
    # 256 levels including the module, function, return and leaf. Exercise
    # the continuations of both the first and last argument of a form.
    shapes = [('(not ', ')'), ('(+ ', ' n)'), ('(if true ', ' n)'),
              ('(f ', ')'), ('(at data ', ')'), ('(window data 0 ', ')')]
    accepted = rejected = 0
    for prefix, suffix in shapes:
        for depth in (1, 2, 31, 32, 127, 128, 249, 250, 251, 252, 253, 254, 255, 256):
            expr = prefix * depth + 'n' + suffix * depth
            text = function(f'(return {expr})')
            stream = tokens(text)
            assert all(g.accepts(stream) for g in grammars), text
            status = 0 if depth <= 252 else 3
            formatted = exe.text('fmt', data=text, expected=status)
            exe.text('core', data=text, expected=status)
            if not status:
                assert tokens(formatted) == stream, text
                assert exe.text('fmt', data=formatted) == formatted, text
                accepted += 1
            else:
                rejected += 1
    # Keep balanced lists and valid surrounding siblings. A missing or
    # surplus child must not be borrowed from a parent continuation.
    for pair in [('(not n)', '(not n n)'), ('(if true n n)', '(if true n)'),
                 ('(at data n)', '(at data)'), ('(== n 0)', '(== n 0 1)'),
                 ('(cond (on true n) n)', '(cond (on true n))'),
                 ('(match n (case A n))', '(match n (case A))')]:
        for depth in (0, 1, 2, 7, 31, 127):
            for i, leaf in enumerate(pair):
                nested = '(if true ' * depth + leaf + ' n)' * depth
                source = function(f'(let x {nested}) (return x)')
                stream = tokens(source)
                assert all(g.accepts(stream) == (i == 0) for g in grammars), source
                for mode in ('fmt', 'core'):
                    exe.text(mode, data=source, expected=3 * i)
                accepted += i == 0
                rejected += i == 1
    assert (accepted, rejected) == (96, 60)
    print(f'nested_accepts={accepted} nested_rejections={rejected}')


def expression_spans():
    # The marker identifies the first incompatible lookahead, not the
    # enclosing form. Keep the parent and all its siblings well formed.
    pairs = [('(not n)', '(not n ~extra)'), ('(at data n)', '(at data~)'),
             ('(if true n n)', '(if true n~)'), ('(if true n n)', '(if true n n ~extra)'),
             ('(== n 0)', '(== n 0 ~1)'), ('(cond (on true n) n)', '(cond (on true n)~)')]
    positions = [('(f ', ' n n)'), ('(f n ', ' n)'), ('(f n n ', ')'),
                 ('(if true ', ' n)'), ('(if true n ', ')')]
    shells = [('(not ', ')'), ('(at data ', ')'), ('(f 1 ', ' n)'), ('(if true ', ' n)')]
    for depth in (0, 1, 4, 15, 31, 63, 127, 239):
        for left, right in positions:
            for level in range(depth):
                begin, end = shells[level % len(shells)]
                left, right = begin + left, right + end
            for good, bad in pairs:
                template = function(f'(let x\r\n   {left}LEAF{right}) (return x)')
                yield template, good, bad


def type_spans():
    # Keep the same leaf in aliases, records, variants and signatures.
    # At each nesting level a slice resumes at a close, an array at a size.
    sites = ('(type Alias LEAF)', '(struct Pair (a LEAF) (b u64))',
             '(enum Item u8 (A 0 LEAF) (B 1))',
             '(contract x (params (n LEAF)) (returns u64)) (fn x (n) 0)',
             '(effect Read (contract load (params (n u64)) (returns LEAF)))')
    pairs = (('(ref Pair)', '(ref Pair ~extra)'), ('(slice u8)', '(slice~)'),
             ('(mut-ref Item)', '(mut-ref ~7)'), ('(array u64 3)', '(array u64~)'))
    for depth in (0, 1, 2, 15, 63, 127):
        nested = 'LEAF'
        for i in range(depth):
            nested = f'(slice {nested})' if i % 2 else f'(array {nested} 3)'
        for site in sites:
            template = module('(type Before u64)\r\n  ' + site.replace('LEAF', nested)
                              + '\n  (const After u64 0)')
            for good, bad in pairs:
                yield template, good, bad


def item_spans():
    # Each site resumes a different continuation after a complete item.
    # Vary both the enclosing depth and the production with the bad child.
    sites = ('(when true LEAF (use n))', '(for k 0 n (use k) LEAF)',
             '(while true LEAF (set! n 0))', '(let y (body LEAF n))',
             '(match n (case A LEAF) (case B n))',
             '(cond (on true (body LEAF n)) n)',
             '(handle x (with E (state s) (op f () u64 LEAF) (op g () u64 n)))')
    pairs = (('(let ((mut x) y) n)', '(let ((mut x)~) n)'),
             ('(set! (at a n cell) n)', '(set! (at a n ~3) n)'),
             ('(for i 0 n (invariant true) i)', '(for i 0 n (invariant~) i)'),
             ('(while true (decreases n) n)', '(while true (decreases n ~1) n)'),
             ('(match n (case (or A B) n))', '(match n (case (or A~) n))'),
             ('(fn f ((x u64)) x)', '(fn f ((x~)) x)'),
             ('(handle n (with E (op f () u64 n)))', '(handle n (with E (op f () u64~)))'),
             ('(assert (not false))', '(assert (not false) ~n)'))
    for depth in (0, 1, 2, 7, 16, 31, 63):
        nested = 'LEAF'
        for i in range(depth):
            nested = (f'(when true {nested} n)' if i % 2 else
                      f'(match n (case A n) (case B {nested}))')
        for site in sites:
            template = function(site.replace('LEAF', '\r\n  ' + nested) + ' (return n)')
            for good, bad in pairs:
                yield template, good, bad


def check_spans(exe, grammars, cases):
    compilers = (exe.exe.parent / 'blade1', exe.exe)
    valid = refused = 0
    for template, good, bad in cases:
        source = template.replace('LEAF', good)
        prefix, suffix = template.replace('LEAF', bad).split('~')
        broken = prefix + suffix
        line = prefix.count('\n') + 1
        column = len(prefix.rsplit('\n', 1)[-1]) + 1
        token = re.match(r'\)|\w+', suffix)[0]
        expected = [f"error[E003]: syntax error: unexpected '{token}'",
                    f'  --> {exe.input}:{line}:{column}']
        scanned = tokens(source)
        for mode, grammar in zip(('fmt', 'core'), grammars, strict=True):
            assert grammar.accepts(scanned)
            assert grammar.first_error(tokens(broken)) == len(tokens(prefix)), broken
            exe.input.write_bytes(source.encode())
            outputs = [checked(cc, mode, exe.input).stdout for cc in compilers]
            assert outputs[0] == outputs[1]
            if mode == 'fmt':
                assert tokens(outputs[0].decode()) == scanned
            valid += len(compilers)
            exe.input.write_bytes(broken.encode())
            errors = []
            for cc in compilers:
                p = checked(cc, mode, exe.input, status=3, error=None)
                assert not p.stdout and p.stderr.decode().splitlines()[:2] == expected, (
                    mode, broken, expected, p.stderr[:160])
                errors.append(p.stderr)
                refused += 1
            assert errors[0] == errors[1]
    return valid, refused


def continuation_spans(exe, grammars):
    valid, refused = check_spans(exe, grammars, expression_spans())
    assert valid == refused == 960
    print(f'continuation_native_accepts={valid} continuation_exact_errors={refused}')
    valid, refused = check_spans(exe, grammars, type_spans())
    assert valid == refused == 480
    print(f'type_native_accepts={valid} type_exact_errors={refused}')
    items = list(item_spans())
    sources = {template.replace('LEAF', leaf.replace('~', ''))
               for template, good, bad in items for leaf in (good, bad)}
    assert len(sources) == 2 * len(items) == 784
    valid, refused = check_spans(exe, grammars, items)
    assert valid == refused == 4 * len(items)
    print(f'item_native_accepts={valid} item_exact_errors={refused}')
    return len(sources)


def marked_forms(template, leaves):
    left, right = template.split('FOCUS')
    for leaf in leaves:
        child, close = leaf.split('~')
        yield left + '\r\n   ', child + '\n     ', close + right


def nested_forms(seed, layers):
    for depth in (0, 1, 2, 5, 12, 29, 61, 119):
        inner = seed
        for i in range(depth):
            inner = layers[i % len(layers)].replace('FOCUS', inner)
        yield inner


def continuations(sites, layers, leaves):
    for inner in nested_forms('FOCUS', layers):
        for site in sites:
            yield from marked_forms(site.replace('FOCUS', inner), leaves)


def resumed_forms():
    # Mark a position after a complete child. Its close must have restored
    # the parent continuation, including the optional next match arm.
    leaves = ('(not (at data n)~)', '(if true n (pick n)~)',
              '(at data (+ n 1) field~)', '(== n (f n)~)',
              '(cond (on true n) (f n)~)', '(match n (case A (f n))~)')
    sites = ('(if FOCUS n 0)', '(if true FOCUS 0)', '(if true 0 FOCUS)',
             '(cond (on true FOCUS) n)', '(match n (case A FOCUS) (case B n))',
             '(handle FOCUS (with E (op load () u64 n)))', '(fn ((x u64)) FOCUS)',
             '(body (let y FOCUS) y)')
    layers = ('(f 0 FOCUS n)', '(at data FOCUS)', '(not FOCUS)', '(if FOCUS n n)')
    # Wrap the original sites from the outside, preserving the leaf's
    # immediate parent even at the deepest nesting level.
    for depth in (0, 3, 8, 16, 32, 64, 128, 240):
        for site in sites:
            for i in range(depth):
                site = layers[i % len(layers)].replace('FOCUS', site)
            template = function(f'(let value {site}) (return value)')
            yield from marked_forms(template, leaves)

    # Resume at a size, another field or a sibling operation after a
    # complete type. Include both sides of a generic needs signature.
    sites = [module(decl) for decl in (
        '(struct Box (generic T) (data FOCUS) (next T))',
        '(enum Option (generic T) u8 (Some 1 FOCUS) (None 0))',
        '(contract g (generic T (needs f (contract (params (x FOCUS)) (returns T)))) (params (y T)) (returns T))',
        '(contract g (generic T (needs f (contract (params (x T)) (returns FOCUS))) (needs h (H T))) (params) (returns T))',
        '(contract g (generic T) (params (x FOCUS) (y T)) (returns T))',
        '(effect E (contract get (params (x FOCUS)) (returns T)) (contract put (params) (returns unit)))',
        '(effect E (contract get (params (x T)) (returns FOCUS) (uses (read x))))')]
    sites.append(function('(handle n (with E (state s) (op get () FOCUS (escape n))))'))
    layers = ('(array FOCUS 7)', '(slice FOCUS)', '(mut-slice FOCUS)')
    leaves = ('(ref T~)', '(mut-ref T~)', '(array (slice T) 31~)', '(slice (array T 2)~)')
    yield from continuations(sites, layers, leaves)

    # A writable binder is closed before the next pattern or the type
    # annotation. Re-enter both tuple and headed destructuring.
    sites = (function('(let (Pair FOCUS _) n) n'), function('(let ((mut a) FOCUS) n) n'),
             function('(match n (case (Some FOCUS) n) (case _ 0))'),
             module('(fn g ((Pair a FOCUS)) a)'))
    layers = ('(Pair _ FOCUS)', '((mut x) FOCUS)')
    yield from continuations(sites, layers, ('(mut slot~)',))

    # The same nested expressions can be followed by another contract,
    # a proof step, a method or a loop body instead of another argument.
    sites = (function(slots='(requires FOCUS true) (ensures true)'),
             function(slots='(ensures true FOCUS)', proof='(proof run (by simp))'),
             function(proof='(proof run (show FOCUS) (by simp))'),
             function('(for i 0 n (invariant true FOCUS) (decreases n) unit) n'),
             function('(while true (decreases FOCUS) unit) n'),
             function('(fn inner ((x T)) (spec (ensures FOCUS)) x) n'),
             module('(struct Box (generic T) (inv FOCUS true) (data T))'),
             module('(effect E (contract load (params) (returns T) (ensures FOCUS)) (contract save (params) (returns unit)))'))
    layers = ('(or false FOCUS)', '(if FOCUS true false)', '(f FOCUS n)')
    leaves = ('(old (get n)~)', '(<= n (len data)~)', '(not (== n 0)~)',
              '(if true (at data n) (old n)~)')
    yield from continuations(sites, layers, leaves)


def contextual_forms():
    # Contextual heads are labels here, not attributes or declarations.
    # Resume at an optional payload's close, a field offset, a binding's
    # type or the next operation requirement, including dotted names.
    sites = tuple(module(decl) for decl in (
        '(enum Event (generic T U) u16 (None 0) (state 0xff FOCUS) (op 256 U))',
        '(enum Result u8 (Ok 1 (slice T)) (handle 0 FOCUS))',
        '(struct S (layout 32 8) (escape FOCUS 0) (ct u64 24))',
        '(struct S (open-record) (generic T U) (with FOCUS) (pure U))',
        '(contract f (generic T U (needs lift (contract (params (state T)) (returns FOCUS)))) (params (x T)) (returns U))',
        '(contract f (generic T U (needs map (contract (params (pair FOCUS)) (returns U)))) (params) (returns T))',
        '(effect E (contract load (params (op FOCUS)) (returns T) (uses (read op))) (contract end (params) (returns T)))',
        '(effect E (contract load (params) (returns T)) (contract save (params (x FOCUS)) (returns T) (ensures true)))'))
    layers = ('(mut-slice FOCUS)', '(array FOCUS 0xff)', '(array FOCUS 2)')
    leaves = ('(array U 0x10~)', '(ref io.Stream~)', '(mut-ref io.Item~)', '(slice (ref T)~)')
    yield from continuations(sites, layers, leaves)

    # A mut binder nested inside a contextual pattern may be followed by
    # another binder, another parameter or a statement in a match arm.
    sites = (function('(let (state _ FOCUS tail) n) n'),
             function('(let ((op x y) FOCUS _) n) n'),
             function('(match n (case (or A B) 0) (case (with FOCUS) n))'),
             function('(match n (case (handle FOCUS _) n) (case _ 1))'),
             function('(handle n (with E (op get (((state FOCUS) T)) T n)))'),
             module('(test "load" (((ct FOCUS) T) (x U)) x)'),
             module('(fn f ((pure FOCUS)) x)'),
             module('(fn f (x ((op _) FOCUS)) x)'))
    layers = ('(escape FOCUS _)', '(_ FOCUS (mut y))', '(effect _ FOCUS)')
    yield from continuations(sites, layers, ('(mut cell~)',))

    # Calls with those same heads can also be complete expressions. A
    # close inside a proof, method or contract must restore that context.
    sites = (function(proof='(proof run (assert FOCUS) (by simp))'),
             function(proof='(proof run (decreases FOCUS) (show true))'),
             function('(fn ((op T)) (spec (requires FOCUS) (ensures true)) op) n'),
             function('(fn f (x y) (proof (by lemma FOCUS y)) x) n'),
             function('(handle (op n) (with E (op get () T (escape FOCUS n))))'),
             function('(while true (invariant FOCUS true) (decreases n) unit) n'),
             module('(effect E (contract get (params) (returns T) (requires FOCUS) (ensures true)))'),
             module('(struct S (layout 16 8) (inv true FOCUS) (state T 0))'))
    layers = ('(with FOCUS)', '(op n FOCUS)', '(pure (state FOCUS))')
    leaves = ('(len (source n)~)', '(comptime (effect n)~)',
              '(not (pure true)~)', '(if (op n) (with n) (state n)~)')
    yield from continuations(sites, layers, leaves)


def place_forms():
    # The same at head can be a writable place or the value passed to a
    # reference. Resume before its index, optional field or outer close.
    sites = (function('(set! (at FOCUS n key) n) n'),
             function('(set! (at rows FOCUS key) n) n'),
             function('(touch (mut-ref (at rows FOCUS))) n'),
             function('(let item (ref (at FOCUS n))) n'))
    layers = ('(+ 1 FOCUS)', '(window rows FOCUS n)', '(old FOCUS)')
    leaves = ('(- (len rows) 1~)', '(>> (at rows n) 1~)',
              '(% (f n) 4~)', '(if true (old n) (f n)~)')
    yield from continuations(sites, layers, leaves)


def step_forms():
    # An item can end a loop or a case, precede another step, or close a
    # body that supplies one expression. The first offending token still
    # belongs to the marked item, not to the enclosing sequence.
    sites = (function('FOCUS n'), function('(let y (body FOCUS n)) y'),
             function('(match n (case (or A B) FOCUS n) (case _ 1))'),
             function('(match n (case A 0) (case (Some x) FOCUS))'),
             function('(if true (body FOCUS n) n)'),
             function('(fn aux ((x u8)) (body FOCUS x)) n'),
             function('(handle x (with E (op get () u64 FOCUS n) (op next () u64 n)))'),
             function('(handle x (with E (state s) (op put ((v T)) unit FOCUS)))'),
             function('(for j 0 n (invariant true) (decreases n) FOCUS n) n'),
             function('(while true (invariant true) FOCUS) n'))
    layers = ('(when true FOCUS unit)', '(for i 0 1 FOCUS)', '(while false FOCUS unit)')
    leaves = ('(return (f n)~)', '(set! (at rows n field) (get n)~)',
              '(assert (not (empty n))~)', '(let ((mut x) y) (split n)~)')
    yield from continuations(sites, layers, leaves)

    # Resume from a nested type into either a value or a close. Lambda
    # and handler parameter lists can instead continue at another binder.
    sites = (module('(const table FOCUS (comptime (build 0)))'),
             module('(type Buffer FOCUS) (type Alias Buffer)'),
             function('(let (mut y) (type FOCUS)) y'),
             function('(let y (type FOCUS (read n))) y'),
             function('(fn ((x FOCUS) (y U)) (f x y)) n'),
             function('(fn rec ((x T) (op FOCUS)) (spec (ensures true)) x) n'),
             function('(handle x (with E (op get ((a FOCUS) (b T)) T a)))'),
             function('(handle x (with E (op set ((v T)) FOCUS (escape v))))'))
    layers = ('(array FOCUS 3)', '(slice FOCUS)', '(array FOCUS 0x80)')
    leaves = ('(mut-slice T~)', '(array (ref io.Cell) 5~)',
              '(slice (array u8 8)~)', '(mut-ref Buffer~)')
    yield from continuations(sites, layers, leaves)


def branch_forms():
    # Enter each position of a sequence with an optional next arm or a
    # required fallback. Alternate single expressions and two-level arms
    # so a close can resume either an expression or a statement list.
    sites = tuple(function(body) for body in (
        '(cond (on FOCUS n) (on false (body n)) n)',
        '(cond (on true n) (on FOCUS (body n)) (body 0))',
        '(cond (on true FOCUS) (on false 1) 2)',
        '(cond (on true n) (on false FOCUS) (body 0))',
        '(cond (on true n) (on false 1) FOCUS)',
        '(match FOCUS (case A n) (case _ 0))',
        '(match n (case (Some x) (let y FOCUS) y) (case None 0))',
        '(match n (case (or A B) n) (case _ (return FOCUS)))',
        '(when FOCUS (return n)) (return 0)',
        '(while FOCUS (invariant true) (decreases n) (step)) n',
        '(for i FOCUS n (invariant true) (step i)) n',
        '(for i 0 FOCUS (decreases n) (step i)) n'))
    layers = ('(cond (on true FOCUS) n)', '(if false 0 FOCUS)',
              '(match n (case (or A B) FOCUS) (case _ 0))')
    leaves = ('(ref (at cells n value)~)', '(!= (old n) (next n)~)',
              '(<< n (low mask)~)', '(comptime (if true 1 0)~)')
    yield from continuations(sites, layers, leaves)

    # Resume at an argument after a lambda body, a proof step or the
    # next method in a handler. The last two handler shapes also need to
    # unwind a stateful clause before reaching another with clause.
    sites = tuple(function(body) for body in (
        '(apply (fn (x y) FOCUS) n n)',
        '(apply n (fn ((x T)) (body (let y FOCUS) y)))',
        '(fold (fn f ((x T) (y T)) (spec (requires true) (ensures true)) FOCUS) n)',
        '(apply (fn f (x) (proof (show FOCUS) (by done)) x) n)',
        '(let f (fn ((v T)) (proof (by lemma v FOCUS)) v)) (f n)',
        '(handle FOCUS (with E (op next () u64 n)) (with F (op end () unit unit)))',
        '(handle n (with E (op next () u64 (return FOCUS)) (op end () unit unit)))',
        '(handle n (with E (op put ((x T)) T (escape x FOCUS n))))',
        '(handle n (with E (state s) (op put ((v T)) T (return FOCUS))) (with F (op end () T n)))',
        '(handle n (with E (state s) (op get () T (let x FOCUS) x)) (with F (op get () T n)))'))
    layers = ('(fn (y) FOCUS)', '(apply FOCUS n)', '(body (let tmp n) FOCUS)')
    leaves = ('(mut-ref (at rows n entry)~)', '(fn inner (v) (body v)~)',
              '(len (window rows 0 n)~)', '(match n (case (Some v) v) (case _ n)~)')
    yield from continuations(sites, layers, leaves)


def operand_forms():
    # After a binary operand, resume at the required second argument or
    # the close. Quoted parentheses in a leaf must not move the opener
    # reported for a missing close, even across nested comparisons.
    binary = '- / % << >> == != < <= > >='.split()
    sites = tuple(function(f'(return ({op} {args}))') for op in binary
                  for args in ('FOCUS n', 'n FOCUS'))
    layers = ('(>> FOCUS 1)', '(<= n FOCUS)', '(if FOCUS n 0)')
    leaves = ('(len "(value))"~)', '(at (fetch n) 0 field~)')
    yield from continuations(sites, layers, leaves)

    # Variadic forms require two expressions and then admit more. Check
    # both mandatory positions, an interior repeat and the last operand.
    variadic = '+ * & | ^ and or'.split()
    args = ('FOCUS n', 'n FOCUS', 'n 1 FOCUS 0', 'n 1 0 FOCUS')
    sites = tuple(function(f'(let x ({op} {values})) x')
                  for op in variadic for values in args)
    layers = ('(^ n FOCUS 1)', '(and true FOCUS)', '(or false true FOCUS)')
    leaves = ('(not (empty ") (" n)~)', '(% (len (items n)) 0xff~)')
    yield from continuations(sites, layers, leaves)


def reference_forms():
    # The same reference can appear as either a type or an expression.
    # Its close must restore the right continuation, not just the right
    # depth. Check bare names, qualified names and contextual keywords.
    leaves = tuple(f'({op} {name}~)' for op in ('ref', 'mut-ref')
                   for name in ('item', 'io.packet', 'state'))
    types = (
        module('(type View FOCUS) (const top View 0)'),
        module('(struct Frame (layout 32 8) (part FOCUS 8) (tail u64 24))'),
        module('(enum Call u8 (Read 0 FOCUS) (Write 1 u64))'),
        module('(contract read (generic T (needs open (contract (params (v T)) (returns FOCUS)))) (params (s T)) (returns T))'),
        module('(contract read (generic T (needs open (contract (params (v FOCUS) (w T)) (returns T)))) (params (s T)) (returns T))'),
        module('(effect Log (contract append (params (data FOCUS)) (returns unit) (uses (read data))))'),
        function('(let view (type FOCUS (fetch n))) (return n)'),
        function('(apply (fn ((view FOCUS) (size u64)) size) ptr n)'),
        function('(handle n (with Log (op peek () FOCUS (return n))))'))
    layers = ('(slice FOCUS)', '(array FOCUS 0x11)', '(mut-slice FOCUS)')
    yield from continuations(types, layers, leaves)

    values = (
        module('(axiom alias FOCUS (attach item)) (contract read (params) (returns u64)) (fn read () 0)'),
        module('(const defaultView View (comptime FOCUS))'),
        module('(struct Frame (inv (bound FOCUS) true) (part View))'),
        module('(effect Log (contract peek (params) (returns View) (ensures (aliases FOCUS result))))'),
        function('(let view (type View FOCUS)) (return n)'),
        function('(apply (fn ((view View)) FOCUS) ptr)'),
        function('(handle (peek) (with Log (op peek () View (escape FOCUS 0))))'),
        function('(set! (at views n ptr) FOCUS) (return n)'),
        function(proof='(proof run (by substitute n FOCUS) (by done))'))
    layers = ('(old FOCUS)', '(at (windows n) FOCUS ptr)', '(type View FOCUS)')
    yield from continuations(values, layers, leaves)


def optional_forms():
    # The close of a type may resume at an initializer or at the end of
    # the type expression. Cross both choices with continuations that
    # still need a sibling, a method, a proof step or a statement.
    contexts = (module('(const word Buffer (comptime CAST))'),
                module('(struct Page (inv (valid CAST) true) (entry u8))'),
                function('(let item CAST) (return item)'),
                function('(if true CAST (empty n))'),
                function('(handle CAST (with Cache (op fetch () Buffer n)))'),
                function(proof='(proof run (by rewrite CAST n) (show true))'))
    sites = tuple(site.replace('CAST', cast) for site in contexts
                  for cast in ('(type FOCUS)', '(factory (type FOCUS (load n)))'))
    layers = ('(array FOCUS 0x20)', '(mut-slice FOCUS)', '(slice FOCUS)')
    leaves = ('(slice io.Cell~)', '(mut-slice (ref Buffer)~)',
              '(array (array u8 4) 16~)', '(array (mut-ref io.Cell) 0xff~)')
    yield from continuations(sites, layers, leaves)

    # AT admits an optional field both as a place and as a value. Nest
    # complete AT and TYPE expressions in either required operand so a
    # field or initializer cannot migrate from the enclosing form.
    contexts = ('(set! TARGET n)', '(consume (ref TARGET))', '(consume (mut-ref TARGET))')
    targets = ('(at FOCUS n)', '(at rows FOCUS)',
               '(at (load FOCUS) n payload)', '(at entries FOCUS payload)')
    sites = tuple(function(site.replace('TARGET', target) + ' (return n)')
                  for site in contexts for target in targets)
    layers = ('(at FOCUS n)', '(at rows FOCUS index)', '(type Index FOCUS)')
    leaves = ('(at (load n) 1 payload~)', '(at rows (+ n 1) index~)',
              '(type (slice u8) (bytes ") (")~)', '(type Index (offset n)~)')
    yield from continuations(sites, layers, leaves)


def arm_forms():
    # Close an entire ON, not its last operand. Its parent may need the
    # fallback now or another arm first. Put the next COND in either
    # operand so the stacked continuations need not agree on which one.
    contexts = (function('(return VALUE)'), function('(let x VALUE) (use x)'),
                function('(while ready (decreases VALUE) (step)) n'),
                function('(match key (case Zero VALUE) (case _ n))'),
                function('(fn select (x y) (body VALUE)) n'),
                function('(handle n (with E (op get () T (escape VALUE))))'),
                function(slots='(requires VALUE) (ensures true)'),
                module('(const flag bool (comptime VALUE))'))
    shapes = ('(cond FOCUS n)', '(cond (on false n) FOCUS (on last 1) 0)')
    sites = tuple(site.replace('VALUE', shape) for site in contexts for shape in shapes)
    layers = ('(on true (cond FOCUS 0))', '(on (cond FOCUS false) (body n))')
    leaves = ('(on (ready n) (get n)~)', '(on (not done) (body (let x n) x)~)',
              '(on (next n) (if active 1 2)~)', '(on (empty n) ") (on "~)')
    yield from continuations(sites, layers, leaves)


def member_forms():
    # The opener for a missing member close is the contextual label,
    # even after many complete nested type forms. Exercise both inferred
    # fields and typed parameters before a sibling or the list close.
    sites = (module('(struct Packet (header T) FOCUS (tail U))'),
             module('(struct Frame (open-record) (size u32) FOCUS)'),
             module('(contract run (params (n u64) FOCUS (rest U)) (returns T))'),
             module('(contract f (generic T (needs op (contract (params (x T) FOCUS) (returns U)))) (params) (returns T))'),
             module('(effect Reader (contract read (params (s S) FOCUS (n u64)) (returns T)))'),
             module('(effect Log (contract add (params (s S) FOCUS) (returns unit) (uses (write s))))'),
             function('(handle n (with E (op get ((x T) FOCUS) T (return x))))'),
             function('(handle n (with E (state s) (op add ((x T) FOCUS (y T)) T x)))'),
             function('(apply (fn ((x T) FOCUS) (use x)) n n)'),
             function('(let f (fn ((v T) FOCUS (n u8)) v)) (f n n n)'),
             function('(fn aux ((v T) FOCUS) (spec (ensures true)) v) n'),
             function('(map (fn aux ((v T) FOCUS (y T)) (proof (by done)) y) xs)'))
    for ty in nested_forms('(ref io.Cell)', ('(array FOCUS 0x20)', '(slice FOCUS)')):
        leaves = tuple(f'({label} {ty}~)' for label in ('op', 'state', 'ct', 'escape'))
        for site in sites:
            yield from marked_forms(site, leaves)


def layout_forms():
    # The same label starts an explicit field and a variant with a
    # payload. The offset follows the type, but the tag precedes it.
    # Neither integer may be consumed as part of a nested array type.
    records = ('(struct S (layout 64 8) FOCUS)',
               '(struct S (layout 64 8) (inv true) FOCUS (last T 48))',
               '(struct S (open-record) (layout 64 8) (first U 0) FOCUS)',
               '(struct S (layout 64 8) (first T 0) FOCUS (last T 48))')
    enums = ('(enum E u32 FOCUS)', '(enum E (generic T) u8 FOCUS (None 1))',
             '(enum E (generic T) u32 (Some 0 T) FOCUS)',
             '(enum E (generic T U) u32 (Some 0 T) FOCUS (More 2 U))')
    labels = ('rows', 'stack-fuel', 'intrinsic', 'linear-memory', 'handle', 'pure')
    for ty in nested_forms('(mut-ref io.Word)', ('(array FOCUS 16)', '(mut-slice FOCUS)')):
        for sites, args in ((records, f'{ty} 0x10'), (enums, f'0x10 {ty}')):
            leaves = tuple(f'({label} {args}~)' for label in labels)
            for site in sites:
                yield from marked_forms(module(site), leaves)


def parameter_forms():
    # Patterns with their own type remain valid in tests and handler methods.
    sites = tuple(module(site) for site in (
        '(test "one" (FOCUS) n)', '(test "many" ((prev T) FOCUS (next T)) n)',
        '(test "right" ((prev T) FOCUS) n)', '(test "left" (FOCUS (next T)) n)'))
    sites += tuple(function(site) for site in (
        '(handle n (with E (op take (FOCUS) T n)))',
        '(handle n (with E (op take ((arg T) FOCUS (next T)) T n)))',
        '(handle n (with E (op get (FOCUS) T n)))',
        '(handle n (with E (state s) (op get ((x T) FOCUS) T n)))'))
    for ty in nested_forms('T', ('(array FOCUS 7)', '(slice FOCUS)')):
        leaves = tuple(f'( {binding} {ty}~)' for binding in
                       ('(mut n)', '(Pair n _)', '((mut n) tail)', '(op (mut n) (state v))'))
        for site in sites:
            yield from marked_forms(site, leaves)


def contract_forms():
    # Local expressions keep their own compact spec. In a declaration
    # the contract is a header, not a slot inside an executable body.
    local = (function('(fn aux (x) FOCUS (body x)) n'),
             function('(fn ((x T)) FOCUS (proof (show true)) x) n'),
             function('(apply (fn () FOCUS n))'),
             function('(let f (fn inner ((v T)) FOCUS (proof (by done)) v)) (f n)'))
    declared = tuple(module(site) for site in (
        'FOCUS (fn get () n)', '(fn get () n) FOCUS (proof get (by done))',
        '(effect E FOCUS)', '(effect Droppable FOCUS (contract drop (params) (returns unit)))',
        '(effect E (contract first (params) (returns T)) FOCUS)',
        '(effect Sequenced FOCUS (contract last (params (p T)) (returns T) (uses (read p))))'))
    for term in nested_forms('(valid (old n))', ('(or false FOCUS)', '(not FOCUS)')):
        clauses = (f'(ensures {term})', f'(ensures {term} true)',
                   f'(requires {term}) (ensures true)',
                   f'(requires true) (ensures true {term})')
        for site in local:
            yield from marked_forms(site, (f'(spec {row}~)' for row in clauses))
        for site in declared:
            yield from marked_forms(site, (f'(contract get (params) (returns T) {row}~)'
                                           for row in clauses))


def need_forms():
    slots = ('T FOCUS', 'T U FOCUS (needs stop (Stop U))',
             'T (needs init (Init T)) FOCUS',
             'T U (needs init (Init U)) FOCUS (needs end (End T))',
             'T (needs end (End T)) FOCUS (needs init (Init T))',
             'T (needs step (contract (params (s T)) (returns T))) FOCUS',
             'T U (needs merge (contract (params (t T) (u U)) (returns T))) FOCUS',
             'T U V FOCUS (needs apply (contract (params (u U)) (returns V)))')
    operations = (('make', ''), ('read', '(n u32)'), ('join', '(x T) (y T)'),
                  ('shift', '(pos T) (data (mut-slice T))'))
    for ty in nested_forms('(ref T)', ('(array FOCUS 7)', '(slice FOCUS)')):
        leaves = tuple(f'(needs {name} (contract (params {args}) (returns {ty}))~)'
                       for name, args in operations)
        for slot in slots:
            site = module(f'(contract route (generic {slot}) (params (x T)) (returns T))')
            yield from marked_forms(site, leaves)


def operation_forms():
    end = '(contract end (params) (returns unit))'
    sites = tuple(module(f'(effect Source {ops})') for ops in (
        'FOCUS', '(contract size (params) (returns u64)) FOCUS',
        f'(contract reset (params) (returns unit)) FOCUS {end}',
        f'(contract start (params) (returns unit)) FOCUS {end}'))
    headers = ('get (params) (returns T)', 'take (params (n u64)) (returns T) (uses)',
               'read (params (p (ref T))) (returns T) (uses (read p))',
               'copy (params (p (ref T)) (q (mut-ref T))) (returns unit) (uses (read p) (write q))')
    for expr in nested_forms('(ok (old state))', ('(not FOCUS)', '(and ready FOCUS)')):
        leaves = tuple(f'(contract {header} {pre}(ensures {expr})~)'
                       for header in headers for pre in ('', '(requires ready) '))
        for site in sites:
            yield from marked_forms(site, leaves)


def proof_forms():
    sites = (function(proof='FOCUS'), function(bounds='', proof='FOCUS'),
             function(slots='(ensures true)', proof='FOCUS'),
             function('(fn helper (x) FOCUS x) n'),
             function('(fn helper ((v T)) (spec (ensures true)) FOCUS v) n'),
             function('(map (fn (n) FOCUS (callable n)) xs)'),
             function('(let f (fn () FOCUS (body n))) (f)'),
             function('(return (fn ((x T)) FOCUS (pick x)))'),
             function('(let f (fn local (p) FOCUS p)) (f n)'),
             function('(invoke (fn local () (spec (ensures true)) FOCUS n))'),
             function('(if ready (fn (x) FOCUS x) other)'),
             function('(handle (fn (v) FOCUS v) (with E (op get () T n)))'))
    for expr in nested_forms('(valid (old x))', ('(or FOCUS ready)', '(not FOCUS)')):
        leaves = (f'(proof (show {expr})~)', f'(proof (by induction n {expr})~)',
                  f'(proof (assert {expr}) (by apply x)~)',
                  f'(proof (decreases n) (show {expr})~)')
        for site in sites[:3]:
            yield from marked_forms(site, (row.replace('(proof ', '(proof run ') for row in leaves))
        for site in sites[3:]:
            yield from marked_forms(site, leaves)


def declaration_forms():
    # A completed alias and a constant initializer both return to the
    # declaration list. Check the first declaration after axioms, a
    # sibling among declarations, and the last one before module close.
    sites = tuple(module(site) for site in (
        'FOCUS', '(axiom init true) FOCUS (const last T 1)',
        '(axiom a true) (axiom b false) FOCUS', '(checked-slices) FOCUS',
        '(type Prev U) FOCUS (type Next V)', '(const start T 0) FOCUS (contract stop (params) (returns T)) (fn stop () x)',
        '(struct Cell (value T)) FOCUS (enum Flag u8 (Off 0) (On 1))',
        '(effect Clock (contract now (params) (returns u64))) FOCUS (effect Device (contract read (params) (returns U)))'))
    for ty in nested_forms('(mut-ref io.State)', ('(slice FOCUS)', '(array FOCUS 11)')):
        leaves = (f'(type Alias {ty}~)', f'(type Table (array {ty} 32)~)',
                  f'(type Input (slice {ty})~)', f'(type Output (mut-slice {ty})~)')
        for site in sites:
            yield from marked_forms(site, leaves)
    for value in nested_forms('(init 7)', ('(next FOCUS)', '(if ready FOCUS 0)')):
        leaves = (f'(const first T {value}~)', f'(const second T (comptime {value})~)',
                  f'(const view (ref T) (ref {value})~)',
                  f'(const limit u64 (comptime (len {value}))~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def decreases_forms():
    # DECREASES is a proof step and a loop clause. After its sole
    # operand, a proof may close or resume with another step, but the
    # loop still requires a body. Include nested loops of both kinds.
    sites = (function(proof='(proof run FOCUS)'),
             function(bounds='', proof='(proof run FOCUS (by init) (show true))'),
             function('(fn count (x) (proof FOCUS (assert true)) x) n'),
             function('(apply (fn ((t T)) (proof (show true) FOCUS) t) n)'),
             function('(for i 0 n FOCUS (use i)) n'),
             function('(for i 0 n (invariant ready) FOCUS (assert ready) (use i)) n'),
             function('(while ready FOCUS (advance)) n'),
             function('(while ready (invariant true) FOCUS (advance) (check)) n'),
             function('(for i 0 n (while active FOCUS (step i))) n'),
             function('(while active (for j i n FOCUS (step j))) n'),
             function('(match v (case A (while ready FOCUS x)) (case B n))'),
             function('(handle n (with E (op get () T (for i 0 n FOCUS x) n)))'))
    for value in nested_forms('(size rest)', ('(dec FOCUS)', '(min n FOCUS)')):
        leaves = (f'(decreases {value}~)', f'(decreases (- n {value})~)',
                  f'(decreases (if ready {value} 0)~)', f'(decreases (at ranks {value})~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def state_forms():
    # STATE takes just one name. After its close a handler still needs
    # a method, even when a sibling handler is waiting to resume.
    contexts = (function('(return VALUE)'), function('(use VALUE n)'),
                function('(let x VALUE) x'), function('(if ready VALUE n)'))
    shapes = ('(handle n (with Clock FOCUS (op now () T n)))',
              '(handle n (with E (op get () T x)) (with F FOCUS (op read () T x)))')
    leaves = ('(state clock~)', '(state stream.id~)', '(state op~)', '(state state~)')
    for value in nested_forms('FOCUS', ('(use FOCUS tick)', '(if live FOCUS x)')):
        for context in contexts:
            for shape in shapes:
                expr = value.replace('FOCUS', shape)
                yield from marked_forms(context.replace('VALUE', expr), leaves)


def lambda_result_forms():
    # A local function takes a single result expression even when it
    # looks like a declaration or contains a body with multiple steps.
    # Resume in first, middle and final argument positions.
    sites = tuple(function(site) for site in (
        '(apply FOCUS n)', '(fold zero FOCUS items)', '(select f FOCUS)',
        '(let next FOCUS) (next n)', '(return FOCUS)', '(ref FOCUS)',
        '(fn wrapper (x) FOCUS) n', '(match c (case A FOCUS) (case B n))',
        '(if ready FOCUS wait)', '(if ready wait FOCUS)',
        '(handle FOCUS (with E (op get () T x)))',
        '(handle n (with E (op get () T FOCUS)))'))
    for value in nested_forms('(read x)', ('(body (step x) (return FOCUS))', '(apply f FOCUS)')):
        leaves = (f'(fn (x) {value}~)', f'(fn take ((x T)) {value}~)',
                  f'(fn ((x T)) (spec (ensures true)) {value}~)',
                  f'(fn take (x) (proof (by start)) (body (let y x) (return {value}))~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def mutable_forms():
    # MUT takes one name. Its enclosing pattern may still accept a
    # sibling, but that sibling cannot precede the MUT close.
    sites = (function('(let FOCUS pair) n'), function('(let (Cell FOCUS tail) row) n'),
             function('(let (head FOCUS) row) n'),
             function('(match row (case (Cell FOCUS rest) n) (case _ 0))'),
             module('(fn run (FOCUS) n)'),
             module('(test "read" ((FOCUS T) (v T)) n)'),
             function('(apply (fn ((x T)) (body (let FOCUS x) n)) row)'),
             function('(handle n (with E (op get ((FOCUS T)) U n)))'))
    layers = ('(Pair FOCUS rest)', '(Head item FOCUS)')
    leaves = ('(mut first~)', '(mut io.last~)', '(mut op~)', '(mut state~)')
    yield from continuations(sites, layers, leaves)


def fallback_forms():
    # A COND always needs a fallback. Once it has been consumed,
    # an ON can only belong to an outer COND, never the current one.
    sites = tuple(function(site) for site in (
        '(return FOCUS)', '(let x FOCUS) (use x)', '(if FOCUS n 1)',
        '(cond (on FOCUS n) 0)', '(cond (on ready FOCUS) (on wait 1) 2)',
        '(cond (on ok n) FOCUS)', '(when FOCUS (use n)) n',
        '(match n (case A FOCUS) (case _ 0))', '(fn choose (x) FOCUS) n',
        '(handle FOCUS (with E (op next () T x)))'))
    for value in nested_forms('(pick n)', ('(if ready n FOCUS)', '(cond (on skip 0) FOCUS)')):
        leaves = (f'(cond (on ready n) {value}~)', f'(cond (on idle 0) (on live 1) {value}~)',
                  f'(cond (on (valid n) (body n)) (body (step) {value})~)',
                  f'(cond (on true n) (cond (on false n) {value})~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def update_forms():
    # LET and SET! end with a single value even if a loop, case or
    # method can accept more items. Resume at both a sibling and the
    # enclosing close for pattern bindings and indexed destinations.
    sites = tuple(function(site) for site in (
        'FOCUS (use n)', '(let old n) FOCUS', '(when ready FOCUS (commit)) n',
        '(while live (invariant ok) (decreases n) FOCUS) n',
        '(for i 0 n FOCUS (step i)) n', '(match tag (case A FOCUS) (case _ n))',
        '(match tag (case A n) (case (B v) FOCUS v))', '(return (body FOCUS n))',
        '(fn apply (v) (body (start) FOCUS)) n',
        '(handle n (with E (op put ((v T)) T FOCUS) (op get () T n)))'))
    for value in nested_forms('(load n)', ('(copy FOCUS)', '(if ok FOCUS n)')):
        leaves = (f'(let (mut x) {value}~)', f'(let (Pair x _) (type Pair {value})~)',
                  f'(let ((mut x) y) (split {value})~)', f'(let item (ref {value})~)',
                  f'(set! cell {value}~)', f'(set! (at rows n) (type T {value})~)',
                  f'(set! (at rows (next n) key) {value}~)',
                  f'(set! (at (at grid i) n value) (body (step) {value})~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def initializer_forms():
    # TYPE accepts at most one initializer. A second value might fit
    # its parent (argument, escape or proof), but not the marked form.
    # Put TYPE inside itself with and without that optional argument.
    sites = (function('(let x FOCUS) (use x)'), function('(append x FOCUS y)'),
             function('(handle n (with Log (op get () T (escape FOCUS n))))'),
             function('(match n (case (Some v) FOCUS v) (case None 0))'),
             function('(for i FOCUS n (collect i)) n'),
             function(proof='(proof run (by rewrite FOCUS n) (by done))'),
             module('(const table T (comptime FOCUS))'),
             module('(struct View (inv (valid FOCUS) true) (cell T))'))
    for ty in nested_forms('(ref io.Word)', ('(slice FOCUS)', '(array FOCUS 0x20)')):
        leaves = tuple(f'(type {ty} {value}~)' for value in (
            '(type T)', '(type T (copy n))', '(type (array T 2))',
            '(type (slice T) (load n))', '(at cells n key)', '(body (read n) n)',
            '(if ok (ref n) (ref x))', '(match x (case None n) (case (Some y) y))'))
        for site in sites:
            yield from marked_forms(site, leaves)


def assertion_forms():
    # ASSERT is both a proof step and an item. After the same assertion,
    # a proof may resume with SHOW or BY, while an item may be followed
    # by a statement or another case. Neither may take another operand.
    proofs = ('(proof FOCUS)', '(proof (decreases n) FOCUS (show ok))',
              '(proof (by init) FOCUS)', '(proof (show ready) FOCUS (by done))')
    sites = tuple(function(proof=proof.replace('(proof ', '(proof run ')) for proof in proofs)
    sites += tuple(function(f'(apply (fn check ((x T)) {proof} x) n)') for proof in proofs)
    sites += tuple(function(site) for site in (
        'FOCUS (return n)', '(return (body FOCUS n))', '(when ready FOCUS) n',
        '(for i 0 n (invariant ok) FOCUS (step i)) n',
        '(while active (decreases n) (step) FOCUS) n',
        '(match n (case A FOCUS) (case _ n))', '(fn check (x) (body FOCUS x)) n',
        '(handle n (with E (op get () T FOCUS n) (op done () T n)))'))
    for term in nested_forms('(ok n)', ('(not FOCUS)', '(or ready FOCUS)')):
        leaves = (f'(assert {term}~)', f'(assert (and active {term})~)',
                  f'(assert (== (old n) {term})~)', f'(assert (if ready {term} true)~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def conditional_forms():
    # IF takes exactly three operands. After the alternative branch,
    # a fourth operand may look like the next argument, the fallback
    # of an enclosing COND or the second bound of a loop.
    sites = tuple(function(site) for site in (
        '(if FOCUS yes no)', '(if ready FOCUS no)', '(if ready yes FOCUS)',
        '(cond (on FOCUS n) 0)', '(cond (on ok FOCUS) (on busy n) 0)',
        '(cond (on ok n) FOCUS)', '(for i FOCUS end (step i)) n',
        '(for i start FOCUS (invariant ok) (step i)) n',
        '(at rows FOCUS name)', '(set! (at FOCUS n) x) n',
        '(when FOCUS (commit n)) n', '(while FOCUS (decreases n) (step)) n',
        '(return (body (log) FOCUS))', '(match FOCUS (case A 0) (case _ n))',
        '(apply f FOCUS n)', '(handle FOCUS (with E (op next () T n)))'))
    for value in nested_forms('(next n)', ('(if more FOCUS n)', '(if last n FOCUS)')):
        leaves = (f'(if ok n {value}~)', f'(if ok (body n) (body (log) {value})~)',
                  f'(if (test n) {value} (if retry n 0)~)',
                  f'(if {value} (select n) (cond (on done 0) n)~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def show_forms():
    # After a SHOW, a proof may end or continue with any kind of step.
    # Inside SHOW, even a proof term ending in a nested body must be
    # followed by a close. Test declared and local proofs alike.
    proofs = ('(proof FOCUS)', '(proof (show ready) FOCUS (show done))',
              '(proof (by init) FOCUS (assert ready))',
              '(proof (decreases n) (assert ok) FOCUS)',
              '(proof (decreases n) FOCUS (by finish))')
    sites = tuple(function(proof=proof.replace('(proof ', '(proof run ')) for proof in proofs)
    sites += tuple(function(f'(let f (fn ((x T)) {proof} x)) (f n)') for proof in proofs)
    for term in nested_forms('(ready n)', ('(and ok FOCUS)', '(not FOCUS)')):
        leaves = (f'(show {term}~)', f'(show (old {term})~)',
                  f'(show (if active {term} true)~)', f'(show (body (step) {term})~)',
                  f'(show (== {term} (at facts n live))~)',
                  f'(show (match x (case A true) (case _ {term}))~)',
                  f'(show (handle {term} (with E (op test () T n)))~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def length_forms():
    # LEN takes one operand. An extra token might fit as an index,
    # a field name or the next expression in a surrounding invariant.
    # Close the marked LEN before resuming any of those forms.
    sites = tuple(function(site) for site in (
        '(at rows FOCUS)', '(at records FOCUS value)', '(set! (at page FOCUS) v) n',
        '(window bytes FOCUS n)', '(window bytes start FOCUS)',
        '(for j FOCUS end (emit j)) n', '(for j start FOCUS (decreases left) (step)) n',
        '(while ok (invariant FOCUS ready) (step)) n',
        '(when (== FOCUS n) (step)) n', '(cond (on ready FOCUS) n)',
        '(if active FOCUS (len other))', '(return (body (fetch) FOCUS))'))
    sites += (function(slots='(requires (< n FOCUS)) (ensures ok)'),
              function(proof='(proof run (by length FOCUS n) (show done))'),
              module('(const width u64 (comptime FOCUS))'),
              module('(struct Row (inv (<= FOCUS n) ready) (size u64))'))
    for data in nested_forms('(read-block n)', ('(tail FOCUS)', '(if ok FOCUS backup)')):
        leaves = (f'(len {data}~)', f'(len (old {data})~)',
                  f'(len (at {data} n key)~)', f'(len (body (fetch n) {data})~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def return_forms():
    # RETURN ends after one result even when that result contains
    # another return. Exercise continuations at the last item in a
    # method, loop or case and before a sibling in the same body.
    sites = tuple(function(site) for site in (
        'FOCUS', '(let offset n) FOCUS', '(when ready FOCUS) (return 0)',
        '(for i 0 n (invariant ok) FOCUS) n', '(while more (step) FOCUS) n',
        '(if active (body FOCUS) n)', '(if ready n (body (log n) FOCUS))',
        '(cond (on ok (body FOCUS)) n)', '(return (body FOCUS n))',
        '(match x (case Ready FOCUS) (case _ 0))',
        '(match x (case Empty 0) (case (Some v) (log v) FOCUS))',
        '(let f (fn ((v T)) (body FOCUS))) (f n)',
        '(fn named (x) (body FOCUS (cleanup x))) n',
        '(handle x (with E (op get () T FOCUS) (op end () T n)))',
        '(handle x (with E (state s) (op read ((v T)) T (step) FOCUS)))',
        '(let v (body (when stop FOCUS) n)) v'))
    for value in nested_forms('(offset n)', ('(if ok (body (tick) FOCUS) n)', '(+ n FOCUS)')):
        leaves = (f'(return {value}~)', f'(return (if ready {value} 0)~)',
                  f'(return (body (when abort (return 0)) {value})~)',
                  f'(return (match v (case A n) (case _ {value}))~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def snapshot_forms():
    # OLD takes one expression even where its parent accepts a list
    # of predicates or proof arguments. Resume before another argument,
    # a different proof step, or the start of a function body.
    slots = ('(spec (ensures FOCUS))', '(spec (ensures stable FOCUS ready))',
             '(spec (requires FOCUS ok) (ensures done))',
             '(spec (requires active) (ensures ok FOCUS))',
             '(proof (by step FOCUS n) (show ok))', '(proof (by init n FOCUS))',
             '(proof (assert FOCUS) (by advance n))', '(proof (show FOCUS))')
    sites = (function(slots='(ensures FOCUS)'), function(slots='(ensures stable FOCUS ready)'),
             function(slots='(requires FOCUS ok) (ensures done)'),
             function(slots='(requires active) (ensures ok FOCUS)'),
             function(proof='(proof run (by step FOCUS n) (show ok))'),
             function(proof='(proof run (by init n FOCUS))'),
             function(proof='(proof run (assert FOCUS) (by advance n))'),
             function(proof='(proof run (show FOCUS))'))
    sites += tuple(function(f'(let f (fn ((v T)) {slot} v)) (f n)') for slot in slots)
    for expr in nested_forms('(valid ptr)', ('(and live FOCUS)', '(not FOCUS)')):
        leaves = (f'(old {expr}~)', f'(old (if ok {expr} false)~)',
                  f'(old (at entries {expr} flag)~)',
                  f'(old (body (let guard {expr}) guard)~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def comptime_forms():
    # A constant declaration ends after its initializer. Unlike CONST,
    # a call or a variadic operator can continue after the COMPTIME
    # closes. Check the same nested operand in each position.
    sites = (module('(const Max u64 FOCUS)'), module('(const Limit u64 FOCUS) (type Key T)'),
             module('(const Max u64 (+ 1 (comptime FOCUS)))'),
             module('(const Table T (type T FOCUS))'))
    sites += tuple(function(site) for site in (
        '(let width FOCUS) (return width)', '(let count (type u64 FOCUS)) count',
        '(return FOCUS)', '(call-limit n FOCUS)', '(call-limit FOCUS n)',
        '(+ n FOCUS 1)', '(* FOCUS 2)', '(if ok FOCUS n)',
        '(at table FOCUS key)', '(for i 0 FOCUS (use i)) n',
        '(match v (case A FOCUS) (case B 0))', '(fn limit (x) FOCUS) n'))
    for value in nested_forms('(size T)', ('(+ FOCUS 1)', '(>> FOCUS 2)')):
        leaves = (f'(comptime {value}~)', f'(comptime (type u64 {value})~)',
                  f'(comptime (comptime {value})~)',
                  f'(comptime (cond (on small 1) {value})~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def negation_forms():
    # NOT takes one expression. A second predicate can continue the
    # enclosing conjunction, invariant or proof, but not the negation.
    sites = tuple(function(site) for site in (
        '(if FOCUS yes no)', '(cond (on FOCUS yes) no)', '(when FOCUS (go)) n',
        '(while FOCUS (step)) n', '(while active (invariant ok FOCUS) (step)) n',
        '(for i 0 n (invariant FOCUS ready) (use i)) n',
        '(and ok FOCUS done)', '(or FOCUS more)', '(assert FOCUS) n',
        '(return (if done FOCUS true))', '(let paused FOCUS) paused',
        '(fn test (v) (not FOCUS)) n'))
    sites += (function(slots='(requires FOCUS ok) (ensures ready)'),
              function(slots='(ensures ok FOCUS)'),
              function(proof='(proof run (by exclude FOCUS n) (show done))'),
              module('(struct Flag (inv FOCUS ready) (bit bool))'))
    for pred in nested_forms('(blocked n)', ('(or closed FOCUS)', '(not FOCUS)')):
        leaves = (f'(not {pred}~)', f'(not (== {pred} false)~)',
                  f'(not (if done false {pred})~)', f'(not (and ok {pred} ready)~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def shift_forms():
    # Unlike AND and OR, shifts cannot consume a third operand. Vary
    # the subtree on each side and resume at an outer operand or close.
    sites = tuple(function(site) for site in (
        '(+ FOCUS 1 n)', '(* n FOCUS)', '(& n FOCUS mask)', '(| FOCUS 3)',
        '(^ n 1 FOCUS)', '(- n FOCUS)', '(>> FOCUS n)', '(<< n FOCUS)',
        '(at data FOCUS code)', '(set! (at data n code) FOCUS) n',
        '(for i FOCUS n (use i)) n', '(return FOCUS)',
        '(let bits FOCUS) (consume bits)', '(if valid n FOCUS)',
        '(combine n FOCUS other)', '(match v (case Bit FOCUS) (case _ n))'))
    for value in nested_forms('(packed n)', ('(& FOCUS mask)', '(| tag FOCUS)')):
        leaves = (f'(<< {value} width~)', f'(>> {value} (- bits width)~)',
                  f'(<< word (& {value} 31)~)', f'(>> word (% {value} 64)~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def quotient_forms():
    # Division and remainder end after two operands even in a variadic
    # expression. Resume before a sibling, a field name or a loop body.
    sites = tuple(function(site) for site in (
        '(+ n FOCUS 2)', '(* FOCUS page size)', '(- FOCUS 1)',
        '(pack header FOCUS trailer)', '(at chunks FOCUS count)',
        '(set! (at chunks FOCUS) n) n', '(let blocks FOCUS) (emit blocks)',
        '(for i 0 FOCUS (write i)) n', '(for i FOCUS limit (step)) n',
        '(if ready FOCUS 0)', '(cond (on ready n) FOCUS)',
        '(return FOCUS)', '(fn scale (v) FOCUS) n',
        '(while active (decreases FOCUS) (step)) n',
        '(match part (case Whole n) (case _ FOCUS))',
        '(assert (<= FOCUS capacity)) n'))
    for count in nested_forms('(record-count n)', ('(+ FOCUS extra)', '(* scale FOCUS)')):
        leaves = (f'(/ {count} stride~)', f'(% {count} (len entries)~)',
                  f'(/ total (+ 1 {count})~)', f'(% index (max limit {count})~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def comparison_forms():
    # Exercise the one- and two-character comparison heads at the same
    # resume points. The secondary diagnostic must span the entire head.
    sites = tuple(function(site) for site in (
        '(if FOCUS pass fail)', '(when FOCUS (emit n)) n',
        '(cond (on FOCUS accept) (on skip retry) decline)',
        '(while FOCUS (advance)) n', '(for i 0 n (invariant valid FOCUS) (step)) n',
        '(and FOCUS ready)', '(or stopped FOCUS done)',
        '(not FOCUS)', '(assert FOCUS) n', '(return FOCUS)'))
    sites += (function(slots='(requires valid FOCUS live) (ensures valid)'),
              function(proof='(proof run (show FOCUS) (by close n))'))
    for term in nested_forms('(offset n)', ('(- limit FOCUS)', '(next FOCUS)')):
        leaves = tuple(f'({op} {term} (bound n)~)' for op in ('<', '<=', '==', '!=', '>=', '>'))
        for site in sites:
            yield from marked_forms(site, leaves)


def difference_forms():
    # Subtraction is binary even when surrounded by other arithmetic
    # heads that accept more operands. Close the nested difference
    # before resuming the enclosing operator, index or loop clause.
    sites = tuple(function(site) for site in (
        '(+ start FOCUS stride n)', '(* FOCUS width height)', '(- total FOCUS)',
        '(- FOCUS used)', '(& mask FOCUS other)', '(<< base FOCUS)',
        '(at rows FOCUS size)', '(set! (at offsets FOCUS) n) n',
        '(if ready FOCUS last)', '(cond (on ready FOCUS) zero)',
        '(for i FOCUS end (visit i)) n', '(for i start FOCUS (emit i)) n',
        '(while more (decreases FOCUS) (skip)) n', '(let left FOCUS) (use left)',
        '(return FOCUS)', '(assert (>= FOCUS minimum)) n'))
    for end in nested_forms('(extent n)', ('(- FOCUS 1)', '(+ offset FOCUS stride)')):
        leaves = (f'(- {end} start~)', f'(- limit {end}~)',
                  f'(- {end} (- bound n)~)', f'(- (- bound n) {end}~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def borrow_forms():
    # REF and MUT-REF take a name in a type but a whole expression
    # in a value. Nest indexed fields and windows inside the latter
    # and resume at another argument or the enclosing close.
    sites = tuple(function(site) for site in (
        '(read FOCUS n)', '(copy source FOCUS count)', '(write ptr n FOCUS)',
        '(let view FOCUS) (use view)', '(set! current FOCUS) n',
        '(set! (at views n) FOCUS) n', '(at FOCUS i)', '(lookup (at FOCUS j key))',
        '(window FOCUS offset count)', '(ref-window FOCUS)',
        '(if writable FOCUS fallback)', '(cond (on empty default) FOCUS)',
        '(return FOCUS)', '(fn access (k) FOCUS) n',
        '(match key (case First FOCUS) (case _ backup))',
        '(handle FOCUS (with E (op get () T n)))'))
    for data in nested_forms('(buffer n)', ('(at FOCUS i page)', '(window FOCUS 0 n)')):
        leaves = tuple(f'({op} {place}~)' for op in ('ref', 'mut-ref')
                       for place in (data, f'(at {data} j payload)'))
        for site in sites:
            yield from marked_forms(site, leaves)


def indexed_field_forms():
    # AT accepts an optional field after the index, in a place as well
    # as in a value. Once the field is present, a second name can only
    # belong to the parent after the close.
    sites = tuple(function(site) for site in (
        '(set! FOCUS replacement) n', '(set! (at FOCUS j flag) ready) n',
        '(read FOCUS n)', '(swap other FOCUS)', '(store ptr FOCUS count)',
        '(let entry FOCUS) (visit entry)', '(set! dest FOCUS) n',
        '(at FOCUS i)', '(at records FOCUS payload)', '(ref FOCUS)',
        '(mut-ref FOCUS)', '(if valid FOCUS fallback)', '(return FOCUS)',
        '(match FOCUS (case Some n) (case _ zero))',
        '(for i start FOCUS (step i)) n', '(while FOCUS (advance)) n'))
    for index in nested_forms('(slot n)', ('(at links FOCUS next)', '(+ FOCUS offset)')):
        leaves = (f'(at table {index} key~)', f'(at (lookup n) {index} value~)',
                  f'(at (at rows {index} cells) j data~)',
                  f'(at (window items start size) (- end {index}) state~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def guard_result_forms():
    # An ON arm ends after its result, even when that result contains
    # another COND. Resume at a sibling arm or at the fallback value.
    sites = tuple(function(site) for site in (
        '(cond FOCUS default)', '(cond (on empty zero) FOCUS n)',
        '(cond (on first start) FOCUS (on ready first) other)',
        '(cond (on done last) FOCUS (on found key) missing)',
        '(let choice (cond FOCUS initial)) (use choice)',
        '(set! dest (cond FOCUS (on ok result) fail)) n',
        '(if ready (cond FOCUS n) backup)', '(return (cond FOCUS y))',
        '(at rows (cond FOCUS (on prior prev) current) code)',
        '(for i (cond FOCUS start) end (step i)) n',
        '(while (cond FOCUS active) (advance)) n',
        '(cond (on (cond FOCUS valid) yes) no)',
        '(cond (on open (cond FOCUS (on late y) z)) closed)',
        '(match k (case A (cond FOCUS a)) (case _ b))',
        '(fn choose (x) (cond FOCUS x)) n',
        '(handle (cond FOCUS value) (with E (op get () T n)))'))
    for value in nested_forms('(choose n)', ('(cond (on live FOCUS) n)', '(next FOCUS)')):
        leaves = (f'(on visible {value}~)', f'(on (ready n) (body (step) {value})~)',
                  f'(on {value} (select n)~)', f'(on (not {value}) (if ready x y)~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def array_extent_forms():
    # An array ends after its extent. The next integer may be the
    # size of an outer array, a field offset or a constant initializer.
    # A nested element type must not move the diagnostic into that type.
    sites = tuple(module(site) for site in (
        '(type Row FOCUS)', '(type Grid (array FOCUS 32))',
        '(const mask FOCUS 0)', '(struct Header (layout 128 8) (keys FOCUS 24))',
        '(struct Frame (items FOCUS) (count u32))',
        '(enum Packet u8 (Data 3 FOCUS) (End 4))',
        '(contract get (params (table FOCUS) (n u64)) (returns T))',
        '(contract fetch (generic T (needs read (contract (params) (returns FOCUS)))) (params) (returns T))',
        '(contract rows (params) (returns FOCUS) (uses linux))',
        '(effect Log (contract save (params (row FOCUS)) (returns unit) (uses (read row))))',
        '(effect Storage (contract read (params) (returns FOCUS)) (contract reset (params) (returns unit)))'))
    sites += tuple(function(site) for site in (
        '(let data (type FOCUS 1)) n', '(type (mut-slice FOCUS) (view data))',
        '(apply (fn ((items FOCUS) (index T)) index) table n)',
        '(handle n (with E (op get () FOCUS (fetch))))',
        '(return (type (array FOCUS 8)))'))
    for ty in nested_forms('(ref Key)', ('(slice FOCUS)', '(array FOCUS 17)')):
        leaves = (f'(array {ty} 1~)', f'(array (slice {ty}) 0x20~)',
                  f'(array (mut-slice {ty}) 64~)', f'(array (array {ty} 4) 8~)')
        for site in sites:
            yield from marked_forms(site, leaves)


def attribute_forms():
    # Attribute heads also serve as parameter labels. After a nested
    # result type the same head takes no argument, one integer or one
    # name. Only a close may resume the signature or start the body.
    signatures = ('(contract run PARAMS (returns TYPE) FOCUS)',
                  '(contract copy PARAMS (returns TYPE) (uses) FOCUS)',
                  '(contract get PARAMS (returns TYPE) FOCUS (ensures true))',
                  '(contract make PARAMS (returns TYPE) (bounds (stack 32) (steps 50)) FOCUS)')
    params = ('(params)', '(params (ct T))', '(params (intrinsic T))',
              '(params (stack-fuel T))')
    leaves = ('(ct~)', '(stack-fuel 3~)', '(intrinsic split-lt-u64~)',
              '(intrinsic sha256-block~)')
    for ty in nested_forms('(mut-ref Item)', ('(array FOCUS 9)', '(mut-slice FOCUS)')):
        for signature in signatures:
            site = module(signature.replace('TYPE', ty))
            for group in params:
                yield from marked_forms(site.replace('PARAMS', group), leaves)


def slice_element_forms():
    # A slice has no length argument. The extent or layout offset in
    # its parent may be the very next token after the required close.
    sites = tuple(module(site) for site in (
        '(type Data FOCUS)', '(type Block (array FOCUS 8))',
        '(const empty FOCUS 0)', '(struct Index (layout 64 8) (chunk FOCUS 16))',
        '(struct Row (key T) (tail FOCUS))', '(enum Entry u8 (Chunk 5 FOCUS) (End 6))',
        '(contract run (params (chunk FOCUS) (end T)) (returns T))', '(contract read (params) (returns FOCUS) (uses))',
        '(contract run (generic T (needs read (contract (params (src T)) (returns FOCUS)))) (params) (returns T))',
        '(effect Reader (contract page (params) (returns FOCUS)) (contract done (params) (returns bool)))',
        '(effect Sink (contract put (params (v FOCUS)) (returns unit) (uses (read v))))'))
    sites += tuple(function(site) for site in (
        '(return (type FOCUS))', '(let dst (type FOCUS src)) (len dst)',
        '(type (array FOCUS 0x10) data)', '(apply (fn ((v FOCUS)) v) data)',
        '(handle work (with E (op read () FOCUS (view n))))'))
    for ty in nested_forms('(mut-ref io.Row)', ('(array FOCUS 14)', '(slice FOCUS)')):
        leaves = tuple(f'({head} {elem}~)' for head in ('slice', 'mut-slice')
                       for elem in (ty, f'(array {ty} 0x21)'))
        for site in sites:
            yield from marked_forms(site, leaves)


def budget_forms():
    # After STEPS the entire BOUNDS clause must end. Resume with a
    # contract, proof or body after signatures with and without effects.
    signatures = ('(contract read (params) (returns TYPE)',
                  '(contract get (params (v T)) (returns TYPE) (uses (read v))',
                  '(contract step (generic T) (params (x T)) (returns TYPE) (uses)',
                  '(contract copy (params (p T)) (returns TYPE) (uses (write p))')
    tails = (('TYPE', ')'), ('(slice TYPE)', '(ensures true))'),
             ('(array TYPE 4)', '(ct))'),
             ('(array TYPE 8)', '(ensures ok)) (proof copy (show ok))'))
    leaves = ('(bounds (stack 0) (steps 1)~)', '(bounds (stack 8) (steps 0xff)~)',
              '(bounds (stack 16) (heap 0) (steps 8)~)',
              '(bounds (stack 0x40) (heap 128) (steps 1024)~)')
    for ty in nested_forms('(ref Block)', ('(array FOCUS 7)', '(mut-slice FOCUS)')):
        for signature in signatures:
            for outer, tail in tails:
                result = outer.replace('TYPE', ty)
                site = module(signature.replace('TYPE', result) + ' FOCUS ' + tail)
                yield from marked_forms(site, leaves)


def resource_limit_forms():
    # STACK and HEAP each take exactly one integer. After closing STACK
    # the parent accepts either HEAP or STEPS. After HEAP only STEPS is
    # possible, even when another clause follows the enclosing bounds.
    headers = ('(contract load (params) (returns RESULT)',
               '(contract save (params (src T)) (returns RESULT) (uses (read src))',
               '(contract copy (generic T) (params (item T)) (returns RESULT)',
               '(contract put (params (dst T)) (returns RESULT) (ct) (uses (write dst))')
    continuations = (('TYPE', '', '(steps 1)))'),
                     ('(array TYPE 4)', '(heap 8) ', '(steps 10)) (ensures ok))'),
                     ('(array (slice TYPE) 8)', '', '(steps 0x40)) (stack-fuel 2))'),
                     ('(mut-slice TYPE)', '(heap 0) ', '(steps 256)) (requires true))'))
    sizes = ('0', '1', '0x7f', '1024')
    stacks = tuple(f'(stack {size}~)' for size in sizes)
    heaps = tuple(f'(heap {size}~)' for size in sizes)
    for ty in nested_forms('(mut-ref Cell)', ('(array FOCUS 5)', '(slice FOCUS)')):
        for header in headers:
            for outer, after, tail in continuations:
                result = outer.replace('TYPE', ty)
                start = header.replace('RESULT', result) + ' (bounds '
                yield from marked_forms(module(start + 'FOCUS ' + after + tail), stacks)
                yield from marked_forms(module(start + '(stack 32) FOCUS ' + tail), heaps)


def recovery_boundaries(cli, grammars):
    machines = [predict.span_machine(g) for g in grammars]
    compilers = (cli.exe.parent / 'blade1', cli.exe)
    seen = set()
    accepted = refused = 0
    for left, child, suffix in chain(resumed_forms(), contextual_forms(),
                                     place_forms(), step_forms(), branch_forms(),
                                     operand_forms(), reference_forms(), optional_forms(),
                                     arm_forms(), member_forms(), layout_forms(),
                                     parameter_forms(), contract_forms(), need_forms(),
                                     operation_forms(), proof_forms(),
                                     declaration_forms(), decreases_forms(), state_forms(),
                                     lambda_result_forms(), mutable_forms(), fallback_forms(),
                                     update_forms(), initializer_forms(), assertion_forms(),
                                     conditional_forms(), show_forms(),
                                     length_forms(), return_forms(),
                                     snapshot_forms(), comptime_forms(),
                                     negation_forms(), shift_forms(),
                                     quotient_forms(), comparison_forms(),
                                     difference_forms(), borrow_forms(),
                                     indexed_field_forms(), guard_result_forms(),
                                     array_extent_forms(), attribute_forms(),
                                     slice_element_forms(), budget_forms(),
                                     resource_limit_forms()):
        prefix = left + child
        # A parameter list can end the left context with a lone '('.
        # The lexer needs the child for lookahead at that delimiter.
        resume = len(tokens(prefix))
        opener = resume - len(tokens(child))
        line = prefix.count('\n') + 1
        note = "  = note: expected ')'"
        if child.startswith('(match '):
            note += " or '(case ...)'"
        elif child.startswith('(proof run '):
            note = ("  = note: expected '(assert ...)', '(by ...)', '(show ...)', ')', "
                    "'(calc ...)' or '(cases ...)' (and 3 more)")
        elif child.startswith('(proof '):
            note = ("  = note: expected '(assert ...)', '(by ...)', '(decreases ...)', "
                    "'(show ...)' or ')'")
        # Inferred fields share entry with a list of quality names. An
        # identifier can now continue the entry. Use an integer instead.
        bad, other = 'illegal', '99'
        if left.rstrip().endswith(('(header T)', '(size u32)')):
            bad, other = other, bad
            note += " or 'identifier'"
        # A second illegal sibling makes it observable if error recovery
        # reports a later token instead of the first bad continuation.
        # The invalid head fuses with '(' across a CRLF. Highlight the
        # head on the next line, not the opening delimiter on this one.
        variants = ((suffix, None, line, 6, 0),
                    ('', 'unexpected end of file', line, 6, 1),
                    (f'{bad} {other}' + suffix, f"syntax error: unexpected '{bad}'", line, 6, len(bad)),
                    ('( \r\n  import bad)' + suffix, "syntax error: unexpected 'import'", line + 1, 3, 6))
        for tail, reason, row, col, width in variants:
            text = prefix + tail
            assert text not in seen
            seen.add(text)
            stream = tokens(text)
            assert stream and stream[opener] == child.split()[0]
            cli.input.write_bytes(text.encode())
            for mode, grammar, machine in zip(('fmt', 'core'), grammars, machines, strict=True):
                assert grammar.first_error(stream) == (resume if reason else None)
                assert machine(stream) == ((resume, opener) if reason else None)
                results = [checked(cc, mode, cli.input, status=3 if reason else 0,
                                   error=None if reason else b'') for cc in compilers]
                assert results[0].stdout == results[1].stdout
                assert results[0].stderr == results[1].stderr
                if reason:
                    lines = results[0].stderr.decode().splitlines()
                    assert not results[0].stdout
                    assert lines[:2] == [f'error[E003]: {reason}', f'  --> {cli.input}:{row}:{col}']
                    assert f'  ::: {cli.input}:{line - 1}:4' in lines and note in lines, lines
                    primary = 'unexpected here' if tail else 'expected more input'
                    secondary = 'while parsing this form' if tail else 'unclosed form started here'
                    assert lines[4].endswith('|' + ' ' * col + '^' * width + ' ' + primary), lines
                    mark = '|    ' + '-' * len(stream[opener]) + ' ' + secondary
                    assert any(part.endswith(mark) for part in lines), lines
                elif mode == 'fmt':
                    assert tokens(results[0].stdout.decode()) == canonical_tokens(stream)
            if reason:
                refused += 1
            else:
                accepted += 1
    assert accepted == (384 + 256 + 32 + 256 + 256 + 64 + 256 + 128 + 320 + 256
                        + 384 + 320 + 352 + 448 + 432 + 432 + 384 + 384 + 512 + 384
                        + 384 + 256 + 320 + 256 + 256 + 384 + 256 + 256 + 384
                        + 256 + 384 + 256 + 320 + 640 + 512 + 512
                        + 512 + 560 + 512 + 512 + 512 + 512 + 512 + 512
                        + 512 + 576 + 512 + 512 + 512 + 512 + 512 + 512
                        + 512 + 512 + 1024)
    assert refused == 3 * accepted and len(seen) == accepted + refused
    print(f'resumed_forms={accepted} resumed_span_pairs={refused}')
    return len(seen)


def checked_spans(cli, grammars, source):
    # Insert an illegal sibling or stop just before each close. Locate the
    # containing form from the original source, independently of the two
    # native parsers and of the prediction table's continuation stack.
    # Separate consecutive openers so a bare group has its own span.
    source = re.sub(r'\((?=\()', '( ', source)

    def location(pos):
        line = source.count('\n', 0, pos) + 1
        col = pos - source.rfind('\n', 0, pos)
        return f'{cli.input}:{line}:{col}'

    opened = []
    count = 0
    stream = [m for m in TOKEN.finditer(source) if not m[0].isspace()]
    for i, token in enumerate(stream):
        if token[0].startswith('('):
            opened.append(token)
        if token[0] != ')':
            continue
        parent = opened.pop()
        prefix = source[:token.start()] + '\r\n  '
        line = prefix.count('\n') + 1
        for eof in (False, True):
            if eof and parent[0] == '(' and stream[i-1] == parent:
                # At EOF a bare '(' has no lookahead to fuse or classify.
                continue
            if eof:
                broken = prefix
                reason, column = 'unexpected end of file', 3
            else:
                broken = prefix + '(  import)' + source[token.start():]
                reason, column = "syntax error: unexpected 'import'", 6
            scanned = tokens(broken)
            assert all(g.first_error(scanned) == i for g in grammars), (i, broken)
            cli.input.write_bytes(broken.encode())
            errors = set()
            for compiler in (cli.exe.parent / 'blade1', cli.exe):
                result = checked(compiler, 'fmt', cli.input, status=3, error=None)
                assert not result.stdout
                errors.add(result.stderr)
            assert len(errors) == 1
            lines = errors.pop().decode().splitlines()
            assert lines[:2] == [f'error[E003]: {reason}', f'  --> {cli.input}:{line}:{column}'], lines
            assert f'  ::: {location(parent.start())}' in lines, (parent, lines)
            assert any(s.startswith('  = note: expected ') for s in lines), lines
            count += 1
    assert not opened
    return count


def checked_corpus(cli, grammars):
    directory = grammar_examples.CHECKED
    manifest = directory / 'digits.manifest'
    paths = sorted(directory.glob('*.blade')) + sorted(directory.glob('*.fixture')) + [manifest]
    cli.canonical(paths, core=False)
    cli.run('check', '--manifest', manifest, '--all-rows')
    spans = 0
    image = cli.exe.parent / 'checked-example'
    for path in paths:
        source = path.read_text()
        assert all(g.accepts(tokens(source)) for g in grammars), path
        spans += checked_spans(cli, grammars, source)
        if path == manifest:
            cli.run('core', manifest, expected=4)
            continue
        cli.run('core', path)
        image.unlink(missing_ok=True)
        checked(cli.exe, 'build', '--nonfunc', path, '-o', image)
        if path.suffix == '.fixture':
            direct = image.read_bytes()
            image.unlink()
            checked(cli.exe, 'build', '--nonfunc', '--manifest', manifest,
                    '--row', path.stem, '-o', image)
            assert image.read_bytes() == direct, path
        for compiler in (cli.exe.parent / 'blade1', cli.exe):
            checked(compiler, 'verify', image)
        assert not checked(image).stdout
    assert spans >= 1000, spans
    print(f'checked_files={len(paths)} checked_span_pairs={spans}')
    return len(paths) + spans


def verify(exe, bench):
    full = predict.Grammar('blade.ebnf')
    core = predict.Grammar('blade_core.ebnf')
    for grammar in (full, core):
        grammar_controls(grammar)
    legacy_controls(exe, (full, core))
    predict.check_tables(full)
    check_machine(exe, full, core)
    lexical_boundaries(exe, (full, core))
    nesting_edges(exe, (full, core))
    item_tests = continuation_spans(exe, (full, core))
    resume_tests = recovery_boundaries(exe, (full, core))
    corpus_tests = checked_corpus(exe, (full, core))
    assert len(FILES) == 5
    print(f'grammar_productions={full.count} core_productions={core.count} LL1_conflicts=0')
    bad, good = list(negatives()), list(positives())
    for clean, malformed in concise_pairs():
        good.append(clean)
        bad.append(malformed)
        spaced = clean.replace('(', '( \r\n\t')
        formatted = exe.text('fmt', data=spaced)
        assert tokens(formatted) == tokens(clean), formatted
        assert exe.text('fmt', data=formatted) == formatted
    assert len(bad) == len(set(bad)) >= 154 and len(good) >= 43
    assert set(bad).isdisjoint(good)
    for ok, cases in [(False, bad), (True, good)]:
        for source in cases:
            stream = tokens(source)
            for mode, grammar in [('fmt', full), ('core', core)]:
                assert grammar.accepts(stream) == ok, (mode, source)
                exe.text(mode, data=source, expected=0 if ok else 3)
    exe.text('fmt', data=function('(return '+'(not '*260+'true'+')'*261), expected=3)
    assert exe.text('fmt', data=function()) != function()
    marked = '(module X (pure) (export) (import) (checked-slices))'
    assert exe.text('fmt', data=marked) == '(module X\n  (pure)\n  (export)\n  (import)\n\n  (checked-slices))\n'
    for decl in ['(rows (row native x86_64-linux release)) (source P "p.blade" true)',
                 '(source P "p.blade")']:
        text = module(decl)
        for grammar in [full, core]:
            assert grammar.accepts(tokens(text))
        exe.text('fmt', data=text)
        exe.text('core', data=text, expected=4)  # Only manifests and catalogs admit these.
    wide = function('(let (mut n) (type u64 (' + 'f' * 65 + ' 0))) (return n)')
    formatted = exe.text('fmt', data=wide)
    assert '(let (mut n)\n      (type u64' in formatted
    assert exe.text('fmt', data=formatted) == formatted
    exe.canonical(FILES, core=False)
    # Blank lines appear before declarations, function bodies, and after loops followed by statements.
    src = function(
        '(when true (assert true) (for i 0 n (assert true))) '
        '(for i 0 n (assert true)) (while false (assert true)) (return n)',
        SPEC, proof=PROOF)
    src = src.replace('(import io)', '(import io) (axiom hw true) (checked-slices)')
    formatted = exe.text('fmt', data=src.replace(' ', '\n\n\n'))
    assert re.findall(r'\n\n +[(]([\w-]+)', formatted) == ['axiom', 'checked-slices', 'contract', 'fn', 'while', 'return', 'proof']
    assert '\n\n\n' not in formatted and '(when true\n      (assert' in formatted
    assert '      (assert true)\n      (for i 0 n\n' in formatted
    # Flat single-action guards stay on one line up to 88 columns including closes.
    actions = ['(step n)', '(set! n 1)', '(set! (at a 0) 1)', '(assert true)']
    guards = [f'(when true {action})' for action in actions]
    guard_src = function(' '.join(guards) +
        ' (when true (let k 1)) (when true (return 1) (return 2)) '
        '(cond (on (== n 0) (body (return 0))) (body (return n))) '
        '(match x (case A (return 1)) (case (B v) (return v))) '
        '(when (== n 0) (return n))')
    guard_fmt = exe.text('fmt', data=guard_src)
    assert guard_fmt == exe.text('fmt', data=guard_fmt)
    for guard in guards:
        assert '    ' + guard in guard_fmt, guard
    for flat in ['      (on (== n 0) (body (return 0)))', '      (case A (return 1))',
                 '      (case (B v) (return v)))', '    (when (== n 0) (return n))))']:
        assert flat in guard_fmt, flat
    assert '    (when true\n      (let k 1))' in guard_fmt
    assert '    (when true\n      (return 1)\n      (return 2))' in guard_fmt
    # Exact 88 vs 89 column boundary, including indent and trailing closes.
    fit88 = exe.text('fmt', data=function(f'(when x (return {"a" * 64}))'))
    over89 = exe.text('fmt', data=function(f'(when x (return {"a" * 65}))'))
    line88 = f'    (when x (return {"a" * 64}))))'
    assert len(line88) == 88 and line88 in fit88
    assert f'    (when x\n      (return {"a" * 65}))))' in over89
    rng = Random(17)
    total = 0
    for f in FILES:
        src = f.read_text()
        ts = tokens(src)
        total += len(ts) + sum(t.startswith('(') for t in ts)
        assert full.accepts(ts)
        in_core = f.stem != 'sha256'
        assert core.accepts(ts) == in_core
        exe.text('core', f, expected=0 if in_core else 4)
        fmt = exe.text('fmt', f)
        assert fmt == src == exe.text('fmt', data=fmt)
        perturbed = ''.join(rng.choice([' ', '\r\n', '\t']) +
                            ('( '+t[1:] if t.startswith('(') else t) for t in ts)
        assert exe.text('fmt', data=perturbed) == src
        assert exe.text('audit', data=perturbed) == exe.text('audit', f)
    audit = exe.text('audit',*FILES)
    assert audit.count('(fn ') == audit.count('(contract ') == 6
    assert '(ensures (exec-header out entry))' in audit and '(axiom ' not in audit
    assert not any(t in audit for t in ['(proof','(body','(invariant'])
    assert exe.text('audit', data=function(slots=SPEC)) == exe.text('audit', data=function(slots=SPEC, proof=PROOF))
    print(f'negative_rejections={len(bad)} tests_passed={len(bad)+len(good)+len(FILES)+corpus_tests+item_tests+resume_tests} '
          f'spec_audit_lines={len(audit.splitlines())}')
    grammar_examples.run()
    grammar_examples.check_examples(exe)
    if bench:
        ns = median_ns(11, None, exe.canonical, FILES, core=False)
        print(f'total_tokens_5_progs={total} native_fmt_5_files_ms={ns / 1e6:.3f}')


if __name__ == '__main__':
    with workspace() as temp:
        verify(Blade(temp), '--bench' in sys.argv)
