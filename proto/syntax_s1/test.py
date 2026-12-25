"""Independent derivation counter for blade.ebnf and C parser/formatter tests."""
from collections import Counter
from functools import cache
from pathlib import Path
from random import Random
import re
import subprocess


def grammar():
    text = Path('blade.ebnf').read_text()
    lex = re.compile(r'"[^"]+"|\[[^\]]+\]|#x[0-9a-f]+|\w+|[+*|()]')
    names = re.split(r'(?m)^(\w+)\s*::=', text)
    definitions = {}

    def choice():
        options = []
        while True:
            seq = []
            while tokens and tokens[-1] not in ('|', ')'):
                x = tokens.pop()
                if x == '(':
                    x = choice()
                    assert tokens.pop() == ')'
                if tokens and tokens[-1] in ('*', '+'):
                    x = (tokens.pop(), x)
                seq.append(x)
            assert seq
            options.append(('seq', *seq))
            if not tokens or tokens[-1] != '|':
                return ('alt', *options)
            tokens.pop()

    assert not names[0]
    for i in range(1, len(names), 2):
        name, rhs = names[i:i+2]
        assert not lex.sub('', rhs).strip() and name not in definitions
        tokens = lex.findall(rhs)[::-1]
        definitions[name] = choice()
        assert not tokens
    return definitions


RULES = grammar()


def derivations(text):
    def advance(states, rule):
        after = Counter()
        for i, count in states.items():
            for j, ways in match(rule, i).items():
                after[j] += count * ways
        return after

    @cache
    def match(rule, i):
        if isinstance(rule, str):
            if rule in RULES:
                return match(RULES[rule], i)
            if rule[0] == '[':
                ok = i < len(text) and re.fullmatch(rule, text[i])
                return Counter({i+1: 1}) if ok else Counter()
            literal = chr(int(rule[2:], 16)) if rule[0] == '#' else rule[1:-1]
            return Counter({i+len(literal): 1}) if text.startswith(literal, i) else Counter()
        tag, *args = rule
        if tag == 'alt':
            out = Counter()
            for arg in args:
                out.update(match(arg, i))
            return out
        current = Counter({i: 1})
        if tag == 'seq':
            for arg in args:
                current = advance(current, arg)
            return current
        out = current.copy() if tag == '*' else Counter()
        while current:
            current = advance(current, args[0])
            out.update(current)
        return out

    result = match('file', 0)[len(text)]
    match.cache_clear()
    return result


def run(mode, text, good=True):
    p = subprocess.run(['./s1', mode, '-'], input=text.encode(), capture_output=True)
    assert p.returncode == (0 if good else 1), (text[:80], p.stderr[:400])
    return p.stdout.decode()


fixture = '''(opaque V (export copy) (fn copy (params (x (vec u32 4))) (vec u32 4)
(meta ct true) (caps (read x) (alloc scratch 16)) (effects read alloc)
(bounds (steps 1) (stack 0)) (requires true) (ensures (eq result x))
(proof (show (eq x x)) (by reflexivity)) (body (return x))))'''


def mutations():
    yield from ('', ' ', '()', '(opaque V (export f))', fixture[:-1], fixture + fixture,
                fixture + '\0', fixture + '; note', '/*meta*/' + fixture, fixture + ')')
    for src, dst in [
        ('opaque', 'module'), ('copy', '1copy'), ('copy', 'a..b'), ('copy', '名'),
        ('copy', 'copy.'), ('copy', '_'), ('(export copy)', '(export)'),
        ('V (export', 'V(export'), (') (fn', ')(fn'), ('vec u32 4', 'vec u32 0'),
        ('vec u32 4', 'vec u32'), ('vec', 'lanes'), ('ct true', 'ct 1'),
        ('ct true', 'ct false true'), ('meta', 'note'), ('ct', 'prose'),
        ('(read x)', '(io x)'), ('alloc scratch 16', 'alloc scratch'),
        ('(effects read alloc)', '(effects io)'), ('(effects read alloc)', ''),
        ('(caps', '(requires'), ('steps 1', 'steps 01'), ('steps 1', 'steps 0'),
        ('stack 0', 'stack -1'), ('stack 0', 'stack 1 2'), ('stack 0', 'stack n'),
        ('(requires true)', '(requires)'), ('(requires true)', ''), ('ensures', 'body'),
        ('proof', 'verify'), ('(proof (show (eq x x)) (by reflexivity))', '(proof)'),
        ('by reflexivity', 'by 0'), ('return x', 'return x + 1'), ('return x', 'return x 1'),
        ('return x', 'return (1)'), ('return x', 'for i 0 1 (body (return i))'),
        ('return x', 'if true (body (return x))'), ('(return x)', ''),
    ]:
        assert src in fixture
        yield fixture.replace(src, dst, 1)


rng = Random(1234)
samples = sorted(Path('examples').glob('*.blade'))
assert len(samples) == 5
for text in [fixture, *(s.read_text() for s in samples)]:
    assert derivations(text) == 1
    expected = run('fmt', text)
    assert run('check', expected) == '' and run('fmt', expected) == expected
    for trial in range(5):
        sep = lambda _: rng.choice(('\t', '\r\n', ' ', ' \t  '))
        noisy = '  \n' + re.sub(r'\s+', sep, text.replace('(', '( ').replace(')', ' )'))
        if trial == 0:
            assert derivations(noisy) == 1
        assert run('fmt', noisy) == expected
        run('check', noisy, False)
    audit = run('spec', expected)
    assert '(requires ' in audit and '(proof' not in audit and '(body' not in audit

for count, bad in enumerate(mutations(), 1):
    assert derivations(bad) == 0, bad
    run('fmt', bad, False)

for depth, good in [(200, True), (300, False)]:
    run('fmt', fixture.replace('return x', 'return ' + '(id ' * depth + 'x' + ')' * depth), good)
print(f'{len(RULES)} grammar rules; unique canonical/noisy parses; {count} rejects; depth and AST checks passed')
