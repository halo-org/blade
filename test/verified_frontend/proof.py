"""Produce/replay grammar witnesses and emit the replayed lexer table."""
from collections import defaultdict, deque
import json
from pathlib import Path
import re
import sys

GRAMMAR = Path(__file__).resolve().parents[2] / 'grammar'
sys.path.insert(0, str(GRAMMAR / 'tool'))
import predict


def require(ok, why):
    if not ok:
        raise ValueError(why)


class NFA:
    """Thompson construction for the regular fragment of blade.ebnf.

    Final labels are prioritized: exact quoted terminals, excluded full
    spellings from negative lookahead, then generic lexical classes.
    """
    def __init__(self, regex, terms):
        self.edge, self.finals = [], {}
        self.node()
        for t in terms:
            if t.startswith('"'):
                self.literal(t[1:-1], (0, t))
        for name, rx in regex.items():
            self.text = rx.pattern
            # The only assertion in this dialect excludes whole identifiers.
            exclusion = re.search(r'\(\?!([a-z$|]+)\)', self.text)
            if exclusion:
                prefix = self.text[:exclusion.start()]
                require(prefix in ('', r'\('), prefix)
                for word in exclusion[1].split('|'):
                    require(re.fullmatch('[a-z]+[$]', word), word)
                    self.literal(prefix[-1:] + word[:-1], (1, None))
                self.text = prefix + self.text[exclusion.end():]
            self.pos = 0
            stop = self.regex(0)
            require(self.pos == len(self.text), self.text)
            self.finals[stop] = (2, name)

    def node(self):
        self.edge.append(defaultdict(set))
        return len(self.edge) - 1

    def literal(self, spelling, label):
        p = 0
        for c in spelling.encode('ascii'):
            q = self.node()
            self.edge[p][c].add(q)
            p = q
        self.finals[p] = label

    def take(self, c):
        if not self.text.startswith(c, self.pos):
            return False
        self.pos += len(c)
        return True

    def char(self, inside=False):
        if self.take(r'\x'):
            self.pos += 2
            return int(self.text[self.pos-2:self.pos], 16)
        if not self.take('\\'):
            require(inside or self.text[self.pos] not in '^.*?+{}$', self.text)
        self.pos += 1
        return ord(self.text[self.pos-1])

    def regex(self, start):
        end = self.node()
        while True:
            p = start
            while self.pos < len(self.text) and self.text[self.pos] not in ')|':
                a = self.node()
                self.edge[p][None].add(a)
                if self.take('('):
                    b = self.regex(a)
                    require(self.take(')'), self.text)
                else:
                    if self.take('['):
                        chars = set()
                        while not self.take(']'):
                            c = self.char(True)
                            high = self.char(True) if not self.text.startswith('-]', self.pos) and self.take('-') else c
                            chars.update(range(c, high+1))
                    else:
                        chars = {self.char()}
                    b = self.node()
                    for c in chars:
                        self.edge[a][c].add(b)
                star = self.take('*')
                if star or self.take('+'):
                    self.edge[b][None].add(a)
                if star:
                    self.edge[a][None].add(b)
                p = b
            self.edge[p][None].add(end)
            if not self.take('|'):
                return end

    def close(self, items):
        seen = set(items)
        pending = list(seen)
        while pending:
            for q in self.edge[pending.pop()].get(None, ()):
                if q not in seen:
                    seen.add(q)
                    pending.append(q)
        return frozenset(seen)

    def output(self, items):
        labels = sorted(self.finals[i] for i in items if i in self.finals)
        if len(labels) > 1:
            require(labels[0][0] < labels[1][0], labels)
        return labels[0][1] if labels else None


