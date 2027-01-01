"""Exercise contract binding and erasure through the actual Lisp0 boot compiler."""

from native_cli import checked, read_exe, workspace
from test_boot import BOOT, compile_program
from test_lisp0 import build


PLAIN = '''(module Demo
  (export main)
  (import)
  (contract main (params) (returns u64) (uses))
  (fn main () (return (plus (bump 40))))
  (contract plus (params (x u64)) (returns u64))
  (fn plus (x) (+ x 1))
  (contract bump (params (x u64)) (returns u64))
  (fn bump (x) (+ x 1)))'''

CANONICAL = '''(module Demo
  (export main (contract Increment))
  (import)
  (proof main (decreases 1) (show true))
  (fn main () (return (plus (bump 40))))
  (effect Console
    (contract plus (params (message u8)) (returns unit) (uses))
    (contract flush (params) (returns unit)))
  (contract main (params) (returns u64) (uses) (ensures (== result 42)))
  (contract plus Increment (bounds (stack 40) (steps 8)) (ct))
  (fn plus (x) (+ x 1))
  (spec-fn successor (params (x Int)) (returns Int) (+ x 1))
  (ghost-enum Tree (Leaf Int) (Node Tree Tree))
  (ghost-fn lemma (params (x Int)) (ensures (> (successor x) x))
    (unfold successor x))
  (proof plus (by lemma x))
  (contract Increment (params (x u64)) (returns u64) (uses)
    (stack-fuel 1) (requires (< x 100)) (ensures (== result (successor x))))
  (contract bump (params (x u64)) (returns u64))
  (fn bump (x) (+ x 1)))'''

RECORDS = '''(module Records
  (export main)
  (import)
  (struct Pair (a u8) (b u64))
  (struct Outer (tag u64) (value Pair))
  (contract Base (params (pair Pair)) (returns u64))
  (contract make (params (a u8) (b u64)) (returns Pair))
  (fn make (a b) (Pair a b))
  (contract sum Base)
  (fn sum ((a b)) (+ (u64 a) b))
  (contract diff Base)
  (fn diff ((a b)) (- b (u64 a)))
  (contract inner (params (o Outer)) (returns u64))
  (fn inner ((_ (a b))) (if (== a 1) b 0))
  (contract change (params (p (mut-ref Pair))) (returns unit) (uses (write p)))
  (fn change (p) (set! p.b (+ p.b 1)) (return unit))
  (contract main (params) (returns u64) (uses))
  (fn main ()
    (let (mut p) (type Pair (make 9 10)))
    (change (mut-ref p))
    (+ (sum p) (diff (make 3 14)) (inner (Outer 0 (make 1 11))))))'''

INTERFACES = '''(module Library
  (export (contract Base) (contract Alias) (contract Apply))
  (import)
  (contract Alias Base (bounds (stack 64) (steps 20)))
  (contract Base (params (x u64)) (returns u64) (uses))
  (contract Apply (generic T) (params (x T)) (returns T)))'''

INSTANCES = '''(module Client
  (export main)
  (import Library)
  (instance twice64 twice u64 inc inc)
  (contract twice
    (generic T (needs f (Apply T)) (needs g (contract (params (x T)) (returns T))))
    (params (x T)) (returns T))
  (fn twice (x) (let y (type T (g x))) (f y))
  (contract inc Library.Alias)
  (fn inc (x) (+ x 1))
  (contract dec Base)
  (fn dec (x) (- x 1))
  (instance mixed64 twice u64 dec inc)
  (contract main (params) (returns u64) (uses))
  (fn main () (mixed64 (twice64 40))))'''

ADAPTER = '''(module Adapter
  (export main)
  (import)
  (axiom transform (extern noescape no-reentry) (c-stack 8192) (c-steps 64))
  (contract adapter (params (x u64)) (returns u64) (extern transform)
    (uses (trust Adapter.transform)) (bounds (stack 9000) (steps 128)))
  (fn adapter (x) (extern transform))
  (contract main (params) (returns u64) (uses))
  (fn main () (return 42)))'''


