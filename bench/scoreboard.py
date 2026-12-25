#!/usr/bin/env python3
"""Pin one Linux CPU, rebuild from source and compare checksum-checked workloads.

By default the S1 test evaluator lowers Blade to C. These runs are not verified
self-hosted compiler results. A --driver executable replaces that lowering:
DRIVER {native|wasm32} SOURCE OUTPUT. Native executables implement ref_c/main.c's
CLI; WASM modules export prepare(), run() and checksum() -> i64.
"""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
import shutil
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns

if __package__:
    from .blade import score
else:
    from blade import score

BENCH = Path(__file__).resolve().parent
ROOT = BENCH.parent
REF = BENCH / 'ref_c'
BASES = ('gcc-O3', 'clang-O3')
TARGETS = ('native', 'wasm32')
MEASURES = ('runtime_ms', 'compile_ms', 'binary_bytes')


def require(ok, message):
    if not ok:
        raise ValueError(message)


def run(*argv, data=None, log=False):
    proc = subprocess.run(argv, cwd=ROOT, input=data, capture_output=True, timeout=900)
    if proc.returncode:
        msg = (proc.stdout + proc.stderr)[-1600:].decode(errors='replace')
        raise RuntimeError(f'{argv[0]} exited {proc.returncode}: {msg}')
    return proc.stdout + proc.stderr if log else proc.stdout


def milliseconds(start):
    return (perf_counter_ns() - start) / 1e6


def bootstrap(tmp):
    # Fresh output directory, no prebuilt tools. No claim of a cold OS page cache.
    stages = {}
    chain = perf_counter_ns()

    def stage(name, start, image=None):
        path = tmp / name
        if image is None:
            image = path.read_bytes()
        else:
            path.write_bytes(image)
        require(image.startswith(b'\x7fELF'), f'invalid {name} image')
        path.chmod(0o700)
        stages[name] = dict(ms=milliseconds(start), bytes=len(image),
                            sha256=hashlib.sha256(image).hexdigest())
        return path

    source = (ROOT / 'seed/hex0.hex').read_bytes()
    raw = bytes.fromhex(' '.join(line.partition('#')[0] for line in source.decode().splitlines()))
    seed = stage('hex0', chain, raw)
    require(run(seed, data=source) == raw, 'hex0 did not reproduce itself')
    start = perf_counter_ns()
    asm = stage('asm0', start, run(seed, data=(ROOT / 'seed/asm0.hex').read_bytes()))
    start = perf_counter_ns()
    vm = stage('lisp0', start, run(asm, data=(ROOT / 'lisp/lisp0.asm').read_bytes()))
    smoke = tmp / 'smoke.lisp'
    smoke.write_text('(print (+ 40 2))\n')
    require(run(vm, smoke).strip() == b'42', 'lisp0 smoke test failed')
    cold_ms = milliseconds(chain)
    boot = ROOT / 'boot/boot.lisp'
    sources = sorted((ROOT / 'src').glob('*.blade'))
    pending = None
    fixed = None
    if not boot.is_file():
        pending = 'boot/boot.lisp not present'
    elif not (ROOT / 'src/main.blade').is_file():
        pending = 'src/main.blade not present'
        # The Lisp compiler can land before the self-hosted compiler driver.
        start = perf_counter_ns()
        run(vm, boot, ROOT / 'test/boot/hello.blade', '-o', tmp / 'boot_sample')
        hello = stage('boot_sample', start)
        require(run(hello) == b'Hello, Blade!\n', 'boot compiler smoke test failed')
        cold_ms = milliseconds(chain)
    else:
        driver = (vm, boot)
        for name in ('blade0', 'blade1', 'blade2'):
            start = perf_counter_ns()
            out = tmp / name
            run(*driver, *sources, '-o', out)
            exe = stage(name, start)
            driver = (exe, '--mode=dev')
        fixed = (tmp / 'blade1').read_bytes() == (tmp / 'blade2').read_bytes()
        require(fixed, 'self-hosting fixed point failed')
        cold_ms = milliseconds(chain)
    return dict(stages=stages, cold_ms=cold_ms, pending=pending, fixed_point=fixed,
                boot_source_bytes=boot.stat().st_size if boot.is_file() else None)


