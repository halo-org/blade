"""Exercise the Blade frontend bodies natively, independently of boot.lisp.

The test-only lowering below implements the monomorphic operations used by
these four modules. It erases specs; it is not a proof checker or bootstrap.
"""
from pathlib import Path
import os
import subprocess
import sys
from tempfile import TemporaryDirectory

from test_grammar import ROOT, TOOL, FILES, predict, tokens, positives, negatives, module

MODULES = [ROOT/'src'/(name+'.blade') for name in ('arena','lex','parse','fmt')]


def read(path):
    stack = [[]]
    for token in tokens(path.read_text()):
        if token.startswith('('):
            stack.append([token[1:]])
        elif token == ')':
            item = stack.pop()
            stack[-1].append(item)
        else:
            stack[-1].append(token)
    assert len(stack)==1 and len(stack[0])==1
    return stack[0][0]


def name(s):
    return 'v_'+s.replace('-','_')


def ctype(t):
    if isinstance(t,str):
        if t=='unit':
            return 'void'
        if t=='linux':
            return 'u64'
        return t if t in ('u8','u32','u64','bool') else name(t)
    if t[0]=='ref':
        return ctype(t[1])+' *'
    assert t[0] in ('slice','mut-slice','array')
    return 'Slice_'+ctype(t[1])


def expr(x, refs):
    if isinstance(x,str):
        if x.startswith('"'):
            return '((Slice_u8){(u8*)'+x+',sizeof('+x+')-1})'
        if x[0].isdigit():
            return x+'ULL'
        if x=='unit':
            return '((void)0)'
        if x in ('true','false'):
            return x
        return name(x)
    op,*args=x
    if op=='tag':
        return name(args[1])
    if op=='field':
        symbol='->' if args[0] in refs else '.'
        return '('+expr(args[0],refs)+')'+symbol+name(args[1])
    a=[expr(y,refs) for y in args]
    if op=='u64':
        return '(u64)('+a[0]+')'
    if op=='len':
        return '('+a[0]+').len'
    if op=='at':
        return f'AT({a[0]},{a[1]})'
    if op in ('ref','not'):
        return ('&' if op=='ref' else '!')+'('+a[0]+')'
    if op in '+ - * / % & | ^ << >> == != <= >= < > and or'.split():
        return '('+a[0]+{'and':'&&','or':'||'}.get(op,op)+a[1]+')'
    return name(op)+'('+','.join(a)+')'


def block(form,refs):
    assert form[0]=='body'
    refs=list(refs)
    out=['{']
    def e(x):
        return expr(x,refs)
    for op,*a in form[1:]:
        if op=='var':
            n,t=a[:2]
            init=e(a[2]) if len(a)>2 else '{0}'
            if isinstance(t,list) and t[0]=='array':
                init='{('+ctype(t[1])+'['+t[2]+']){0},'+t[2]+'}'
            line=f'{ctype(t)} {name(n)}={init};'
        elif op=='let':
            line=f'__auto_type {name(a[0])}={e(a[1])};'
            if isinstance(a[1],list) and a[1][0]=='ref':
                refs.append(a[0])
        elif op=='call':
            line=e(a)+';'
        elif op=='put':
            line=f'AT({e(a[0])},{e(a[1])})={e(a[2])};'
        elif op=='set!':
            line=f'{e(a[0])}={e(a[1])};'
        elif op=='call':
            line=e(a)+';'
        elif op=='return':
            line='return '+e(a[0])+';'
        elif op in ('when','if'):
            line='if ((bool)'+e(a[0])+')'+block(a[1],refs)
            if op=='if':
                line+='else '+block(a[2],refs)
        elif op=='for':
            i=name(a[0])
            line=f'for(u64 {i}={e(a[1])},stop={e(a[2])}; {i}<stop; ++{i})'+block(a[-1],refs)
        elif op=='while':
            line='while ((bool)'+e(a[0])+')'+block(a[-1],refs)
        else:
            raise ValueError(op)
        out.append(line)
    return '\n'.join(out+['}'])


def translate(program):
    for kind,n,*parts in program[4:]:
        ident=name(n)
        if kind=='struct':
            (_,size,align),*fields=parts
            yield 'typedef struct {'
            for key,t,_ in fields:
                yield f'{ctype(t)} {name(key)};'
            yield '} '+ident+';'
            yield f'_Static_assert(sizeof({ident})=={size} && _Alignof({ident})=={align},"layout");'
            for key,_,offset in fields:
                yield f'_Static_assert(offsetof({ident},{name(key)})=={offset},"offset");'
            yield f'SLICE({ident});'
        elif kind=='enum':
            yield f'typedef {ctype(parts[0])} {ident};'
            for key,k in parts[1:]:
                yield f'enum {{ {name(key)}={k} }};'
        elif kind=='const':
            t,x=parts
            rhs='{(u8*)'+x+',sizeof('+x+')-1}' if x.startswith('"') else expr(x,[])
            yield f'static const {ctype(t)} {ident}={rhs};'
        elif kind=='fn':
            params,ret=parts[:2]
            args=','.join(ctype(t)+' '+name(key) for key,t in params[1:])
            refs=[key for key,t in params[1:] if isinstance(t,list) and t[0]=='ref']
            yield f'{ctype(ret)} {ident}({args})'+block(parts[-1],refs)
        else:
            assert kind in ('axiom','meta')