def test_contracts():
    with workspace() as tmp:
        vm = build(tmp)
        output = tmp / 'program'

        def sources(programs):
            paths = []
            for index, text in enumerate(programs):
                path = tmp / f'module{index}.blade'
                path.write_text(text, encoding='ascii')
                paths.append(path)
            return paths

        def run(*programs):
            compile_program(vm, sources(programs), output)
            assert not checked(output, status=42).stdout
            return read_exe(output)

        def reject(reason, *programs):
            output.unlink(missing_ok=True)
            p = checked(vm, BOOT, *sources(programs), '-o', output, status=1, error=None)
            assert reason.encode() in p.stderr, (reason, p.stderr)
            assert not output.exists()

        # Neither declaration order nor ghost forms change the runtime image.
        assert run(PLAIN) == run(CANONICAL)
        run(RECORDS)
        run(RECORDS.replace('(if (== a 1) b 0)',
                            '(if (== a 1) (body (let copy b) copy) (body 0))'))
        run(ADAPTER)
        run(INTERFACES, INSTANCES)
        run(INSTANCES, INTERFACES)
        # Parameter and result types resolve at the base, not at a refinement.
        run("""(module Provider (export Word (contract Cast)) (import)
                 (type Word u8)
                 (contract Cast (params (x Word)) (returns Word) (uses)))""",
            """(module Client (export main) (import Provider)
                 (type Word u64)
                 (contract castByte Cast)
                 (fn castByte (x) x)
                 (contract main (params) (returns u64) (uses))
                 (fn main () (if (== (castByte 298) 42) 42 0)))""")

        # Here Word is narrow in the inherited signature but wide as T.
        # The two calls separately observe each type's arithmetic width.
        run("""(module Provider (export Word (contract Cast)) (import)
                 (type Word u8)
                 (contract Cast (generic T) (params (x Word) (y T)) (returns Word) (uses)))""",
            """(module Client (export main) (import Provider)
                 (type Word u64)
                 (contract narrow Cast)
                 (fn narrow (x y) (+ x 1))
                 (instance narrow64 narrow u64)
                 (contract wide Cast)
                 (fn wide (x y) (if (== (+ y 1) 256) 42 0))
                 (instance wide64 wide Word)
                 (contract main (params) (returns u64) (uses))
                 (fn main () (if (== (narrow64 255 0) 0) (wide64 0 255) 0)))""")

        reject('write through shared reference', RECORDS.replace('(mut-ref ', '(ref '))
        reject('missing function contract', '(module M (export) (import) (fn f () 0))')
        reject('missing function contract', '(module M (export) (import) (fn f () u64 0))')
        reject('expected operation contract', CANONICAL.replace(
            '(contract flush (params) (returns unit))', '(op flush () unit)'))
        reject('invalid need', INTERFACES, INSTANCES.replace(
            '(needs f (Apply T))', '(needs f ((x T)) T)'))
        for declaration in ('(spec (ensures true))', '(op flush () unit)', '(needs f () unit)'):
            reject('invalid declaration', f'(module M (export) (import) {declaration})')
        reject('missing function binder', CANONICAL.replace('(fn plus (x)', '(fn plus ()'))
        reject('binder differs', CANONICAL.replace('(fn plus (x)', '(fn plus (y)'))
        reject('unknown contract export', CANONICAL.replace('(contract Increment)', '(contract Typo)'))
        reject('contract has no callable export', CANONICAL.replace('(export main', '(export main Increment'))
        reject('duplicate contract', CANONICAL.replace('(fn main', '(contract plus Increment) (fn main'))
        reject('cyclic contract', CANONICAL.replace('plus Increment', 'plus plus'))
        reject('invalid contract clause', CANONICAL.replace('(ct)', '(spec (ensures true))'))
        reject('unused contract', RECORDS.replace('(contract sum Base)',
                                                   '(contract Unused Base) (contract sum Base)'))
        reject('duplicate function binder', RECORDS.replace('(a b)) (+', '(a a)) (+'))
        reject('too many pattern fields', RECORDS.replace('sum ((a b))', 'sum ((a b c))'))
        reject('expected record parameter', CANONICAL.replace('plus (x)', 'plus ((x y))'))
        reject('unknown base contract', INTERFACES, INSTANCES.replace('Library.Alias', 'Unknown'))
        reject('contract type arity', INTERFACES, INSTANCES.replace('(Apply T)', '(Apply)'))
        reject('missing instance argument', INTERFACES, INSTANCES.replace('inc inc)', 'inc)'))
        reject('extern body differs', ADAPTER.replace('(fn adapter (x) (extern transform)',
                                                      '(fn adapter (x) (extern typo)'))
        reject('extern calls require Direct', ADAPTER.replace('(return 42)', '(adapter 42)'))
        reject('effects require Direct', CANONICAL.replace('(uses)', '(uses Console)'))


if __name__ == '__main__':
    test_contracts()