def verification(tmp):
    def suite(name, target):
        root = tmp / name
        return run('make', '-s', '-C', ROOT / 'test' / name, target, 'CC=gcc', 'OPT=-O3',
                   'CONFIG=score', f'OUT={root}', f'BUILD={root}', log=True).decode()

    def metric(text, key, index=0):
        values = re.findall(r'\b' + key + r'=([0-9]+(?:\.[0-9]+)?)(?=\s|$)', text)
        require(len(values) > index, f'missing {key}: {text[-320:]}')
        return float(values[index])

    grammar = run(sys.executable, 'test/test_grammar.py', '--bench').decode()
    kernel = suite('proof_kernel', 'measure')
    solver = suite('solver', 'bench')
    tval = suite('trans_val', 'bench')
    nonfunc = suite('nonfunc', 'bench')
    isa = suite('isa_x86_64', 'run')
    require(metric(isa, 'diff_mismatches') == 0, 'ISA mismatch')
    values = dict(grammar_mb_s=metric(grammar, 'parse_mb_s'),
                  kernel_msteps_s=metric(kernel, 'score_check_steps_per_sec') / 1e6,
                  solver_median_us=metric(solver, 'median_solve_check_us'),
                  tval_gcc_O2_us=metric(tval, 'avg_prove_replay_us'),
                  tval_gcc_O3_us=metric(tval, 'avg_prove_replay_us', 1),
                  nonfunc_gcc_us=metric(nonfunc, 'verify_us_per_fn'),
                  nonfunc_clang_us=metric(nonfunc, 'verify_us_per_fn', 1),
                  isa_diff_sequences=int(metric(isa, 'diff_sequences')))
    require(min(values.values()) > 0, 'nonpositive verifier measurement')
    return values


def wasm_linker():
    linker = shutil.which('wasm-ld')
    if not linker and shutil.which('rustc'):
        root = Path(run('rustc', '--print', 'sysroot').decode().strip())
        linker = root / 'lib/rustlib/x86_64-unknown-linux-gnu/bin/gcc-ld/wasm-ld'
    require(linker and os.access(linker, os.X_OK), 'install wasm-ld or provide --driver')
    return str(linker)


def build(tmp, source, reference, target, driver, linker):
    out = tmp / f'{source.stem}.{target}'
    c = tmp / 'workload.c'
    times = []
    for _ in range(3):
        out.unlink(missing_ok=True)
        start = perf_counter_ns()
        if driver:
            run(driver, target, source, out)
        else:
            run(tmp / 's1', 'check', source)
            c.write_text(score.lower(source, reference, target == 'wasm32'))
            flags = ('-O3', '-std=gnu11', '-ffp-contract=off', '-Werror', '-Wno-psabi')
            if target == 'native':
                run('gcc', *flags, '-static', '-s', '-I', REF, '-I', source.parent,
                    REF / 'main.c', c, '-o', out)
            else:
                run('clang', *flags, '--target=wasm32', '-ffreestanding', '-nostdlib',
                    '-msimd128', f'-fuse-ld={linker}', '-Wl,--no-entry,--strip-all',
                    '-Wl,--export=prepare,--export=run,--export=checksum,-z,stack-size=1048576',
                    c, '-o', out)
        times.append(milliseconds(start))
        require(out.is_file() and out.stat().st_size, f'no output for {source}')
    ms = median(times)
    if target == 'native':
        row = json.loads(run(out, source.stem, target, str(ms), '--json'))
        for key in ('checksum', 'items', 'unit', 'workload'):
            require(row[key] == reference[key], f'{source}: native {key} mismatch')
        runtime = row['runtime_ms']
    else:
        runtime = float(run('node', BENCH / 'blade/run_wasm.mjs', out, reference['checksum']))
    return dict(compile_ms=ms, binary_bytes=out.stat().st_size, runtime_ms=runtime)


def comparisons(tmp, selected, driver, linker):
    names = [selected] if selected else list(score.SHAPES)
    refs = json.loads(run('sh', REF / 'run.sh', '--json', *([selected] if selected else [])))
    if not driver:
        tool = ROOT / 'grammar/tool'
        run('gcc', '-std=c11', '-O3', tool / 'main.c', tool / 'format.c', tool / 'parse.c',
            '-o', tmp / 's1')
    results = []
    for name in names:
        pair = [r for r in refs if r['workload'] == name and r['variant'] in BASES]
        require(len(pair) == 2 and {r['variant'] for r in pair} == set(BASES), name)
        for key in ('items', 'unit', 'checksum'):
            require(pair[0][key] == pair[1][key], f'{name}: inconsistent C {key}')
        runs = {r['variant']: {m: r[m] for m in MEASURES} for r in pair}
        for target in TARGETS:
            source = BENCH / 'blade' / (name + '.blade')
            runs[target] = build(tmp, source, pair[0], target, driver, linker)
        require(all(math.isfinite(n) and n>0 for row in runs.values() for n in row.values()),
                f'{name}: bad measurement')
        ratios = {t: {b: {m: runs[t][m] / runs[b][m] for m in MEASURES}
                      for b in BASES} for t in TARGETS}
        results.append(dict(workload=name, items=pair[0]['items'], unit=pair[0]['unit'],
                            checksum=pair[0]['checksum'], runs=runs, ratios=ratios))
    return results


