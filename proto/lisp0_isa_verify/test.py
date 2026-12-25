"""Run unmodified seed-built Lisp0, first natively, then inside the ISA model."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'test'))
import test_lisp0

CASES = {
    'arithmetic': ('''(print (+ 123 (* -7 12)))
        (print (/ -108 5)) (print (% -108 5)) (print (- 6 42))
        (print (= 17 17)) (print (< -5 -3))''', b'39\n-21\n-3\n-36\n#t\n#t\n'),
    'bytes': (r'''(print "tag\x3a\tchecked")''', b'tag:\tchecked\n'),
    'closures': ('''(define adder (lambda (x) (lambda (y) (+ x y))))
        (define inc (adder 1)) (gc) (print (inc 41))
        (print ((lambda (x) ((lambda (x) x) 99)) 10))''', b'42\n99\n'),
    'tail': ('''(define loop (lambda (n a)
        (if (= n 0) a (loop (- n 1) (+ n a))))) (print (loop 20000 0))''', b'200010000\n'),
    'cheney': ('''(define v (vector 2)) (vector-set! v 0 v)
        (define cell (cons 'alive (make-bytes 32)))
        (bytes-set! (cdr cell) 31 88) (vector-set! v 1 cell)
        (define churn (lambda (n) (if (= n 0) nil
          (begin (make-bytes 1048576) (churn (- n 1))))))
        (churn 40) (gc) (print (= cell (vector-ref v 1)))
        (print (car cell)) (print (bytes-ref (cdr cell) 31))
        (vector-set! v 1 123) (print v) (gc) (print v)''',
        b'#t\nalive\n88\n#(#<cycle> 123)\n#(#<cycle> 123)\n'),
    'grammar': ('''(define src (read-file (argv 1)))
        (print (bytes-len src)) (define forms (read-all-from-bytes src))
        (gc) (print (car (car forms))) (print (car (cdr (car forms))))
        (print (bytes-eq? src (read-file (argv 1)))) (print forms)''', None),
    'error': ('''(print 9) (print (/ 12 0))''', b'9\n'),
}


def check(ok, msg):
    if not ok:
        raise AssertionError(msg)


def execute(args, cwd, exe=None):
    p = subprocess.run(args, cwd=cwd, executable=exe, capture_output=True, timeout=120)
    return p.returncode, p.stdout, p.stderr


def main():
    model = Path(sys.argv[1]).resolve()
    steps = cycles = flags = strings = undefined = faults = 0
    hits = [0]*12
    with TemporaryDirectory() as tmp:
        path = Path(tmp)
        vm = test_lisp0.build(path)
        test_lisp0.check_elf(vm)
        check(vm.stat().st_size == 9190, 'wrong bootstrap binary')
        grammar = (ROOT/'grammar/examples/quicksort.blade').read_bytes()
        (path/'quicksort.blade').write_bytes(grammar)
        for name, (program, expected) in CASES.items():
            (path/'case.lisp').write_text(program)
            native = execute(['lisp0', 'case.lisp', 'quicksort.blade'], path, vm)
            check(native[0] == (1 if name=='error' else 0), (name, native))
            if name == 'grammar':
                check(native[1].startswith(f'{len(grammar)}\nmodule\nSort\n#t\n((module Sort'.encode()), native)
            else:
                check(native[1]==expected, (name, native))
            actual = execute([model, vm], path)
            check(actual==native, (name, actual, native))
            n, gc, syscalls, reads, reps, stack, values, bad, unmapped, *counts = map(int, (path/'stats').read_text().split())
            check(len(counts)==len(hits) and n>reads>0 and syscalls>0, name)
            if name=='cheney':
                check(gc>=4, 'missing automatic collections')
            if name=='tail':
                check(0 < stack < 4096 and 0 < values < 4096, 'unbounded call stack')
            steps += n; cycles += gc; flags += reads; strings += reps
            undefined += bad; faults += unmapped
            hits = [a+b for a, b in zip(hits, counts)]
            print(f'{name}: steps={n} gc={gc} stack={stack} values={values} output={len(actual[1])} exit={actual[0]}')
    check(all(hits) and not undefined and not faults, hits)
    print(f'model_steps_executed={steps} gc_cycles_in_model={cycles} bit_exact_vs_linux=1')
    print(f'checked_flag_consumers={flags} string_iterations={strings} undefined_reads={undefined} page_faults={faults}')


if __name__ == '__main__':
    main()
