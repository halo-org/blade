#!/usr/bin/env python3
"""Single-module Blade protocol prototype: explicit files in, one artifact out."""
import argparse
import hashlib
from pathlib import Path
import re
import sys

from protocol import Reject, decode, message
from targets import TRUST, binary
from verify import AXIOM, EFFECTS, parse, verify


class Parser(argparse.ArgumentParser):
    def error(self, message):
        raise Reject('usage')


def parser():
    p = Parser(prog='blade', allow_abbrev=False)
    p.add_argument('source', type=Path)
    p.add_argument('--iface', action='append', default=[], type=Path)
    p.add_argument('--mode', choices=('dev', 'release'), required=True)
    p.add_argument('--target', choices=tuple(TRUST), required=True)
    what = p.add_mutually_exclusive_group(required=True)
    what.add_argument('--emit', choices=('elf', 'wasm', 'iface', 'proof', 'trust-manifest'))
    what.add_argument('--query', choices=('goal', 'type', 'effects', 'bounds'))
    return p


def digest(raw):
    return hashlib.sha256(raw).hexdigest()


def valid_iface(doc):
    def names(xs, pred):
        return (type(xs) is list and all(type(x) is str and pred(x) for x in xs)
                and xs == sorted(set(xs)))

    deps, sig, bounds = doc['deps'], doc['type'], doc['bounds']
    return (type(doc['m']) is str and doc['m'].isidentifier()
            and names(doc['trust'], AXIOM.fullmatch)
            and names(doc['effects'], EFFECTS.__contains__)
            and type(deps) is dict and all(k.isidentifier() and type(v) is str
                and re.fullmatch('[0-9a-f]{64}', v) for k, v in deps.items())
            and type(bounds) is dict and bounds.keys() == {'steps', 'u8', 'cases'}
            and all(type(n) is int and n > 0 for n in bounds.values())
            and type(sig) is dict and sig.keys() == {'args', 'ret', 'pre', 'post'}
            and sig['ret'] == 'u8' and type(sig['args']) is list
            and all(type(a) is list and len(a) == 3 and type(a[0]) is str
                    and a[0].isidentifier() and type(a[1]) is type(a[2]) is int
                    and 0 <= a[1] <= a[2] <= 255 for a in sig['args'])
            and all(type(sig[k]) is list and all(type(x) is str for x in sig[k])
                    for k in ('pre', 'post')))


def close(m, inputs, target):
    """Untrusted files are explicit. Pin dependency edges to exact canonical bytes."""
    files = {}
    for path in inputs:
        raw = path.read_bytes()
        try:
            doc = decode('iface', raw)
        except (ValueError, RecursionError):
            raise Reject('iface') from None
        if not valid_iface(doc):
            raise Reject('iface')
        name = doc['m']
        if name in files or name == m.name:
            raise Reject('duplicate')
        if doc['target'] != target:
            raise Reject('target')
        files[name] = digest(raw), doc
    trust = {m.name: sorted(m.trust), '@target': sorted(TRUST[target])}
    effects = set(m.effects)
    pending = [(name, None) for name in sorted(m.imports)]
    while pending:
        name, expected = pending.pop()
        if name not in files:
            raise Reject('missing')
        actual, doc = files[name]
        if expected and actual != expected:
            raise Reject('stale')
        if name not in trust:
            trust[name] = doc['trust']
            effects.update(doc['effects'])
            pending.extend(doc['deps'].items())
    if len(trust) != len(files) + 2:
        raise Reject('unused')
    return {name: files[name][0] for name in m.imports}, trust, sorted(effects)


def compile_one(opt):
    raw = opt.source.read_bytes()
    m = parse(raw)
    deps, trust, effects = close(m, opt.iface, opt.target)
    metadata = {'type': m.signature(), 'effects': effects, 'bounds': m.bounds()}
    if opt.query in metadata:
        return message(opt.query, m=m.name, **{opt.query: metadata[opt.query]})
    diag, given, rows = verify(m)
    if opt.query == 'goal':
        return (message('goal', **diag, given=given) if diag else
                message('verified', m=m.name, vc=None))
    if diag:
        sys.stderr.buffer.write(message('failure', **diag))
        return None
    fields = {'m': m.name, 'target': opt.target, 'deps': deps}
    if opt.emit == 'trust-manifest':
        return message(opt.emit, **fields, trust=trust)
    if opt.emit == 'iface':
        return message(opt.emit, **fields, trust=sorted(m.trust), **metadata)
    if opt.emit == 'proof':
        proof = {'source': digest(raw), 'rows': rows}
        if opt.mode == 'dev':
            proof['spans'] = [op.at for op in m.ops]
        return message(opt.emit, **fields, proof=proof)
    return binary(opt.target, opt.emit, m, rows)


def main(argv):
    try:
        data = compile_one(parser().parse_args(argv))
        if data is None:
            return 1
        sys.stdout.buffer.write(data)
        return 0
    except Reject as exc:
        sys.stderr.buffer.write(exc.wire)
    except OSError:
        sys.stderr.buffer.write(message('error', code='io'))
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
