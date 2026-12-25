from pathlib import Path
from random import Random
from statistics import median
from subprocess import run
import sys
from tempfile import TemporaryDirectory

import generate
import minilisp
from samples import Node, test_samples

BUILD = Path(sys.argv[1])
RULES, TERMS, LEXICAL = generate.grammar(Path('blade.ebnf').read_text())
SYMBOLS = TERMS + list(RULES)
PROGRAMS = sorted(Path('programs').glob('*.blade'))


def native(mode, *paths, ok=True):
    result = run([BUILD/'s3', '--'+mode, *paths], capture_output=True, timeout=60)
    assert result.returncode == (0 if ok else 1), (mode, paths, result.stderr)
    return result.stdout


def lisp(path):
    result = minilisp.run(Path('parser.lisp'), path, BUILD/'grammar.bin')
    if result == 0:
        return None
    nodes = []
    while result:
        (tag, (pos, size)), result = result
        nodes.append((tag, pos, size))
    nodes.reverse()
    return nodes


def tree(path, compare=True):
    text = path.read_bytes()
    rows = [tuple(map(int, line.split())) for line in native('tree', path).splitlines()]
    if compare:
        assert rows == lisp(path), path
    stack = []
    tokens = []
    for tag, pos, size in reversed(rows):
        if tag < len(TERMS):
            token = text[pos:pos+size].decode()
            stack.append([token])
            tokens.append(token)
        else:
            parts = [x for _ in range(size) for x in stack.pop()]
            kind = SYMBOLS[tag]
            stack.append(parts if kind.startswith('_') else [Node(kind, parts)])
    ((root,),) = stack
    return root, list(reversed(tokens))


def conflicts():
    generate.check(RULES)
    for grammar in ('s = "a" | "a" "b" ;', 's = [ "a" ] "a" ;',
                    's = { [ "a" ] } ;', 's = a | b ; a = [ "a" ]; b = [ "b" ];',
                    's = a "a" ; a = b ; b = [ "a" ] ;'):
        try:
            generate.check(generate.lower(grammar)[0])
        except ValueError as e:
            assert 'conflicts' in str(e), e
        else:
            raise AssertionError(grammar)


def roundtrip(temp):
    assert len(PROGRAMS) == 5
    modules = []
    for path in PROGRAMS:
        raw = path.read_bytes()
        native('check', path)
        assert native('fmt', path) == raw
        root, tokens = tree(path)
        modules.append(root)
        spec = native('spec', path)
        assert spec.count(b'ensure ') == raw.count(b'ensure ')
        assert b'return' not in spec and b'proof' not in spec
        for seed in range(3):
            rng = Random(seed)
            temp.write_text(''.join(t + rng.choice([' ', '\t', '\n\r ']) for t in tokens))
            native('check', temp, ok=False)
            assert tree(temp, compare=not seed)[0] == root
            assert native('fmt', temp) == raw
            assert native('spec', temp) == spec
    print('C and Lisp trees equal; formatter idempotent; whitespace round trips passed')
    test_samples(modules)


def edge_cases(path):
    path.write_text('opaque mod m{@rev(3) pub type lanes=simd[u32;4];'
                    'const k:u32=0xff;spec same(a:u32,b:u32)=a==b;'
                    'fn f()->u32 uses(heap)bounds(stack:8,steps:9){'
                    'spec{ensure result==1;}return (1+2)/3;proof{assert !false;}}}')
    expected = tree(path)
    assert native('spec', path).startswith(b'spec same(a: u32, b: u32) = a == b;\nfn f()')
    fmt = native('fmt', path)
    path.write_bytes(fmt)
    assert native('fmt', path) == fmt and tree(path) == expected
    base = 'mod m { fn f() -> u32 uses() bounds(stack: 8, steps: 16) { spec { ensure true; } return 1; } }'
    invalid = ['', 'mod a {}', base + ' more', base + '\x00', base + ' // trailing',
               '/*x*/' + base, base.replace(' m ', ' fn '), base.replace(' m ', ' a__b '),
               base.replace(' m ', ' a_ '), base.replace(' m ', ' é '),
               base.replace('fn f', '@note(abc) fn f'), base.replace('uses()', ''),
               base.replace('spec { ensure true; }', ''), base.replace('return 1;', 'return 1; do f();'),
               base.replace('return 1;', 'while true { do f(); } return 1;'),
               base.replace('return 1;', 'f(); return 1;')]
    invalid.extend(base.replace('return 1', 'return ' + e) for e in
                   ('1 + 2 * 3', '1 < 2 < 3', '01', '0x', '0xzz', '1x', '2_3', 'a = 1', 'f(1,)', '"x"'))
    for source in invalid:
        path.write_text(source)
        native('parse', path, ok=False)
        assert lisp(path) is None, source
    path.write_text(base.replace('return 1', 'return ' + '('*4096 + '1' + ')'*4096))
    native('parse', path)
    path.write_text(base.replace('return 1;', 'do x();'*20000 + 'return 1;'))
    native('parse', path)
    print(len(invalid), 'negative cases; deep and wide parsing passed')


def bench():
    for file in ('parser.h', 'format.h', 'parser.lisp', 'generate.py'):
        print(file, 'nonblank_loc', sum(bool(s.strip()) for s in Path(file).read_text().splitlines()))
    print('spec_audit_lines', len(native('spec', *PROGRAMS).splitlines()))
    print('generated_loc', len((BUILD/'grammar.h').read_text().splitlines()))
    lines = native('bench', *PROGRAMS).decode().splitlines()
    print(*lines, sep='\n')
    print('median_parse_mb_s', median(float(x.split()[1]) for x in lines[2:]))


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('tests require assertions')
    conflicts()
    with TemporaryDirectory() as directory:
        path = Path(directory)/'example.blade'
        edge_cases(path)
        roundtrip(path)
    if '--bench' in sys.argv:
        bench()
