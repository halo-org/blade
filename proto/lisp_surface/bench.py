#!/usr/bin/env python3
"""Measure executable source and process-inclusive medians, not native run time."""

import ast
import csv
import re
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from variants import ROOT, VARIANTS, build


def surface(spec, boot):
    # Count nonblank, non-comment physical lines of each standalone pair.
    def loc(source, marker):
        return sum(1 for line in source.splitlines() if line.strip()
                   and not line.lstrip().startswith(marker))

    primitives, = [n for n in ast.walk(ast.parse(spec))
                   if isinstance(n, ast.FunctionDef) and n.name == 'primitives']
    names = [key.value for key in primitives.body[0].value.keys]
    forms = re.findall(r"head == '([^']+)'", spec)
    if len(set(names + forms)) != len(names + forms):
        raise ValueError('duplicate binding')
    runtime = loc(spec, '#')
    compiler = loc(boot, ';')
    return dict(lisp0_primitive_count=len(names), lisp0_special_forms_count=len(forms),
                lisp0_spec_loc=runtime, mini_boot_loc=compiler, combined_loc=runtime + compiler,
                combined_bytes=len((spec + boot).encode('ascii')))


def measure(cmd, expected, binary=None):
    samples = []
    for _ in range(11):
        if binary:
            binary.unlink(missing_ok=True)
        start = time.perf_counter_ns()
        output = subprocess.check_output(cmd, timeout=60)
        samples.append((time.perf_counter_ns() - start) / 1e6)
        if output != expected:
            raise ValueError(output)
        if binary:
            result = subprocess.run([binary], capture_output=True, timeout=3)
            if (result.stdout, result.stderr, result.returncode) != (b'OK\n', b'', 42):
                raise ValueError(result)
    return statistics.median(samples)


def main():
    writer = None
    with tempfile.TemporaryDirectory() as td:
        dest = Path(td)
        for variant in VARIANTS:
            row = dict(variant=variant, **surface(*build(variant, dest)))
            interpreter = [sys.executable, dest / 'lisp0.py']
            image = dest / 'demo.elf'
            row['end_to_end_compile_ms'] = measure(
                interpreter + [dest / 'boot.lisp', ROOT / 'demo.blade', image], b'', image)
            row['fib28_ms'] = (measure(interpreter + [ROOT / 'fib.lisp'], b'317811\n')
                               if variant == 'core' else '')
            if writer is None:
                writer = csv.DictWriter(sys.stdout, row.keys())
                writer.writeheader()
            writer.writerow(row)
            sys.stdout.flush()


if __name__ == '__main__':
    main()