def lexer(nfa):
    states = [frozenset(), nfa.close([0])]
    index = {s:i for i, s in enumerate(states)}
    table = []
    for s in states:
        edges = defaultdict(set)
        for p in s:
            for c, qs in nfa.edge[p].items():
                if c is not None:
                    edges[c].update(qs)
        row = [0]*256
        for c in sorted(edges):
            dst = nfa.close(edges[c])
            if dst not in index:
                index[dst] = len(states)
                states.append(dst)
            row[c] = index[dst]
        table.append(row)
    return [sorted(s) for s in states], table


def generate():
    g = predict.Grammar('blade.ebnf')
    states = [(), ('module',)]
    steps = {}
    for i, residual in enumerate(states):
        for j, t in enumerate(g.terms):
            target = g.advance(residual, t)
            if target is None:
                continue
            left = residual
            choices = []
            while left[0] in g.rules:
                a = left[0]
                rhs = g.prediction[a,t]
                choices.append(g.rules[a].index(list(rhs)))
                left = rhs + left[1:]
            steps[f'{i}/{j}'] = choices
            if opening(t):
                depth = 1
                for k, x in enumerate(target, 1):
                    depth += int(x.startswith('"(')) - int(x == '")"')
                    if not depth:
                        break
                targets = (target[:k], target[k:])
            else:
                targets = (target,)
            for x in targets:
                if x not in states:
                    states.append(x)
    return dict(lexer=lexer(NFA(g.lexical,g.terms)), states=states, steps=steps)


def opening(t):
    return t == 'head' or t.startswith('"(')


# No prediction algorithm used below. Residual(state) followed by the saved
# residuals from top to bottom is the unconsumed sentential form. Check each
# visibly pushdown transition by leftmost rewriting, leaving its suffix free.
def derivations(rules, terms, cert):
    source = (GRAMMAR/'tool/table.h').read_text()
    names = source.split('enum Token {')[1].split('}')[0]
    require(re.findall(r'\w+', names) == [predict.tag(t) for t in terms]+['INVALID'], 'token order')
    rows = source.split('actions[][INVALID] = {')[1].split('};')[0]
    table = json.loads('['+rows.strip().rstrip(',').replace('{','[').replace('}',']')+']')
    states, steps = cert['states'], cert['steps'].copy()
    require(2 <= len(table) == len(states) < 256, 'states')
    require(states[:2] == [[], ['module']], 'entry/accept')
    for i,row in enumerate(table):
        require(len(row) == len(terms), 'row width')
        for j,(t,action) in enumerate(zip(terms,row)):
            if not action:
                continue
            child, resume = divmod(action,256)
            require(0 <= child < len(states) and resume < len(states), 'state range')
            left = states[i]
            key = f'{i}/{j}'
            require(key in steps, 'missing derivation')
            for choice in steps.pop(key):
                require(type(choice) is int and 0 <= choice < len(rules[left[0]]), 'rule index')
                left = rules[left[0]][choice] + left[1:]
            if t == '")"':
                require(action == 1, 'close encoding')
                suffix = []
            else:
                require(bool(child) == opening(t), 'push iff opening')
                suffix = states[child] + states[resume]
            require(left == [t]+suffix, (i,t,left,suffix))
    require(not steps, 'unused witness')
    return len(table)


