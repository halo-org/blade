"""Execute the Blade backend on verified-MIR fixtures via the native test lowering."""
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

from native_cli import Blade
from test_frontend import ROOT, read, translate
from test_lisp0 import build, check_elf

FILES = [ROOT/'src'/f'{name}.blade' for name in ('opt','x64','elf64','tval','main')]


def interface(modules):
    # Signatures at the frontend, proof gate and Linux intrinsic boundary.
    arity = {'lex': 2, 'parse': 2, 'check': 3, 'lower': 4, 'vcgen': 3,
             'solve': 5, 'verify': 6, 'u32': 1, 'u64': 1, 'window': 3,
             'argc': 0, 'argv': 1, 'mmap': 1, 'view-as': 2, 'read': 2,
             'write': 2, 'openat': 4, 'close': 1, 'build-core': 3, 'arm64': 3, 'wasm-build': 2}
    for m in modules:
        exports = {f[1] for f in m[4:]}
        assert set(m[2][1:]) <= exports
        for f in m[4:]:
            if f[0] == 'fn':
                assert f[1] not in arity, f[1]
                arity[f[1]] = len(f[2])-1
            elif f[0] == 'struct':
                arity[f[1]] = len(f)-3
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
    sources = sorted((ROOT/'src').glob('*.blade'))
    compiler = tmp/'blade'
    subprocess.run([vm,boot,*sources,'-o',compiler],check=True,timeout=30)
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
    probe = [ROOT/'test/boot/inst.blade',ROOT/'test/boot/backend.blade']
    Blade(tmp).canonical(FILES + probe)
    modules = [read(p) for p in FILES]
    interface(modules)
    # Main.backend is the verified-MIR entry. Neither a solver nor a mock
    # source verifier is linked in this backend-only executable.
    tval = modules[-2]
    cut = next((i for i, f in enumerate(tval[4:], 4) if f[1] == 'FrameInfo'), len(tval))
    modules[-2] = tval[:cut]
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
