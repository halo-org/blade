"""Compile Blade EBNF to a predictive table. No generator at C build time."""
from collections import defaultdict
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]
SIMPLE = {')': 'close', 'true': 'true', 'false': 'false'}
OPERATORS = dict(zip('+ - * / % == != < <= > >= & | ^ << >>'.split(),
                     'add sub mul div rem eq ne lt le gt ge band bor xor shl shr'.split(), strict=True))
EOF = '$'


def read(path):
    text = re.sub(r'\(\*.*?\*\)', '', path.read_text(), count=1, flags=re.S)
    pieces = re.split(r'(?m)^(\w+)\s*::=', text)
    assert not pieces[0].strip()
    rules, lexical = {}, {}
    for lhs, rhs in zip(pieces[1::2], pieces[2::2], strict=True):
        assert lhs not in rules and lhs not in lexical
        rhs = rhs.strip()
        if rhs.startswith('/'):
            assert rhs.endswith('/')
            lexical[lhs] = re.compile(rhs[1:-1])
            continue
        # The canonical files use only postfix repetition of single symbols.
        # Expand it to ordinary right-recursive BNF before computing FIRST.
        choices = [[]]
        while rhs:
            m = re.match(r'("[^"]+"|\w+|\|)([*+?]?)\s*', rhs)
            assert m, rhs
            token, quantifier = m.groups()
            rhs = rhs[m.end():]
            if token == '|':
                assert choices[-1]
                choices.append([])
                continue
            if quantifier:
                if quantifier == '+':
                    choices[-1].append(token)
                    quantifier = '*'
                more = token+quantifier
                rules[more] = [[token, more] if quantifier == '*' else [token], []]
                token = more
            choices[-1].append(token)
        rules[lhs] = choices
    terms = {x for choices in rules.values() for rhs in choices for x in rhs if x not in rules}
    assert all(x.startswith('"') or x in lexical for x in terms)
    return rules, lexical, terms, len(pieces)//2


def predict(rules, terms):
    first = {t: {t} for t in terms}
    first.update({r: set() for r in rules})
    follow = {r: set() for r in rules}
    follow['module'].add(EOF)
    nullable = set()

    def starts(seq, default):
        out = set()
        for symbol in seq:
            out |= first[symbol]
            if symbol not in nullable:
                return out
        return out | default

    while True:
        before = sum(map(len, first.values())) + sum(map(len, follow.values())) + len(nullable)
        for r, choices in rules.items():
            for rhs in choices:
                first[r] |= starts(rhs, set())
                if all(x in nullable for x in rhs):
                    nullable.add(r)
                for i, x in enumerate(rhs):
                    if x in rules:
                        follow[x] |= starts(rhs[i+1:], follow[r])
        if before == sum(map(len, first.values())) + sum(map(len, follow.values())) + len(nullable):
            break
    table = {}
    for r, choices in rules.items():
        assert first[r] and follow[r], r
        for rhs in choices:
            for token in starts(rhs, follow[r]):
                assert (r, token) not in table, f'LL(1) conflict: {r} on {token}'
                table[r, token] = tuple(rhs)
    return table


