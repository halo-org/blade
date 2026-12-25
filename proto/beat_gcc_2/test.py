"""Compare complete prepared inputs and output buffers, also for held-out seeds."""
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from bench import REF, WORK, blade, checksum, pin

ENC = Path('../../test/isa_x86_64/enc')
ORACLE = r'''
int main(void) {
    prepare();
    run();
    fprintf(stderr, "%016llx\n", (unsigned long long)checksum());
#ifdef SAT
    fwrite(formulas, 1, sizeof formulas, stdout);
    int blank[variables] = {0};
    for (int i = 0; i < instances; ++i) {
        fwrite(&sat[i], 1, sizeof sat[i], stdout);
        fwrite(sat[i] ? states[i].value : blank, 1, sizeof blank, stdout);
    }
#else
    fwrite(source, 1, sizeof source, stdout);
    fwrite(code, 1, sizeof code, stdout);
#endif
    return ferror(stdout);
}
'''


def oracle(d, name, delta):
    src = (REF / (name + '.c')).read_text()
    src, n = re.subn(r'uint64_t seed = (\d+)', lambda m: m[0] + ' + ' + str(delta), src)
    assert n == 1
    target = d / 'oracle'
    path = target.with_suffix('.c')
    path.write_text(src + ORACLE)
    flag = '-DSAT' if name == 'sat_tiny' else '-DMC'
    subprocess.run([os.getenv('CC', 'cc'), '-O3', '-std=c11', flag, '-I', REF,
                    path, '-o', target], check=True)
    p = subprocess.run([target], capture_output=True, check=True, timeout=60)
    return p.stdout, int(p.stderr, 16)


def emit(d, delta, dump):
    args = [os.getenv('CC', 'cc'), '-O2', '-std=c11', '-I', ENC, f'-DSEED_DELTA={delta}']
    if dump:
        args.append('-DDUMP')
    subprocess.run([*args, 'emit.c', '-o', d/'emit'], check=True)
    subprocess.run(['./emit'], cwd=d, check=True)


def compare(d, delta):
    targets = {name: d / (name + '.elf') for name in WORK}
    refs = {name: oracle(d, name, delta) for name in WORK}
    emit(d, delta, True)
    for name, path in targets.items():
        raw = subprocess.check_output([path], timeout=60)
        assert raw == refs[name][0], (name, delta, 'input or output buffer mismatch')
    emit(d, delta, False)
    for name, path in targets.items():
        raw, expected = refs[name]
        assert (expected == checksum(name)) == (delta == 0)
        if not delta:
            assert path.read_bytes() == (Path('build') / path.name).read_bytes()
        blade(path, expected)
        print(f'{name} delta={delta}: {len(raw)} bytes equal; checksum={expected:016x}')


if __name__ == '__main__':
    pin()
    with TemporaryDirectory() as tmp:
        for offset in (0, 1, 17, 137):
            compare(Path(tmp), offset)
