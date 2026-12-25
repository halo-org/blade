"""Test: make test. Eleven cold processes per cell: make bench.

The only host-language computations before the timed section are dialect
lowering, source generation and correctness oracles. Each measured process
reads its own Lisp and Blade sources, lowers both, and writes a fresh ELF.
"""
import json
from pathlib import Path
import random
import re
from statistics import median
import subprocess
import sys
from time import perf_counter_ns

from build import build
from generate import OPS, execute, generate, tokens
from lower import lower


MODES = {'baseline': (False, False), 'indexed': (True, False),
         'packed': (False, True), 'optimized': (True, True)}
METRICS = ['function_lookups', 'function_probes', 'env_lookups', 'env_probes',
           'gc_collections', 'gc_pause_ns', 'longest_gc_ns', 'peak_heap_bytes',
           'intern_calls', 'intern_probes']


def run(args, data=b'', status=0):
    result = subprocess.run(args, input=data, capture_output=True, timeout=8)
    if result.returncode != status or (status == 0 and result.stderr):
        raise AssertionError((args, result.returncode, result.stdout[:128], result.stderr[:128]))
    return result.stdout


def check_compiler(path, count):
    # Exercise every generated table entry and opcode. Shuffle to break any
    # dependency on declaration order and compare both code and behavior.
    names = tokens(count)
    rng = random.Random(30)
    cases = [[], names, rng.sample(names, count), rng.choices(names, k=1024)]
    if count >= 64:
        cases.append(['AD20', 'AD22'])
    target = path.with_suffix('.output')
    for program in cases:
        elf = run([path], ''.join(program).encode())
        assert len(elf) == 134 + 3*len(program)
        assert elf[:7] == b'\x7fELF\x02\x01\x01'
        assert int.from_bytes(elf[96:104], 'little') == len(elf)
        encoded = bytearray(b'\xb8\0\0\0\0')
        for name in program:
            _, opcode, modrm = OPS[ord(name[0]) & 7]
            encoded.extend((opcode, modrm, int(name[2:])))
        assert elf[120:] == encoded + b'\x89\xc7\xb8\x3c\0\0\0\x0f\x05'
        target.write_bytes(elf)
        target.chmod(0o755)
        assert run([target], status=execute(program)) == b''
    for data, error in [(b'XR0', 2), (b'XR32', 4), (b'XS00', 4), (b'zzzz', 4)]:
        assert run([path], data, error) == b''


def primitives(vm, root):
    test = root/'primitive.lisp'
    test.write_text('''(define b (make-bytes 8))
(print (store-le! b 0 -258 8))
(print (store-le! b 8 1 0))
(print (bytes-ref b 0)) (print (bytes-ref b 1)) (print (bytes-ref b 7))
(define c (byte-prefix b 2)) (bytes-set! b 0 0) (gc)
(print (bytes-ref c 0)) (print (length c))
(print (= (symbol-slot 'hello) (symbol-slot (read "hello"))))''')
    assert run([vm,test]) == b'8\n8\n254\n254\n255\n254\n2\n#t\n'
    for case in ('(store-le! "a" 1 0 1)', '(store-le! "a" 0 0 -1)',
                 '(store-le! (make-bytes 16) 0 0 9)', '(store-le! nil 0 1 1)',
                 '(byte-prefix "" 1)', '(byte-prefix "a" -1)', '(symbol-slot 123)'):
        test.write_text(case)
        run([vm,test], status=1)


def profile(stdout):
    numbers = stdout.splitlines()[:len(METRICS)]
    values = dict(zip(METRICS, map(int,numbers), strict=True))
    values['peak_rss_kb'] = int(re.search(rb'Rss:\s+([0-9]+) kB', stdout)[1])
    assert values['gc_collections'] > 0  # T06 always collects before read
    assert values['gc_pause_ns'] >= values['longest_gc_ns'] > 0
    assert 0 < values['peak_heap_bytes'] <= 4194304
    return values