def replay(cert):
    rules, regex, terms, _ = predict.read(GRAMMAR/'blade.ebnf')
    terms = sorted(terms)
    nstates = derivations(rules,terms,cert)
    nfa = NFA(regex,terms)
    subsets, table = cert['lexer']
    require(all(type(x) is int and 0 <= x < len(nfa.edge) for s in subsets for x in s), 'NFA index')
    subsets = list(map(frozenset, subsets))
    require(2 <= len(subsets) == len(table) < 65536, 'DFA size')
    require(subsets[:2] == [frozenset(), nfa.close([0])], 'dead/start')
    finals = [nfa.output(s) for s in subsets]
    delimiters = b' \t\r\n()'
    for s,row,token in zip(subsets,table,finals):
        require(len(row) == 256, 'byte alphabet')
        for c,dst in enumerate(row):
            # Induction: after any byte prefix the running state represents
            # precisely the reachable NFA subset, not just an accepting path.
            expected = nfa.close(q for p in s for q in nfa.edge[p].get(c, ()))
            require(type(dst) is int and 0 <= dst < len(table) and subsets[dst] == expected,
                    'lexer transition')
            if token and c in delimiters:
                require(dst == 0, 'formatter boundary extends a token')
    require(not finals[1] and not finals[table[1][40]], 'empty atom/head')
    close = terms.index('")"')
    for j,t in enumerate(terms):
        require(opening(t) == (j < close or t == 'head'), 'formatter token class')
    # Reachability in the product of lexer state and fused-open flag.
    work = deque([(1,False),(table[1][40],True)])
    seen = set()
    while work:
        q, head = work.popleft()
        if (q,head) in seen:
            continue
        seen.add((q,head))
        if finals[q]:
            require(finals[q] != '")"' and opening(finals[q]) == head, 'wrong lexical class')
        for c,r in enumerate(table[q]):
            if r and not (q == 1 and c in delimiters):
                work.append((r,head))
    prefixes = formatting(terms, table, finals, delimiters)
    emit_header(nstates,terms,table,finals,prefixes)
    print(f'dfa_transitions_checked={len(table)*256} '
          f'leftmost_derivations={len(cert["steps"])} parser_states={nstates}',
          file=sys.stderr)


def formatting(terms, table, finals, delimiters):
    # Induction over events. Reparse starts at the same DFA state (or sees
    # a literal close), consumes the identical payload, and cannot consume
    # any of the next event: every accepting state stops on delimiters.
    # A required space already existed: the previous scanner stopped on
    # a delimiter, and neither '(' nor ')' can begin an ordinary leaf.
    close = terms.index('")"')
    prefixes = [[40 if opening(t) else 32 if word and i != close else 0
                 for i,t in enumerate(terms)] for word in (False, True)]
    for word, row in enumerate(prefixes):
        for j, prefix in enumerate(row):
            if j == close:
                require(not prefix and 41 in delimiters, 'close emitted verbatim')
                continue
            if word:
                require(prefix in delimiters, 'missing boundary')
            start = table[1][40] if opening(terms[j]) else 1
            # Simulate reading the prefix, treating space as ignored trivia.
            q = 1 if prefix == 0 or prefix == 32 else table[1][prefix]
            require(q == start and q != 0, 'changed lexical start')
            require((prefix == 40) == opening(terms[j]), 'unpaid opener')
            require(prefix != 32 or word, 'unpaid space')
            require(finals[q] is None, 'empty payload')
    return prefixes


def emit_header(nstates,terms,table,finals,prefixes):
    # Restrict emitted C to checked numeric data, no certificate text.
    f = sys.stdout
    print(f'enum {{ DFA_SIZE={len(table)}, PARSER_SIZE={nstates} }};',file=f)
    print('static const unsigned char prefix[2][INVALID] = {',file=f)
    for row in prefixes:
        print('{'+','.join(map(str,row))+'},',file=f)
    print('};',file=f)
    print('static const uint16_t delta[DFA_SIZE][256] = {',file=f)
    for row in table:
        print('{'+','.join(str(int(x)) for x in row)+'},',file=f)
    print('};',file=f)
    print('static const unsigned final[DFA_SIZE] = {',file=f)
    for x in finals:
        print(f'{terms.index(x) if x else len(terms)},',file=f)
    print('};',file=f)


if __name__ == '__main__':
    require(__debug__, 'grammar reader requires assertions')
    if sys.argv[1:] == ['emit']:
        print(json.dumps(generate(),separators=(',',':')))
    elif sys.argv[1:] == ['replay']:
        try:
            replay(json.load(sys.stdin))
        except (ValueError, KeyError, TypeError, IndexError) as exc:
            sys.exit(f'invalid witness: {exc}')
    else:
        sys.exit('usage: proof.py emit|replay')