class Grammar:
    def __init__(self, filename):
        self.rules, self.lexical, terms, self.count = read(ROOT/'grammar'/filename)
        self.prediction = predict(self.rules, terms)
        self.terms = sorted(terms)
        self.literal = {t[1:-1]: t for t in self.terms if t.startswith('"')}

    def advance(self, pending, token):
        while pending and pending[0] in self.rules:
            rhs = self.prediction.get((pending[0], token))
            if rhs is None:
                return None
            pending = rhs + pending[1:]
        if pending and pending[0] == token:
            return pending[1:]
        return None

    def accepts(self, tokens):
        pending = ('module',)
        for text in tokens:
            t = self.literal.get(text)
            if t is None:
                matches = [n for n, regex in self.lexical.items() if regex.fullmatch(text)]
                if len(matches) != 1:
                    return False
                t = matches[0]
            pending = self.advance(pending, t)
            if pending is None:
                return False
        return not pending

    def machine(self):
        # A fused head begins a visibly nested list. Pre-expand predictions
        # to one action per token: (resume state, child state). Returning
        # from ')' restores the saved sibling continuation without backtracking.
        states = [(), ('module',)]
        rows = []

        def index(seq):
            if seq not in states:
                states.append(seq)
            return states.index(seq)

        for state in states:
            row = []
            for t in self.terms:
                seq = self.advance(state, t)
                if seq is None:
                    action = 0
                elif t == '\")\"':
                    assert not seq, (state,seq)
                    action = 1
                elif t.startswith('"(') or t == 'head':
                    depth = 1
                    for pos, part in enumerate(seq, 1):
                        depth += int(part.startswith('"(')) - int(part == '")"')
                        if depth == 0:
                            break
                    assert not depth, (state,t,seq)
                    action = index(seq[:pos])*256 + index(seq[pos:])
                else:
                    action = index(seq)
                    assert action
                row.append(action)
            rows.append(row)
        assert len(rows) < 256
        return rows


def tag(t):
    if not t.startswith('"'):
        return t.upper()
    name = t[1:-1]
    if name in SIMPLE:
        return SIMPLE[name].upper()
    assert name.startswith('(')
    return OPERATORS.get(name[1:],name[1:]).upper().replace('!', '').replace('-', '_')


def header(g):
    rows = g.machine()
    tags = [tag(t) for t in g.terms]
    assert len(tags)==len(set(tags))
    out = ['/* Generated by predict.py from grammar/blade.ebnf. */', 'enum Token {']
    out.extend('    '+', '.join(tags[i:i+8])+',' for i in range(0,len(tags),8))
    out.extend(['    INVALID','};','', 'static const uint16_t actions[][INVALID] = {'])
    for row in rows:
        out.append('    {'+','.join(map(str,row))+'},')
    out.extend(['};', '', 'static inline unsigned keyword(const char *s, unsigned n) {',
                '    switch (n*256u + (unsigned char)s[0]) {'])
    keys = defaultdict(list)
    for t in g.terms:
        if t.startswith('"('):
            s = t[2:-1]
            keys[len(s)*256 + ord(s[0])].append((s,tag(t)))
    for key, group in sorted(keys.items()):
        out.append(f'    case {key}:')
        for s, token in group:
            cond = f'if (!memcmp(s, "{s}", {len(s)})) ' if len(s)>1 else ''
            out.append(f'        {cond}return {token};')
        if len(group[0][0])>1:
            out.append('        break;')
    out.extend(['    }', '    return HEAD;', '}', ''])
    # Include length so even embedded NULs cannot alias a shorter word.
    # Find an injective index; the parser still checks all 64 key bits.
    short = {}
    for t in g.terms:
        if t.startswith('"(') and len(t[2:-1]) <= 7:
            s = t[2:-1].encode('ascii')
            key = int.from_bytes(s, 'little') << (64 - 8*len(s)) | len(s)
            short[key] = tag(t)
    magic = 0x9adfe9816ab19e15
    for _ in range(100000):
        slots = {key*magic >> 56 & 255: key for key in short}
        if len(slots) == len(short):
            break
        magic = (magic*6364136223846793005 + 2) & ((1 << 64)-1)
    else:
        raise ValueError('short head hash exhausted')
    out.append('static const struct { uint64_t key; unsigned token; } fast_keys[256] = {')
    for slot, key in slots.items():
        out.append(f'    [{slot}] = {{UINT64_C(0x{key:016x}), {short[key]}}},')
    out.extend(['};', f'#define S1_HEAD_MAGIC UINT64_C(0x{magic:x})', ''])
    return '\n'.join(out)


if __name__=='__main__':
    Path(__file__).with_name('table.h').write_text(header(Grammar('blade.ebnf')))