def table(data):
    host, boot = data['machine'], data['bootstrap']
    print(f"CPU {host['cpu']} | {host['model']} | {host['revision'][:12]}")
    print(f"Cold chain {boot['cold_ms']:.3f} ms (fresh outputs):", '  '.join(
        f"{stage} {row['ms']:.3f}ms/{row['bytes']}B" for stage,row in boot['stages'].items()))
    print(boot['pending'] or 'blade1 == blade2')
    fields = [f'{k}={v:g}' for k,v in data['verification'].items()]
    print('  '.join(fields[:4]), '  '.join(fields[4:]), sep='\n')
    print(data['lowering'])
    print('Ratios = target / reference (lower is better); run / compile / file bytes')
    print(f'{"workload":14} {"target":7} {"run ms":>9} {"build ms":>10} {"bytes":>9}'
          f'{"vs gcc -O3":>24}{"vs clang -O3":>24}')
    for row in data['benchmarks']:
        for t in TARGETS:
            raw = row['runs'][t]
            ratios = [' / '.join(f'{row["ratios"][t][b][m]:.3g}' for m in MEASURES) for b in BASES]
            print(f'{row["workload"]:14} {t:7} {raw["runtime_ms"]:9.3f} {raw["compile_ms"]:10.3f}'
                  f'{raw["binary_bytes"]:9} {ratios[0]:>23} {ratios[1]:>23}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--json', action='store_true', help='emit only machine-readable JSON')
    parser.add_argument('--workload', choices=score.SHAPES, help='default: all eight')
    parser.add_argument('--cpu', type=int, help='default: first allowed logical CPU')
    parser.add_argument('--driver', type=Path, help='use a direct compiler adapter, not C lowering')
    args = parser.parse_args()
    require(__debug__, 'test assertions must be enabled')
    allowed = os.sched_getaffinity(0)
    cpu = min(allowed) if args.cpu is None else args.cpu
    require(cpu in allowed, f'CPU {cpu} outside process affinity')
    os.sched_setaffinity(0, {cpu})
    os.environ.update(LC_ALL='C', CC='gcc', CFLAGS='-O3', MAKEFLAGS='')
    driver = args.driver.resolve() if args.driver else None
    linker = None if driver else wasm_linker()
    machine = dict(cpu=cpu, kernel=platform.release(), arch=platform.machine(),
                   model=next(line.split(':',1)[1].strip() for line in Path('/proc/cpuinfo')
                              .read_text().splitlines() if line.startswith('model name')),
                   revision=run('git', 'rev-parse', 'HEAD').decode().strip(),
                   toolchains={tool: run(tool,'--version').decode().splitlines()[0]
                               for tool in ('gcc','clang','node')}, wasm_ld=linker)
    with TemporaryDirectory() as directory:
        tmp = Path(directory)
        boot = bootstrap(tmp)
        verify = verification(tmp)
        rows = comparisons(tmp, args.workload, driver, linker)
    require(os.sched_getaffinity(0) == {cpu}, 'CPU affinity changed')
    data = dict(schema=1, machine=machine, bootstrap=boot, verification=verify, benchmarks=rows,
                lowering=str(driver) if driver else 'S1 test lowering via C (not self-hosted or proof-checked): GCC native, Clang WASM32 + Node V8',
                protocol='Fresh bootstrap files, OS caches retained. Median of 3 builds including link. '
                         'Median of 5 timed kernel calls after warmup; prepare/checksum untimed. '
                         'Ratios are target/reference; native includes static harness/libc, WASM excludes Node.')
    data['metrics_collected'] = (2*len(boot['stages']) + 1 + len(verify) +
                                 sum(len(r['runs'])*len(MEASURES) for r in rows))
    if args.json:
        print(json.dumps(data, indent=2, allow_nan=False))
    else:
        table(data)


if __name__ == '__main__':
    try:
        main()
    except (OSError, RuntimeError, ValueError, subprocess.TimeoutExpired) as exc:
        sys.exit(f'scoreboard: {exc}')
