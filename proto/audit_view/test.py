import re
import subprocess
import tempfile
import sys
from pathlib import Path

from audit import Audit, slots, text
from simulate import exercise

ROOT = Path(__file__).resolve().parent
FILES = sorted((ROOT/'sample').glob('*.blade'))
SOURCES = [p.read_text() for p in FILES]
AXIOMS = {'crypto.fixed':'isa', 'main.tag':'ffi', 'sys.ordering':'hardware',
          'sys.status':'mmio', 'sys.read':'syscall'}
EXPORTS = {'arena.Pool','arena.reserve','crypto.verify','main.accept',
           'parser.payload-size','sys.receive'}


def fixture(spec='(> result x)', body='(return (+ x 1))', proof='(show (>= x 0))',
            extra='', uses=''):
    return f'''(module T (export f) (import) {extra}
        (fn f (params (x u32)) u32 {uses} (bounds (stack 8) (heap 0) (steps 4))
          (spec (ensures {spec})) (proof {proof}) (body {body})))'''


def rejects(*sources):
    try:
        Audit(sources).project()
    except ValueError:
        return
    raise AssertionError('accepted invalid audit source')


def suspicion_tests():
    bad = [
        ('constant-spec', fixture('true')),
        ('reflexive-spec', fixture('(== result result)')),
        ('excluded-middle', fixture('(or x (not x))')),
        ('vacuous-implication', fixture('(=> false (> result x))')),
        ('mirrored-body', fixture('(== result (+ x 1))')),
        ('mirrored-body', fixture('(== (+ (* x 2) 1) result)',
                                  '(let tmp (* x 2)) (return (+ tmp 1))')),
    ]
    for reason,source in bad:
        _, flags = Audit([source]).project()
        assert flags == [('T.f',reason)]
    for proof in ('(assume true)', '(step (admit))', '(axiom hidden ffi "unchecked")'):
        _, flags = Audit([fixture(proof=proof)]).project()
        assert flags == [('T.f','unverified-assumption')]
    ax = '(axiom trusted ffi "Device (contract) applies")'
    view, flags = Audit([fixture(extra=ax,proof='(by trusted)')]).project()
    assert 'ffi T.trusted "Device (contract) applies"' in view
    assert flags == [('T.f','undeclared-trust:T.trusted')]
    _, flags = Audit([fixture(body='(return (device-mac x))')]).project()
    assert flags == [('T.f','untracked-primitive:device-mac')]
    view, flags = Audit([fixture(extra=ax, uses='(uses (trust trusted))',
                                 proof='(by trusted)')]).project()
    assert not flags and 'ffi T.trusted' in view
    rejects(fixture(proof='(by absent)'))
    rejects(fixture(body='(return (call missing x))'))
    rejects(fixture(spec='(proof (show false))'))
    rejects(fixture(extra='(type X (proof (show false)))'))
    rejects(fixture(body='(return (T.missing x))'))
    rejects(fixture(extra='(axiom wrong ffi "A" (depends typo))'))
    rejects(fixture()[:-1]); rejects(fixture()+')'); rejects(fixture()+' ; hidden')
    rejects(fixture(), fixture())
    # A proof-only dependency through a private, recursive helper. The
    # unreachable axiom must not enter the manifest, nor may proof text leak.
    extra = '''(axiom base hardware "base rule") (axiom opt ffi "unused")
        (fn hidden (params (x u32)) u32 (uses (trust base))
          (bounds (stack 8) (heap 0) (steps 64)) (proof (by base))
          (body (when (== x 0) (body (return 1))) (return (call hidden (- x 1)))))'''
    view, flags = Audit([fixture(extra=extra, proof='(by hidden)')]).project()
    assert not flags and 'hardware T.base' in view and 'hidden' not in view and 'unused' not in view
    caller = '''(module A (export go) (import T)
      (fn go (params (x u32)) u32 (bounds (stack 8) (heap 0) (steps 16))
        (spec (ensures (> result x))) (body (return (call T.hidden x)))))'''
    rejects(fixture(extra=extra),caller)
    _, flags = Audit([fixture('(== result (call hidden x))', extra=extra)]).project()
    assert flags == [('T.f','private-interface')]
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)/'bad.blade'
        path.write_text(fixture(proof='(step (assume true))'))
        run = subprocess.run([sys.executable,ROOT/'audit.py',path],text=True,capture_output=True)
        assert run.returncode == 1 and not run.stdout and 'unverified-assumption' in run.stderr
    return len(bad)


def main():
    if not __debug__:
        raise RuntimeError('tests need assertions enabled')
    audit = Audit(SOURCES)
    view, flags = audit.project(['main'])
    assert not flags and len(FILES) == 5
    assert Audit(reversed(SOURCES)).project() == (view,[])
    assert audit.project(['crypto'])[0].split('trust:')[1].count('"') == 2
    assert 'via sys.ordering' in view
    captured = set()
    clauses = 0
    for key,d in audit.defs.items():
        m, name = key.split('.')
        if d[0] == 'axiom':
            if f'  {AXIOMS[key]} {key} {d[3]}' in view:
                captured.add(key)
        elif key not in EXPORTS:
            assert name not in re.findall(r"[A-Za-z0-9_-]+", view), key
        elif d[0] == 'fn':
            assert f'fn {key}(' in view
            interface = view.split('fn '+key+'(',1)[1].split('\nfn ',1)[0]
            p = slots(d[4:])
            for n,t in d[2][1:]:
                assert f'{n}:{text(t)}' in interface
            assert '-> '+text(d[3]) in interface
            for bound,n in p['bounds']:
                assert f'{bound}={n}' in interface
            for item in p.get('uses',()):
                assert text(item) in interface
            for cond in p['spec']:
                assert text(cond) in interface
                clauses += len(cond)-1
        else:
            assert text((d[0],key,*d[2:])) in view
    assert captured == AXIOMS.keys()
    assert {m+'.'+name for m in audit.exports for name in audit.exports[m]} == EXPORTS
    assert 'meta ct true' in view and '(proof' not in view and '(body' not in view
    assert not any(s in view for s in ('(return ', '(show ', '(let ', '(call ', '(invariant '))
    assert view == subprocess.check_output([sys.executable,ROOT/'audit.py','--root','main',*FILES],text=True)
    flagged = suspicion_tests()
    scenarios = exercise(audit)
    before, after = sum(p.stat().st_size for p in FILES), len(view.encode())
    assert after*100 < before*15
    print(f'extractor_loc={len((ROOT/"audit.py").read_text().splitlines())}')
    print(f'audit_compression_ratio={after/before:.8f} ({after}/{before} bytes)')
    print(f'axioms_tracked_pct={100*len(captured)/len(AXIOMS):g} ({len(captured)}/{len(AXIOMS)})')
    print(f'tautology_flags_caught={flagged} contract_predicates={clauses} scenarios={scenarios}')


if __name__ == '__main__':
    main()
