"""Executable semantics for the five fixtures, independent of the projection.
Check requires, entry proof obligations, loop invariants and ensures dynamically.
This tests the input data; it does not claim universal verification.
"""
from collections import Counter
from copy import deepcopy
import hmac
import operator

from audit import slots


def tag(data):
    return hmac.digest(b'audit fixture', data, 'sha256')


def valid(data):
    return (len(data) > 40 and data[:3] == b'BL\x01' and data[3] < 4
            and int.from_bytes(data[4:6], 'little') == len(data)-40
            and int.from_bytes(data[6:8], 'little') == sum(data[8:-32]) % 65536)


def authentic(data):
    return hmac.compare_digest(tag(data[:-32]), data[-32:])


def changed(old, new, i, data):
    return (len(data) > 0 and i == (old['used']+7)//8*8
            and i+len(data) == new['used'] <= len(old['bytes'])
            and new['bytes'] == old['bytes'][:i]+data+old['bytes'][new['used']:])


def copied(old, new, scratch, i):
    n = int.from_bytes(scratch[4:6], 'little')
    packet = scratch[:40+n]
    return valid(packet) and authentic(packet) and changed(old,new,i,packet[8:-32])


def window(data, start, n):
    assert 0 <= start <= start+n <= len(data)
    return data[start:start+n]


OPS = {
    '+':operator.add, '-':operator.sub, '*':operator.mul, '%':operator.mod,
    '^':operator.xor, '|':operator.or_, '&':operator.and_, '>>':operator.rshift,
    '<<':operator.lshift, '==':operator.eq, '!=':operator.ne, 'not':operator.not_,
    '<':operator.lt, '<=':operator.le, '>':operator.gt, '>=':operator.ge,
    'len':len, 'sum':sum, 'at':lambda b,i: window(b,i,1)[0], 'window':window,
    'device-mac':tag, 'authenticated':authentic, 'valid-frame':valid,
    'disjoint':lambda p,b: p['bytes'] is not b,
    'pool-ok':lambda p: 8 <= p['used'] <= len(p['bytes']) <= 65536,
    'zeroed':lambda b,i,j: not any(window(b,i,j-i)),
    'unchanged-from':lambda a,b,i: a[i:] == b[i:],
    'fresh-zeroed':lambda a,b,i,n,k: i % k == 0 and changed(a,b,i,bytes(n)),
    'authenticated-copy':copied
}


class Machine:
    def __init__(self, definitions):
        self.defs = definitions
        self.hits = Counter()
        self.events = []
        self.packet = b''
        self.ready = True

    def call(self, key, *args):
        self.hits[key] += 1
        d = self.defs[key]
        parts = slots(d[4:])
        env = {name:x for (name,_),x in zip(d[2][1:],args,strict=True)}
        old = deepcopy(env)

        def ev(t):
            if isinstance(t,str):
                if t in env:
                    return env[t]
                if t in ('true','false'):
                    return t == 'true'
                return int(t,0)
            op, *xs = t
            if op == 'call':
                target = xs[0] if '.' in xs[0] else key.split('.')[0]+'.'+xs[0]
                return self.call(target, *map(ev,xs[1:]))
            if op == 'field':
                return ev(xs[0])[xs[1]]
            if op == 'old':
                return old[xs[0]]
            if op == 'and':
                return all(map(ev,xs))
            if op == 'or':
                return any(map(ev,xs))
            if op == '=>':
                return not ev(xs[0]) or ev(xs[1])
            if op == 'mmio-load':
                assert ev(xs[0]) == 8
                return int(self.ready)
            if op == 'linux-read':
                fd, buf, count = map(ev,xs)
                assert fd == 0 and count <= len(buf)
                if self.events:
                    return self.events.pop(0)
                data = self.packet[:count]
                buf[:len(data)] = data
                return len(data)
            return OPS[op](*map(ev,xs))

        def execute(stmts):
            for op,*xs in stmts:
                if op in ('let','var','set'):
                    env[xs[0]] = ev(xs[1])
                elif op == 'put':
                    buf, i, x = map(ev,xs)
                    assert 0 <= i < len(buf) and 0 <= x <= 255
                    buf[i] = x
                elif op == 'set-field':
                    ev(xs[0])[xs[1]] = ev(xs[2])
                elif op == 'when':
                    if ev(xs[0]):
                        result = execute(xs[1][1:])
                        if result is not None:
                            return result
                elif op == 'for':
                    name, lo, hi, inv, body = xs
                    end = ev(hi)
                    for i in range(ev(lo),end+1):
                        env[name] = i
                        assert inv[0] == 'invariant' and ev(inv[1]), (key,i)
                        if i != end:
                            result = execute(body[1:])
                            if result is not None:
                                return result
                elif op == 'return':
                    return ev(xs[0])
                else:
                    raise AssertionError(op)

        spec = slots(parts['spec'])
        assert all(map(ev,spec.get('requires', ()))), key
        for step in parts['proof']:
            assert step[0] == 'show' and ev(step[1]), key
        env['result'] = execute(parts['body'])
        assert env['result'] is not None and all(map(ev,spec['ensures'])), key
        return env['result']


def exercise(audit):
    vm = Machine(audit.defs)

    def attempt(packet, *, accept=False, available=1024, ready=True, errors=()):
        p = {'used':9,'bytes':bytearray([0xa5])*available}
        vm.packet, vm.ready, vm.events = packet, ready, list(errors)
        result = vm.call('main.accept',p,bytearray(1024))
        assert result == (16 if accept else 0)

    for n in (1,2,7,31,32,255,511,984):
        payload = bytes((i*7+13) % 256 for i in range(n))
        prefix = b'BL\x01\x03' + n.to_bytes(2,'little') + (sum(payload)%65536).to_bytes(2,'little')
        packet = prefix+payload+tag(prefix+payload)
        attempt(packet,accept=True,errors=(-4,-4,-4))
        attempt(packet,available=16)
        attempt(packet,ready=False)
        attempt(packet,errors=(-9,))
        attempt(packet,errors=(-4,)*4)
        attempt(packet[:40])
        for i in (0,1,2,3,4,6,8,*range(len(packet)-32,len(packet))):
            corrupt = bytearray(packet)
            corrupt[i] ^= 0x80
            attempt(corrupt)
    assert vm.hits['crypto.lane'] == 8*vm.hits['crypto.verify']
    assert set(vm.hits) == {key for key,d in audit.defs.items() if d[0] == 'fn'}
    return vm.hits['main.accept']