def stress(root, count, commands, bench, check, reference, sample):
    source = generate(sample, count)
    path = root/f'acc-{count}.blade'
    path.write_text(source)
    assert all(s.strip() for s in source.splitlines())
    checker = check()
    projected = checker.project(source)
    if count == 256:
        assert len(source.splitlines()) == 5000 and len(checker.functions) >= 250
    # The independent T33 Python evaluator has no effect on the measured
    # process. Compile its checked, ghost-free projection to compare bytes.
    expected = reference(projected)
    modes = list(MODES) if count == 256 else ['baseline','optimized']
    results = {name: [] for name in modes}
    for trial in range(11 if bench else 1):
        order = modes[trial%len(modes):] + modes[:trial%len(modes)]
        for name in order:
            output = root/f'{name}-{count}.elf'
            output.unlink(missing_ok=True)
            command = [*commands[name,False],path,output]
            start = perf_counter_ns()
            subprocess.run(command, check=True)
            elapsed = perf_counter_ns()-start
            results[name].append(elapsed)
            assert output.read_bytes() == expected
            if not trial:
                check_compiler(output, count)
    records = {}
    for name in modes:
        observations = []
        for _ in range(5 if bench else 1):
            output = root/'profile.elf'
            output.unlink(missing_ok=True)
            observations.append(profile(run([*commands[name,True],path,output])))
            assert output.read_bytes() == expected
        data = {k: median(obs[k] for obs in observations) for k in observations[0]}
        data['peak_rss_kb'] = max(obs['peak_rss_kb'] for obs in observations)
        records[name] = dict(input_blade_loc=len(source.splitlines()), source_bytes=len(source),
                             functions=len(checker.functions), elf_bytes=len(expected),
                             compile_ms=median(results[name])/1e6, **data)
    base, opt = records['baseline'], records['optimized']
    assert base['function_lookups'] == opt['function_lookups']
    assert base['function_probes'] > opt['function_probes']
    assert base['env_probes'] == opt['env_probes']
    if bench:
        print(json.dumps({'tokens':count, 'results':records,
                          'speedup_x':round(base['compile_ms']/opt['compile_ms'],5)}))
    else:
        print(f"PASS: {count} opcodes, {base['functions']} functions, {base['input_blade_loc']} "
              f"lines, {len(expected)}-byte compiler, {len(modes)} variants")


def main(root, bench):
    core = root/'proto/lockstep_core'
    sys.path.insert(0, str(core))
    from check import Check
    from lisp import compile_boot
    sys.setrecursionlimit(20000)  # reference evaluator only
    boot = (core/'boot.lisp').read_text()
    commands = {}
    for prof in (False,True):
        vm = {fast:build(root,fast,prof) for fast in (False, True)}
        for name, (indexed, packed) in MODES.items():
            script = root / (name + ('-profile' if prof else '') + '.lisp')
            script.write_text(lower(boot, indexed, packed, prof))
            commands[name,prof] = [vm[indexed or packed],script]
    primitives(commands['optimized',False][0], root)
    # Smoke-test the dialect adapter on all existing Core examples.
    for path in sorted((core/'samples').glob('*.blade')):
        sample = path.read_text()
        expected = compile_boot(Check().project(sample))
        normalized = re.sub(r'0x[0-9a-fA-F]+', lambda m: str(int(m[0],16)), sample)
        source = root/path.name
        source.write_text(normalized)
        for name in MODES:
            elf = source.with_suffix('.elf')
            run([*commands[name,False], source, elf])
            assert elf.read_bytes() == expected, (path, name)
    sample = (core/'samples/elf.blade').read_text()
    for count in (32,64,128,256):
        stress(root,count,commands,bench,Check,compile_boot,sample)


if __name__ == '__main__':
    assert sys.argv[2] in ('test', 'bench')
    main(Path(sys.argv[1]).resolve(), sys.argv[2] == 'bench')
