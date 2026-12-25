"""Execute the Blade backend on verified-MIR fixtures via the native test lowering."""
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

from test_frontend import ROOT, TOOL, read, translate
from test_lisp0 import build, check_elf

FILES = [ROOT/'src'/f'{name}.blade' for name in ('opt','x64','elf64','tval','main')]


def interface(modules):
    # Signatures at the frontend, proof gate and Linux intrinsic boundary.
    arity = {'lex': 2, 'parse': 2, 'check': 3, 'lower': 4, 'vcgen': 3,
             'solve': 5, 'verify': 6, 'u32': 1, 'u64': 1, 'window': 3,
             'argc': 0, 'argv': 1, 'mmap': 1, 'view-as': 2, 'read': 2,
             'write': 2, 'openat': 4, 'close': 1, 'build-core': 3}
    for m in modules:
        exports = {f[1] for f in m[4:]}
        assert set(m[2][1:]) <= exports
        for f in m[4:]:
            if f[0] == 'fn':
                assert f[1] not in arity, f[1]
                arity[f[1]] = len(f[2])-1
    forms = set('let var set! put for return when if while body invariant decreases at field ref len'.split())
    forms.update('+ - * / % ^ | & == != >> << < > <= >= and or not'.split())

    def visit(tree):
        if not isinstance(tree, list):
            return
        head, *args = tree
        if head == 'call':
            head, *args = args
        if head not in forms:
            assert head in arity and len(args) == arity[head], tree
        for arg in args:
            visit(arg)
    for m in modules:
        for f in m[4:]:
            if f[0] == 'fn':
                visit(f[-1])


def pipeline(tmp, vm, boot):
    sources = [ROOT/'src'/f'{m}.blade' for m in ('arena','lex','parse','fmt')]
    # Use local modules after integration; prior to that, run the actual
    # concurrent checker and proof implementations from the named git objects.
    stages = [
        ('731708e2ea7a5d13e7cffecece1c6004208ed709f0fdb534e604bade2345ddea',
         ('check','mir','vcgen')),
        ('504eab023530ee01fe3bb34b7b2205f2924f61756f80024afa551eb84bb5949f',
         ('kernel','solver')),
    ]
    for revision,names in stages:
        for name in names:
            path = ROOT/'src'/f'{name}.blade'
            if not path.exists():
                path = tmp/f'{name}.blade'
                data = subprocess.check_output(['git','show',revision+':src/'+path.name],cwd=ROOT)
                path.write_bytes(data)
            sources.append(path)
    sources.append(ROOT/'src'/'direct.blade')
    compiler = tmp/'blade'
    subprocess.run([vm,boot,*sources,*FILES,'-o',compiler],check=True,timeout=30)
    check_elf(compiler)
    compiler.chmod(0o700)
    cases = [('42',0,42), ('(+ 3 6)',0,9), ('missing',4,None),
             ('(/ 3 0)',6,None), ('(+ 18446744073709551615 1)',6,None)]
    source = tmp/'input.blade'
    for mode in ('dev','release'):
        for i,(expr,status,result) in enumerate(cases):
            source.write_text('(module Demo (export main) (import) (fn main (params) u64 '
                              '(uses) (bounds (stack 64) (heap 0) (steps 64)) '
                              f'(body (return {expr}))))')
            out,proof = tmp/f'{mode}{i}',tmp/f'{mode}{i}.btv'
            p = subprocess.run([compiler,mode,source,out,proof],timeout=10)
            assert p.returncode == status,(mode,expr,p.returncode)
            if status:
                assert not out.exists() and not proof.exists()
            else:
                check_elf(out)
                data = out.read_bytes()
                cert = proof.read_bytes()
                assert cert[:4] == b'BTV1' and cert[16:16+len(data)] == data
                assert subprocess.run([out],timeout=5).returncode == result
    print(f'compiler_bytes={compiler.stat().st_size} cli_cases={2*len(cases)}')


def run(tmp):
    cc = os.environ.get('CC', 'cc')
    s1 = tmp/'s1'
    subprocess.run([cc, '-O2', TOOL/'parse.c', TOOL/'format.c', TOOL/'main.c', '-o', s1], check=True)
    probe = [ROOT/'test/boot/inst.blade',ROOT/'test/boot/backend.blade']
    for mode in ('core','check'):
        subprocess.run([s1,mode,*FILES,*probe], check=True)
    modules = [read(p) for p in FILES]
    interface(modules)
    # Main.backend is the verified-MIR entry. Neither a solver nor a mock
    # source verifier is linked in this backend-only executable.
    main = modules[-1]
    modules[-1] = main[:4] + [f for f in main[4:] if f[1] in ('backend','equal-bytes')]
    text = '\n'.join(line for m in modules for line in translate(m))
    (tmp/'backend.h').write_text(text)
    flags = ['-std=gnu11','-O2','-Wall','-Wextra','-Werror']
    if '--sanitize' in sys.argv:
        flags += ['-fsanitize=address,undefined','-fno-sanitize-recover=all','-g']
    exe = tmp/'test'
    subprocess.run([cc,*flags,'-I',tmp,ROOT/'test/backend_native.c','-o',exe],check=True)
    subprocess.run([exe],cwd=tmp,check=True,timeout=30)
    # The raw seed chain must independently produce byte-identical programs.
    vm = build(tmp)
    boot = Path(os.environ.get('BLADE_BOOT', ROOT/'boot/boot.lisp'))
    if not boot.exists() and 'BLADE_BOOT' not in os.environ:
        # For the parallel P1_04 branch before integration. Never download code.
        revision = 'd6678f6dc5f7599b614706ae15d28febbbae273b1f3772150e74a3682c056071'
        boot = tmp/'boot.lisp'
        boot.write_bytes(subprocess.check_output(['git','show',revision+':boot/boot.lisp'],cwd=ROOT))
    pipeline(tmp, vm, boot)
    backend = tmp/'probe'
    subprocess.run([vm,boot,*probe,*FILES[:-1],'-o',backend],check=True,timeout=20)
    check_elf(backend)
    backend.chmod(0o700)
    for name in ('dev','release'):
        image = tmp/name
        args = [] if name == 'dev' else ['release']
        emitted = subprocess.check_output([backend,*args],timeout=5)
        assert emitted == image.read_bytes(),name
        check_elf(image)
        image.chmod(0o700)
        for n in (0,1,5,17):
            assert subprocess.run([image]+['x']*n,timeout=5).returncode == n*8+6
    loc = spec = 0
    for path in FILES:
        depth = 0
        for line in path.read_text().splitlines():
            loc += 1
            if depth or line.strip().startswith('(spec'):
                spec += 1
                depth += line.count('(')-line.count(')')
        assert depth == 0
    print(f'backend_blade_loc={loc} spec_lines={spec} core_subset_valid=1')
    print('probe_bytes={} dev_bytes={} release_bytes={}'.format(
        *(p.stat().st_size for p in (backend,tmp/'dev',tmp/'release'))))


if __name__ == '__main__':
    with TemporaryDirectory() as d:
        run(Path(d))