def check_tables(programs):
    grammar=predict.Grammar('blade.ebnf')
    constants={d[1]:d[3][1:-1] for module in programs for d in module[4:] if d[0]=='const' and d[3].startswith('"')}
    # The perfect hash must cover all 65 space-terminated keyword records.
    heads = [x[2:-1] for x in grammar.terms[:65]]
    assert heads == sorted(heads) and all(len(h) < 10 for h in heads)
    assert constants['Heads'] == ''.join(h.ljust(10) for h in heads)
    slots = [chr(48+69)]*256
    for i, word in enumerate(heads):
        h = (8*len(word)+106*ord(word[0])+ord(word[-1])) & 255
        assert slots[h] == chr(48+69)
        slots[h] = chr(48+i)
    assert constants['Slots'] == ''.join(slots).replace(chr(92), chr(92)*2)
    for decl in programs[1][4:]:
        if decl[0]=='const' and decl[1].startswith('Tok'):
            assert decl[1]=='Tok'+predict.tag(grammar.terms[int(decl[3])]).title()
    # Sparse triples: column equivalence class, child, resume state.
    rows=grammar.machine()
    columns=list(zip(*rows))
    unique=list(dict.fromkeys(columns))
    labels=bytes(unique.index(col) for col in columns)
    edges=bytearray()
    offsets=bytearray([0])
    for row in zip(*unique):
        for i,action in enumerate(row):
            if action:
                edges.extend((i,action>>8,action&255))
        offsets.append(len(edges)//3)
    for key,data in [('Column',labels),('Row',offsets),('Edges',edges)]:
        assert data.hex()==constants[key],key
    return b''.join(action.to_bytes(2,'little') for row in rows for action in row)


def run(exe,mode,data,expected=0):
    p=subprocess.run([exe,mode,'-'],input=data,capture_output=True,timeout=10)
    assert p.returncode==expected,(mode,p.returncode,data[:100],p.stderr[:500])
    return p.stdout


def verify(tmp):
    flags=[os.environ.get('CC','cc'),'-O2','-std=gnu11','-Wall','-Wextra','-Werror']
    s1=tmp/'s1'
    subprocess.run([*flags,'parse.c','format.c','main.c','-o',s1],cwd=TOOL,check=True)
    subprocess.run([s1,'core',*MODULES],check=True)
    subprocess.run([s1,'check',*MODULES],check=True)
    programs=[read(path) for path in MODULES]
    chart=check_tables(programs)
    generated=tmp/'translated.h'
    generated.write_text('\n'.join(line for p in programs for line in translate(p)))
    native=tmp/'frontend'
    if '--sanitize' in sys.argv:
        flags+=['-fsanitize=address,undefined','-fno-sanitize-recover=all','-g']
    subprocess.run([*flags,'-I',tmp,ROOT/'test/frontend_native.c','-o',native],check=True)
    run(native,'limits',chart)
    spec_lines=0
    audit_lines=0
    loc=0
    for path in MODULES+FILES:
        data=path.read_bytes()
        assert run(native,'fmt',data)==data
        audit=run(native,'audit',data)
        assert audit==run(s1,'audit',data),path
        varied=b'\t\n'.join(t.encode() for t in tokens(data.decode()))
        assert run(native,'fmt',varied)==data
        assert run(native,'audit',varied)==audit
        if path in MODULES:
            audit_lines+=len(audit.splitlines())
            nesting=0
            for line in data.decode().splitlines():
                if nesting or line.strip().startswith('(spec'):
                    spec_lines+=1
                    nesting+=line.count('(')-line.count(')')
            assert nesting==0
            loc+=len(data.splitlines())
    for src in positives():
        data=src.encode()
        canonical=run(native,'fmt',data)
        assert canonical==run(s1,'fmt',data)==run(native,'fmt',canonical)
    for depth in (1,128,254,255):
        data=module('(const B bool '+'(not '*depth+'true'+')'*depth+')').encode()
        if depth==255:
            run(native,'fmt',data,1)
        else:
            assert run(native,'fmt',data)==run(s1,'fmt',data)
    rejected=list(negatives())
    for src in rejected:
        run(native,'fmt',src.encode(),1)
    print(f'frontend_blade_loc={loc} spec_lines={spec_lines} audit_lines={audit_lines} core_subset_valid=1 self_parse_pass=1')
    print(f'{len(chart)//2} actions, {len(MODULES)} self modules, {len(FILES)} examples, {len(rejected)} rejections')


if __name__=='__main__':
    with TemporaryDirectory() as directory:
        verify(Path(directory))
