"""Cross-check a second input per kernel, independent of published checksums."""
from pathlib import Path
import re
import subprocess

from bench import REF, WORK, pin, blade, checksum


def search_rules():
    # Every admissible insertion rank and occupancy, including dirty keys
    # beyond the active prefix. Validate both lower_bound specializations.
    for n in range(16):
        for rank in range(n+1):
            for stale in (0, 0xffff, 0xaaaa, 0x5555):
                smaller = ((1 << rank)-1) | (stale << n)
                pos = 0
                for step in (8,4,2,1):
                    if pos+step <= n and smaller >> (pos+step-1) & 1:
                        pos += step
                    if step == 8:
                        active = (smaller >> pos) & ((1 << (n-pos))-1)
                        assert pos+active.bit_count() == rank
                assert pos == rank


def differential():
    pin()
    delta = 137
    subprocess.run(['cc','-std=c11','-O2','-Ibuild',f'-DSEED_DELTA={delta}',
                    'emit.c','-o','build/perturbed'],check=True)
    subprocess.run(['build/perturbed'],check=True)
    oracle = Path('build/oracle.c')
    for name in WORK:
        src = (REF/(name+'.c')).read_text()
        pattern = r'unsigned id = (\d+)' if name == 'sexpr_parse' else r'uint64_t seed = (\d+)'
        src,n = re.subn(pattern,lambda m:m[0]+' + '+str(delta),src)
        assert n == 1
        oracle.write_text(src + '''
int main(void) {
    prepare(); run();
    printf("%llx\\n",(unsigned long long)checksum());
    return 0;
}
''')
        subprocess.run(['gcc','-O3','-I',REF,oracle,'-o','build/oracle'],check=True)
        expected = int(subprocess.check_output(['build/oracle']),16)
        assert expected != checksum(name)
        blade(name, expected)
        print(name, 'alternate input OK', f'{expected:016x}')


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('tests require assertions enabled')
    search_rules()
    try:
        differential()
    finally:
        subprocess.run(['build/emit'], check=True)
