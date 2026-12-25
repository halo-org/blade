import json
from pathlib import Path
import random
import subprocess
import sys
from grammar import Grammar
from examples_test import run_examples


def run(mode, data, expect=0):
    p = subprocess.run([sys.argv[1], mode, '-'], input=data, capture_output=True)
    assert p.returncode == expect, (mode, data[:120], p.returncode, p.stderr)
    return p.stdout if not expect else p.stderr


def leaves(tree):
    if isinstance(tree, str):
        yield tree.encode()
    else:
        for t in tree[1:]:
            yield from leaves(t)


def roundtrip(source):
    ast = json.loads(run('--ast', source))
    canonical = run('--fmt', source)
    assert run('--fmt', canonical) == canonical
    run('--check', canonical)
    spec = run('--spec', source)
    assert b'proof' not in spec and b'begin' not in spec
    for _ in range(4):
        shuffled = b''.join(rng.choice([b' ', b'\r\n', b'\t ', b'\n    ']) + t for t in leaves(ast))
        assert b'not canonical' in run('--check', shuffled, 1)
        assert run('--fmt', shuffled) == canonical
        assert json.loads(run('--ast', shuffled)) == ast
    return ast


rng = random.Random(18)
for bad in ('s = "a" | "a" "b" ;', 's = [ "a" ] "a" ;', 's = { "a" } "a" ;',
            's = x y "a" ; x = [ "a" ] ; y = [ "b" ] ;', 's = { [ "a" ] } ;'):
    try:
        Grammar(bad)
    except ValueError as e:
        assert 'LL(1)' in str(e)
    else:
        raise AssertionError(bad)

examples = {p.stem: roundtrip(p.read_bytes()) for p in Path('examples').glob('*.blade')}
tokens = sum(len(list(leaves(t))) for t in examples.values())
assert len(examples) == 5
prefix = b'module M=struct let f():Unit using[] effects[] bounds[stack=0] ensures true='
for expr in [b'if a then if b then c else d else e', b'x.f(1,b)[0](c)',
             b'begin var i:u32=1;while i<5 invariant i<=5 decreases 5-i do set i<-i+1;done;i end',
             b'begin let x:Pair[A,B]=pair(a,b); set x.first<-2; x.first end',
             b'match x with | None -> y | Some(v) -> v end',
             b'f(' + b'x,' * 10000 + b'x)', b'(' * 150 + b'x' + b')' * 150]:
    roundtrip(prefix + expr + b' end')
for op in b'+ - * / % == != < <= > >= && ||'.split():
    roundtrip(prefix + b'a' + op + b'b end')
roundtrip(b'module M = struct @a(x) @b(y) let f():Unit using[] effects[] bounds[s=0] ensures true=unit end')

invalid = [b'', b'module M=struct end', prefix, prefix + b'x end garbage',
           prefix + b'x end\x00', prefix + b'unit end // prose', b'opaque opaque ' + prefix,
           prefix.replace(b'using[]', b'') + b'unit end', prefix.replace(b'stack=0', b'') + b'unit end',
           prefix.replace(b'ensures true', b'') + b'unit end', prefix + b'unit proof end end']
for expr in [b'1+2*3', b'a<b<c', b'let', b'1x', b'01', b'f(1,)', b'f(,)', b'@', b'if x then y',
             b'match x with end', b'x..y', b'begin let x=1; end', b'begin x; end', b'1 // 2',
             b'begin while x do done; unit end', b'\xff', b'\x00', b'(' * 10000 + b'1' + b')' * 10000]:
    invalid.append(prefix + expr + b' end')
for src in invalid:
    assert b'syntax error' in run('--fmt', src, 1)
print('roundtrip and canonical checks passed; corpus tokens', tokens, 'rejections', len(invalid))
run_examples(examples)
