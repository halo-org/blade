"""Compile and measure alternative schedules, checking every generated result."""
from bench import blade, pin
import subprocess


if __name__ == '__main__':
    pin()
    for flags, names in [
        ('', ['byte_scan','simd_dot','btree_ops']),
        ('STREAMING=0', ['byte_scan']),
        ('SEARCH=0', ['btree_ops']),
        ('HUGE=1', ['byte_scan','simd_dot','btree_ops']),
        ('DOT_BATCH=128', ['simd_dot']),
        ('DOT_BATCH=512', ['simd_dot']),
        ('STRIPES=1 PREFETCH=0', ['simd_dot']),
        ('STRIPES=2', ['simd_dot']),
        ('PREFETCH=0', ['simd_dot']),
        ('PREFETCH=4096', ['simd_dot']),
    ]:
        subprocess.run(['cc','-Ibuild','-O2','-std=c11',*['-D'+x for x in flags.split()],
                        'emit.c','-o','build/alternative'],check=True)
        subprocess.run(['build/alternative'],check=True)
        for name in names:
            print(name,flags or 'default',blade(name),flush=True)
