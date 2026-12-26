"""Check LL(1) conflicts and the self-hosted parser tables against the EBNF."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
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
        # Append heads without renumbering existing Core tokens.
        extra = ['"(inv"', '"(cond"', '"(on"', '"(match"', '"(case"', '"(generic"', '"(needs"', '"(instance"', '"(pure"', '"(effect"', '"(op"', '"(handle"', '"(with"', '"(state"', '"(escape"']
        self.terms = sorted(terms.difference(extra)) + extra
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


def check_tables(programs):
    grammar=Grammar('blade.ebnf')
    constants={d[1]:d[3][1:-1] for module in programs for d in module[4:] if d[0]=='const' and d[3].startswith('"')}
    # Keyword rows 65 and up skip close, literals and general identifiers.
    heads = [x[2:-1] for x in grammar.terms[:65]] + [x[2:-1] for x in grammar.terms[72:]]
    assert heads[:65] == sorted(heads[:65]) and heads[65] == "inv" and all(len(h) < 10 for h in heads)
    assert constants['Heads'] == ''.join(h.ljust(10) for h in heads)
    slots = ['~']*256
    for i, word in enumerate(heads):
        second = word[1] if len(word) > 1 else word[0]
        h = (91*len(word)+((79*ord(word[0])) ^ (41*ord(second)) ^ ord(word[-1]))) & 255
        assert slots[h] == '~'
        slots[h] = chr(40+i)
    assert constants['Slots'] == ''.join(slots).replace(chr(92), chr(92)*2)
    lex, = [m for m in programs if m[1] == 'Lex']
    for decl in lex[4:]:
        if decl[0]=='const' and decl[1].startswith('Tok'):
            assert decl[1]=='Tok'+tag(grammar.terms[int(decl[3])]).title()
    # Sparse triples: column equivalence class, child, resume state.
    rows=grammar.machine()
    parser, = [m for m in programs if m[1] == 'Parse']
    prediction, = [d for d in parser[4:] if d[:2] == ('meta', 'prediction')]
    assert prediction[2:] == ('"blade.ebnf"', str(len(rows)), str(len(grammar.terms)))
    columns=list(zip(*rows))
    unique=list(dict.fromkeys(columns))
    labels=bytes(unique.index(col) for col in columns)
    edges=bytearray()
    offsets=bytearray(2)
    for row in zip(*unique):
        for i,action in enumerate(row):
            if action:
                edges.extend((i,action>>8,action&255))
        offsets.extend((len(edges)//3).to_bytes(2,'big'))
    for key,data in [('Column',labels),('Row',offsets),('Edges',edges)]:
        assert data.hex()==constants[key],key
    return b''.join(action.to_bytes(2,'little') for row in rows for action in row)
