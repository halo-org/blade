"""Compact JSONL v1 envelopes. All byte spans are half-open, zero-based."""
import json


FIELDS = {
    'error': 'code',
    'syntax': 'code at',
    'failure': 'm code at vc in need',
    'goal': 'm code at vc in need given',
    'verified': 'm vc',
    'type': 'm type',
    'effects': 'm effects',
    'bounds': 'm bounds',
    'trust-manifest': 'm target deps trust',
    'iface': 'm target deps trust type effects bounds',
    'proof': 'm target deps proof',
}
SCHEMA = {k: frozenset(['v', *s.split()]) for k, s in FIELDS.items()}


def encode(record):
    return json.dumps(record, ensure_ascii=False, allow_nan=False,
                      separators=(',', ':'), sort_keys=True).encode() + b'\n'


def valid(kind, obj):
    if (type(obj) is not dict or obj.keys() != SCHEMA[kind]
            or type(obj['v']) is not int or obj['v'] != 1):
        return False
    for k in ('code', 'm', 'target'):
        if k in obj and (type(obj[k]) is not str or not obj[k]):
            return False
    if 'at' in obj:
        at = obj['at']
        if (type(at) not in (list, tuple) or len(at) != 2 or
                not all(type(i) is int for i in at) or not 0 <= at[0] <= at[1]):
            return False
    if kind == 'verified':
        return obj['vc'] is None
    if kind in ('failure', 'goal'):
        return (type(obj['vc']) is str and bool(obj['vc']) and type(obj['in']) is dict
                and all(k.isidentifier() and type(v) is int and 0 <= v < 256
                        for k, v in obj['in'].items())
                and all(type(obj[k]) is list and all(type(s) is str and s for s in obj[k])
                        for k in ('given', 'need') if k in obj) and bool(obj['need']))
    return True


def message(kind, **fields):
    record = dict(v=1, **fields)
    if not valid(kind, record):
        raise ValueError(kind)
    return encode(record)


def decode(kind, data):
    obj = json.loads(data)
    if not valid(kind, obj) or encode(obj) != data:
        raise ValueError(kind)
    return obj


class Reject(Exception):
    def __init__(self, code, at=None):
        self.wire = (message('syntax', code=code, at=at) if at is not None
                     else message('error', code=code))
