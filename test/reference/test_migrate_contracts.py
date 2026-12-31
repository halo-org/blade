"""Check contract migration against the canonical grammar, without modifying the checkout."""

from pathlib import Path
import re
import shutil
import sys

from native_cli import ROOT, checked, workspace
import predict
from test_grammar import tokens

sys.path.insert(0, str(ROOT / 'tools'))
from migrate_contracts import migrate, parse

TOOL = ROOT / 'tools/migrate_contracts.py'


def productions(text):
    sections = re.split(r'(?m)^(\w+)\s*::=', text)[1:]
    return dict(zip(sections[::2], sections[1::2], strict=True))


class Canonical(predict.Grammar):
    """Use the documented overlay, not the additive parser accepting both syntaxes."""

    def __init__(self, tmp):
        source = (ROOT / 'grammar/blade.ebnf').read_text()
        doc = (ROOT / 'doc/design-contracts-prover.md').read_text()
        grammar = productions(source)
        grammar.update(productions(doc.split('```ebnf')[1]
                                   .split('```')[0]))
        grammar['decl'] = re.sub(r'"\(fn"[^|]+', 'function | contract | ghost ', grammar['decl'])
        if 'quantifier' not in grammar['value']:
            grammar['value'] += ' | quantifier'
        grammar.pop('attribute', None)
        # The named proof can start with a termination measure. Keep this
        # extension until the design overlay also includes the production.
        if 'namedproof' not in grammar:
            grammar['ghost'] = grammar['ghost'].replace('"(proof" name tactic+',
                                                        '"(proof" name namedproof')
            grammar['namedproof'] = 'decreases tactic* | tactic+'
        path = tmp / 'canonical.ebnf'
        path.write_text('\n'.join(f'{k} ::= {v.strip()}' for k, v in grammar.items()))
        self.rules, self.lexical, terms, _ = predict.read(path)
        self.prediction = predict.predict(self.rules, terms)
        self.terms = sorted(terms)
        self.literal = {t[1:-1]: t for t in terms if t.startswith('"')}
        self.machine()

    def check(self, path, text):
        stream = tokens(text)
        error = self.first_error(stream)
        if error is not None:
            raise AssertionError((path, error, stream[max(0, error-8):error+8]))


def focused(grammar):
    source = r'''(module Demo
  (export f (contract Reusable))
  (import)
  (axiom cb (callback noescape no-reentry) (c-stack 1024) (c-steps 100))
  (struct Pair (left u64) (right u64))
  (contract Reusable (params) (returns u32))
  (effect E (op ask ((x u64)) u64 (uses) (spec (ensures (== result x)))))
  (fn f (generic T (needs less ((l T) (r T)) bool))
    (((x y) Pair) (arg0 T) (buf (mut-slice u8))) u64
    (ct) (stack-fuel 2) (intrinsic example)
    (bounds (stack 4096) (steps 5000))
    (spec (requires (< x y)) (ensures (== result y)))
    (proof (show (<= x y)) (decreases x))
    (let text "(fn not-a-declaration () u64 0) \"quoted\"  ()")
    (fn nested ((v u64)) (+ v '(' ')'))
    (handle (ask y) (with E (op ask ((x u64)) u64 (nested x)))))
  (fn call ((ptr u64)) unit (uses (trust Demo.cb)) (bounds (stack 5000) (steps 400))
    (extern cb))
  (fn change ((p (ref Pair))) unit (uses (write p)) (set! p.left 0))
  (fn reuse ((result u64)) u64 (+ result 1))
  (fn old (x) x)
  (contract old (params (x u64)) (returns u64)))'''
    assert not grammar.accepts(tokens(source))
    output = migrate(source)
    grammar.check('focused', output)
    assert migrate(output) == output
    for part in ('(fn f ((x y) arg0 buf)', '(params (arg1 Pair) (arg0 T) (buf (mut-slice u8)))',
                 '(needs less (contract (params (l T) (r T)) (returns bool)))',
                 '(uses (read arg1) (write buf))', '(requires (< arg1.left arg1.right))',
                 '(ensures (== result arg1.right))', '(ct)', '(stack-fuel 2)', '(intrinsic example)',
                 '(proof f (decreases arg1.left) (show (<= arg1.left arg1.right)))',
                 '(contract ask', '(op ask ((x u64)) u64 (nested x))',
                 '(params (p (ref Pair)))', '(uses (write p))', '(fn reuse (arg0) (+ arg0 1))',
                 '(fn old (x) x)', '(contract old (params (x u64)) (returns u64))'):
        assert part in output, (part, output)
    assert output.count('(extern cb)') == 2 and output.count('(contract old ') == 1
    assert source[source.index('(let text'):source.index('(fn call')] in output
    nested = '''(module Patterns
  (export value)
  (import)
  (struct Pair (left u64) (right u64))
  (struct Quad (low Pair) (high Pair))
  (fn value ((((a _) (_ b)) Quad) (result (slice Pair))) u64
    (uses (read a b result))
    (spec (requires (< a b)) (ensures (forall a 0 b (<= a b))))
    (+ a b (at result 0 result)))
  (fn hidden ((x u8)) u8 (let f (fn ((v u8)) v)) (f x)))'''
    converted = migrate(nested.replace('\n', '\r\n'))
    grammar.check('patterns', converted)
    assert '\n' not in converted.replace('\r\n', '')
    assert '(fn value (((a _) (_ b)) arg1)' in converted
    assert '(requires (< arg0.low.left arg0.high.right))' in converted
    assert '(forall a 0 arg0.high.right (<= a arg0.high.right))' in converted
    assert '(at arg1 0 result)' in converted
    assert '(fn ((v u8)) v)' in converted
    assert '(fn hidden (x)' in converted
    assert migrate(converted) == converted
    ranks = '''(module Ranks
  (export down)
  (import)
  (fn down ((result u8)) u64
    (spec (requires (<= result 10)) (ensures (<= result 100)))
    (proof (decreases result) (show (<= result 100)))
    (fn helper ((x u8)) (spec (requires (< x result)) (ensures (== result x)))
      (proof (decreases result)) x)
    (fn shadow ((result u8)) (spec (requires (< result 20)) (ensures true)) result)
    (when (== result 0) (return 0))
    (return (+ 1 (down (- result 1)))))
  (fn rank ((result u8)) u64 (proof (decreases result)) 0))'''
    converted = migrate(ranks)
    grammar.check('ranks', converted)
    for part in ('(requires (<= arg0 10))', '(ensures (<= result 100))',
                 '(proof down (decreases arg0) (show (<= result 100)))',
                 '(proof rank (decreases arg0))', '(requires (< x arg0))',
                 '(ensures (== result x))', '(proof (decreases arg0)) x)',
                 '(requires (< result 20)) (ensures true)) result)', '(down (- arg0 1))'):
        assert part in converted, (part, converted)
    assert migrate(converted) == converted
    for invalid in ('(', '()', '(module M (export) (import) (fn f () u64))',
                    '(module M (export) (import) (fn f ((x)) bool x))',
                    '(module M (export) (import) (fn f () u8 (proof (decreases a) (decreases b)) 1))',
                    '(module M (export) (import) (fn f () bool (ct) (ct) true))',
                    '(module M (export) (import) (fn f () bool "broken))'):
        try:
            migrate(invalid)
        except ValueError:
            continue
        raise AssertionError(('invalid source accepted', invalid))


