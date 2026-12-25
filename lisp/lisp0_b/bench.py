"""Measure both VMs on the same files, excluding generated ELF execution.

make bench
python3 bench.py ../../build/lisp0_b/lisp0 --tree ../../build/lisp0_a \
    --surface ../../proto/lisp_surface
"""
import argparse
import hashlib
from pathlib import Path
import re
import statistics
import subprocess
import tempfile
import time


HERE = Path(__file__).resolve().parent
SAMPLES = 11
SHA = '7c7128592969d71f1f374c08ba64190c35507b31135671a3d641134ee609909c'


def resident(vm, script, tmp):
    # wait4 can include the pre-exec Python parent's HWM. Neither runtime
    # frees mappings. Inspect actual resident pages at workload completion.
    probe = tmp / 'probe.lisp'
    probe.write_bytes(script.read_bytes() + b'\n(print (read-file "/proc/self/smaps_rollup"))')
    text = subprocess.check_output([vm, probe, tmp / 'probe.elf'])
    return int(re.search(rb'Rss:\s+([0-9]+) kB', text)[1])


def measure(vms, tmp, surface):
    fib, emit = HERE / 'fib.lisp', HERE / 'emit.lisp'
    large = tmp / 'large.lisp'
    large.write_text(emit.read_text().replace('(tree 8)', '(tree 12)').replace('768', '12288'))
    cases = {'fib28': [fib], 'mini_compiler': [emit], 'large_compiler': [large]}
    if surface:
        cases['boot_compiler'] = [surface / 'boot.lisp', surface / 'demo.blade']
    timings = {name: {case: [] for case in cases} for name in vms}
    first = {}
    for sample in range(SAMPLES + 1):  # one warmup followed by alternating pairs
        order = list(vms) if sample % 2 else list(reversed(vms))
        for case, inputs in cases.items():
            for name in order:
                command = [vms[name], *inputs]
                image = tmp / f'{case}-{sample}-{name}'
                if case == 'fib28':
                    start = time.perf_counter_ns()
                    output = subprocess.check_output(command)
                    ns = time.perf_counter_ns() - start
                    assert output == b'317811\n'
                else:
                    command.append(image)
                    start = time.perf_counter_ns()
                    subprocess.run(command, check=True)
                    ns = time.perf_counter_ns() - start
                    data = image.read_bytes()
                    assert first.setdefault(case, data) == data
                    if case == 'mini_compiler':
                        assert hashlib.sha256(data).hexdigest() == SHA
                    native = subprocess.run([image], capture_output=True, timeout=3)
                    assert native.returncode == 42 and not native.stderr
                    assert native.stdout == (b'OK\n' if case == 'boot_compiler' else b'')
                if sample:
                    timings[name][case].append(ns)
    medians = {}
    for name, vm in vms.items():
        print(name, 'binary_bytes', vm.stat().st_size)
        print(name, 'peak_rss_kb', max(resident(vm, p, tmp) for p in (fib, emit)))
        medians[name] = {}
        for case, samples in timings[name].items():
            ms = statistics.median(samples) / 1e6
            print(name, f'{case}_ms', ms)
            medians[name][case] = ms
    if 'tree' in vms:
        for case in cases:
            ratio = medians['tree'][case] / medians['bytecode'][case]
            print(f'{case}_speedup', round(ratio, 4))


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('vm', type=Path)
    ap.add_argument('--tree', type=Path)
    ap.add_argument('--surface', type=Path)
    args = ap.parse_args()
    vms = {'bytecode': args.vm.resolve()}
    if args.tree:
        vms['tree'] = args.tree.resolve()
    print('bytecode asm_loc', sum(len(p.read_text().splitlines()) for p in HERE.glob('*.s')))
    with tempfile.TemporaryDirectory() as tmp:
        measure(vms, Path(tmp), args.surface)
