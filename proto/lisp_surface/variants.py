#!/usr/bin/env python3
"""Materialize standalone dialects: python3 variants.py plain+pairs OUT_DIR."""

import itertools
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
FEATURES = ('plain', 'pairs', 'bytes', 'dict')
VARIANTS = ['+'.join(flags) or 'core' for n in range(len(FEATURES) + 1)
            for flags in itertools.combinations(FEATURES, n)] + ['vector-ast']


def section(source, start, stop, new=''):
    i = source.index(start)
    return source[:i] + new + source[source.index(stop, i):]


def build(variant, dest):
    if variant not in VARIANTS:
        raise ValueError('expected one of: ' + ', '.join(VARIANTS))
    spec = (ROOT / 'lisp0.py').read_text()
    boot = (ROOT / 'boot.lisp').read_text()
    flags = variant.split('+')
    if 'plain' in flags:
        # Drop quote, null? and the eq? alias. Emit explicit byte calls.
        spec = section(spec, 'def quote(', 'def at(')
        spec = section(spec, "        'eq?':", "        'cons':")
        spec = section(spec, "            elif head == 'quote':", '            else:')
        boot = section(boot, '(define emit ', '(define u16 ')
        while '(emit (quote (' in boot:
            before, rest = boot.split('(emit (quote (', 1)
            args, after = rest.split(')))', 1)
            calls = ' '.join('(byte ' + b + ')' for b in args.split())
            boot = before + '(begin ' + calls + ')' + after
    if 'pairs' in flags:
        # Use mutable pairs for cells instead of three vector primitives.
        spec = spec.replace('return a, b', 'return [a, b]').replace(', tuple)', ', list)')
        spec = section(spec, "        'vector':", "        'make-bytes':",
                       "        'set-car!': lambda p, x: put(p, 0, x, list),\n")
        boot = section(boot, '(define cell ', '(define push ', '''(define cell (lambda (v) (cons v #f)))
(define get car)
(define set set-car!)
''')
    if 'bytes' in flags:
        # Extend bytevectors with structural equality and slicing.
        spec = spec.replace("        'length':", """        'same': op.eq,
        'slice': lambda data, lo, hi: data[lo:hi],
        'length':""")
        boot = section(boot, '; Byte strings.', '; Association lists.')
    if 'dict' in flags:
        # Native dictionary with value semantics instead of Lisp alists.
        spec = spec.replace("        'print':", """        'find': lambda key, env: (env or {}).get(bytes(key), False),
        'bind': lambda key, value, env: (env or {}) | {bytes(key): value},
        'print':""")
        boot = section(boot, '; Association lists.', '(define insert ')
    if variant == 'vector-ast':
        boot = section(boot, '(define node ', '; ASCII lexer.', '''(define node (lambda (tag a b)
  ((lambda (v) (begin (vector-set! v 0 tag) (vector-set! v 1 a) (vector-set! v 2 b) v))
   (vector 3))))
(define tag (lambda (n) (vector-ref n 0)))
(define lhs (lambda (n) (vector-ref n 1)))
(define rhs (lambda (n) (vector-ref n 2)))

''')
    dest.mkdir(parents=True, exist_ok=True)
    (dest / 'lisp0.py').write_text(spec)
    (dest / 'boot.lisp').write_text(boot)
    return spec, boot


if __name__ == '__main__':
    build(sys.argv[1], Path(sys.argv[2]))