def visibility(grammar):
    source = '''(module Surface
  (export visible E (contract Rule))
  (import)
  (effect E (op close ((n u64)) u64 (spec (ensures (is-value n)))))
  (contract Rule (params (n u64)) (returns u64) (uses) (requires (safe n)))
  (fn visible ((n u64)) u64
    (spec (requires (nonzero n)) (ensures (follows n result)))
    (body-only n))
  (fn nonzero ((n u64)) bool (!= n 0))
  (fn follows ((n u64) (v u64)) bool
    (spec (ensures (same n v)))
    (same n v))
  (fn same ((a u64) (b u64)) bool (== a b))
  (fn body-only ((n u64)) u64 n)
  (fn safe ((n u64)) bool true)
  (fn is-value ((n u64)) bool true))'''
    output = migrate(source)
    grammar.check('visibility', output)
    assert migrate(output) == output
    assert rows(output) == {k: '(uses)' for k in
                            ('visible', 'Rule', 'nonzero', 'same', 'follows', 'is-value', 'safe')}


def rows(text):
    module = parse(text)
    return {d[1].atom: ' '.join(text[row.start:row.end].split())
            for d in module if d.head == 'contract'
            for row in d if row.head == 'uses'}


def linked(tmp, grammar):
    # Deliberately order the consumer before its dependencies and include
    # forward references, cycles and a canonical provider.
    consumer = tmp / 'a.blade'
    relay = tmp / 'b.blade'
    provider = tmp / 'c.blade'
    consumer.write_text('''(module Client
  (export call existing shadow unpack copy tag-only mutate fixed pure project)
  (import Relay Device)
  (fn call () u64 (relay))
  (fn existing () u64 (uses (trust Device.io)) (Relay.relay))
  (fn shadow () u64 (read))
  (fn read () u64 4)
  (fn unpack (((a b) Pair)) u64 (spec (ensures (== result b))) b)
  (fn project (((a b) (ref Pair))) unit (uses (write a) (read b)) unit)
  (fn copy ((v Device.Copy) (x Tagged)) bool (uses (write v)) true)
  (fn tag-only ((k Kind) (n u8)) u8 (uses (read k n)) n)
  (fn mutate ((v (ref Pair)) (buf (mut-slice u8))) unit
    (uses (write v) (read buf)) (set! v.left 0))
  (fn fixed ((xs (array u8 4))) unit (uses (write xs)) (set! (at xs 0) 1))
  (fn pure () u64 (spec (ensures (== result (read)))) 4))''')
    relay.write_text('''(module Relay
  (export relay)
  (import Device)
  (fn relay () u64 (uses) (right))
  (fn left () u64 (uses) (if false (right) (Device.read)))
  (fn right () u64 (left)))''')
    provider.write_text('''(module Device
  (export read Pair Copy Kind Tagged)
  (import)
  (axiom io (ok true))
  (axiom valid (ok true))
  (struct Pair (open-record) (left u64) (right u64))
  (type Copy Pair)
  (enum Kind u8 (First 0) (Last 1))
  (enum Tagged u8 (Value 0 u8) (None 1))
  (contract read (params) (returns u64) (uses linux (trust io valid)))
  (fn read () (argc)))''')
    canonical = provider.read_bytes()
    command = [sys.executable, TOOL]
    checked(*command, '--write', provider, relay, consumer)
    assert provider.read_bytes() == canonical
    assert not checked(*command, '--check', consumer, provider, relay).stdout
    for path in (consumer, relay, provider):
        grammar.check(path, path.read_text())
    caps = '(uses linux (trust Device.io Device.valid))'
    assert rows(relay.read_text()) == {'relay': caps, 'left': caps}
    assert rows(consumer.read_text()) == {
        'call': caps,
        'existing': '(uses linux (trust Device.valid) (trust Device.io))',
        'shadow': '(uses)', 'read': '(uses)', 'pure': '(uses)',
        'unpack': '(uses (read arg0))', 'copy': '(uses (read v x))',
        'tag-only': '(uses)', 'mutate': '(uses (write v) (write buf))',
        'fixed': '(uses (write xs))', 'project': '(uses (write arg0))',
    }
    assert '(== result arg0.right)' in consumer.read_text()


def mixed(tmp, grammar):
    base = tmp / 'base.blade'
    implementation = tmp / 'impl.blade'
    consumer = tmp / 'entry.blade'
    base.write_text('''(module Base (export (contract Query)) (import)
  (axiom impl (ok true))
  (contract Query (params) (returns u64) (uses linux (trust Base.impl))))''')
    implementation.write_text('''(module Impl (export a) (import Base)
  (contract a Base.Query)
  (fn a () 1))''')
    consumer.write_text('''(module Entry (export b specialized) (import Impl)
  (fn b () u64 (a))
  (fn map (generic T) ((x T)) T (let _ (a)) x)
  (instance specialized map u64))''')
    checked(sys.executable, TOOL, '--write', base, implementation, consumer)
    output = consumer.read_text()
    grammar.check('mixed', output)
    assert rows(output) == {'b': '(uses linux (trust Base.impl))',
                            'map': '(uses linux (trust Base.impl))'}
    assert migrate(output) == output


def linux(grammar):
    source = '''(module Host
  (export fetch no-io via-direct local map)
  (import)
  (axiom allowed (nr 1) (args))
  (fn direct () u64 (argc))
  (fn via-direct () u64 (direct))
  (fn no-io () u64 (spec (ensures (== result (argc)))) 0)
  (fn local () u64 (let read (fn ((n u64)) n)) (read 7))
  (fn map (generic T (needs write ((x T)) u64)) ((x T)) u64 (write x))
  (fn fetch () u64 (uses (syscall allowed))
    (proof (by trust allowed))
    (syscall0 1)))'''
    output = migrate(source)
    grammar.check('linux', output)
    assert rows(output) == {'fetch': '(uses linux (trust Host.allowed) (syscall allowed))',
                            'no-io': '(uses)', 'via-direct': '(uses linux)',
                            'local': '(uses)', 'map': '(uses)'}
    assert migrate(output) == output


def cli(tmp):
    src = tmp / 'example.blade'
    src.write_text('(module M (export f) (import) (fn f () u64 42))')
    original = src.read_bytes()
    command = [sys.executable, TOOL]
    updated = checked(*command, src).stdout
    assert b'(contract f (params) (returns u64) (uses))' in updated
    checked(*command, '--check', src, status=1)
    broken = tmp / 'invalid.blade'
    broken.write_text('(module Broken')
    checked(*command, '--write', src, broken, status=2, error=None)
    assert src.read_bytes() == original
    checked(*command, '--write', src)
    assert src.read_bytes() == updated
    assert not checked(*command, '--check', src).stdout


def corpus(tmp, grammar):
    copies = tmp / 'sources'
    files = []
    for folder in ('compiler', 'std', 'examples', 'test', 'bench', 'grammar/examples'):
        paths = sorted((ROOT / folder).rglob('*.blade'))
        assert paths, folder
        for path in paths:
            copy = copies / path.relative_to(ROOT)
            copy.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, copy)
            files.append(copy)
    checked(sys.executable, TOOL, '--write', copies, timeout=120)
    for copy in files:
        text = copy.read_bytes().decode('ascii')
        grammar.check(copy, text)
        assert migrate(text) == text, copy
    print(f'canonical_migrations={len(files)} LL1_conflicts=0')


if __name__ == '__main__':
    with workspace('/tmp') as tmp:
        grammar = Canonical(tmp)
        focused(grammar)
        visibility(grammar)
        linux(grammar)
        cli(tmp)
        linked(tmp, grammar)
        mixed(tmp, grammar)
        corpus(tmp, grammar)
