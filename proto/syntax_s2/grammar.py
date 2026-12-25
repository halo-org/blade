"""Check the EBNF's predict sets, then emit C recursive descent from those same sets."""
from pathlib import Path
import re
import sys


class Grammar:
    def __init__(self, source):
        self.rules = {}
        self.repeated = set()
        self.literals = {}
        self.tokens = iter(re.findall(r'"[^"\s]+"|[a-zA-Z_]+|\S', source) + [''])
        self.advance()
        self.root = self.look
        while self.look:
            name = self.advance()
            if not name.islower() or name in self.rules:
                raise ValueError(f'invalid rule: {name}')
            self.advance('=')
            self.rules[name] = self.rhs()
            self.advance(';')
        self.names = [n for n in self.rules if n.islower()]
        self.terms = ['END', 'IDENT', 'NAT', *self.literals]
        self.predict()

    def advance(self, expected=None):
        tok = getattr(self, 'look', None)
        if expected and expected != tok:
            raise ValueError(f'expected {expected}, got {tok}')
        self.look = next(self.tokens)
        return tok

    def rhs(self):
        alts = [[]]
        while self.look not in (';', ']', ')', '}', ''):
            x = self.advance()
            if x == '|':
                alts.append([])
                continue
            if x in '([{':
                parts = self.rhs()
                self.advance(dict(zip('([{', ')]}'))[x])
                name = str(len(self.rules))
                if x == '{':
                    self.repeated.add(name)
                    for part in parts:
                        part.append(name)
                if x != '(':
                    parts.append([])
                self.rules[name] = parts
                x = name
            elif x.startswith('"'):
                tag = 'K_' + x[1:-1] if x[1].isalpha() else f'T{len(self.literals)}'
                self.literals.setdefault(x, tag)
            alts[-1].append(x)
        return alts

    def predict(self):
        first = {x: {x} for x in self.terms}
        first.update((x, set()) for x in self.rules)
        follow = {x: set() for x in self.rules}
        follow[self.root].add('END')
        nullable = set()

        def seq(xs, tail):
            result = set()
            for x in xs:
                result.update(first[x])
                if x not in nullable:
                    return result
            return result | tail

        size = -1
        while True:
            n = len(nullable) + sum(map(len, first.values())) + sum(map(len, follow.values()))
            if size == n:
                break
            size = n
            for lhs, alts in self.rules.items():
                for rhs in alts:
                    if nullable.issuperset(rhs):
                        nullable.add(lhs)
                    first[lhs].update(seq(rhs, set()))
                    for i, x in enumerate(rhs):
                        if x in follow:
                            follow[x].update(seq(rhs[i+1:], follow[lhs]))

        self.predicts = {}
        self.conflicts = []
        for lhs, alts in self.rules.items():
            used = set()
            self.predicts[lhs] = []
            for rhs in alts:
                look = seq(rhs, follow[lhs])
                if not look:
                    raise ValueError(f'dead alternative at {lhs}: {rhs}')
                if used & look:
                    self.conflicts.append((lhs, sorted(used & look)))
                self.predicts[lhs].append(look)
                used.update(look)
        if self.conflicts:
            raise ValueError(f'LL(1) conflicts: {self.conflicts}')

    def tag(self, x):
        return self.literals.get(x, x)

    def emit(self, directory):
        tags = list(map(self.tag, self.terms[1:])) + ['N_'+x for x in self.names]
        (directory / 'tags.h').write_text('enum Tag { END, ' + ', '.join(tags) + ' };\n')
        (directory / 'names.inc').write_text(''.join(f'[N_{x}] = "{x}",\n' for x in self.names))
        out = []
        put = out.append
        put('static int keyword(const char *s, size_t n) { switch (n) {')
        for n in sorted({len(x)-2 for x in self.literals if x[1].isalpha()}):
            put(f'case {n}:')
            for x, t in self.literals.items():
                if x[1].isalpha() and len(x)-2 == n:
                    put(f'if (!memcmp(s, {x}, {n})) return {t};')
            put('break;')
        put('} return IDENT; }')
        put('static int symbol(Parser *p, unsigned char c) { switch(c) {')
        for c in sorted({x[1] for x in self.literals if not x[1].isalpha()}):
            put(f"case '{c}':")
            for x, t in self.literals.items():
                if x[1] == c and len(x) > 3:
                    if len(x) != 4:
                        raise ValueError(x)
                    put(f"if (p->next < p->end && *p->next == '{x[2]}') {{ ++p->next; return {t}; }}")
            put('return ' + self.tag(f'"{c}"') + ';' if f'"{c}"' in self.literals else 'break;')
        put('} fail(p); }')
        for x in self.names:
            put(f'static void parse_{x}(Parser *p);')

        def emit_seq(xs):
            for x in xs:
                if x in self.terms:
                    put(f'take(p, {self.tag(x)});')
                elif x.isdigit():
                    dispatch(x)
                else:
                    put(f'parse_{x}(p);')

        def dispatch(lhs):
            if len(self.rules[lhs]) == 1:
                emit_seq(self.rules[lhs][0])
                return
            repeat = lhs in self.repeated
            if repeat:
                put('for (;;) {')
            put('switch (p->tag) {')
            for look, rhs in zip(self.predicts[lhs], self.rules[lhs]):
                put(' '.join('case '+self.tag(t)+':' for t in sorted(look)))
                emit_seq(rhs[:-1] if repeat else rhs)
                put('continue;' if repeat and rhs else 'break;')
            put('default: fail(p); }')
            if repeat:
                put('break; }')

        for x in self.names:
            put(f'static void parse_{x}(Parser *p) {{')
            put(f'size_t root = enter(p, N_{x});')
            dispatch(x)
            put('leave(p, root); }')
        (directory / 'predict.inc').write_text('\n'.join(out) + '\n')


if __name__ == '__main__':
    grammar = Grammar(Path('blade.ebnf').read_text())
    if len(sys.argv) > 1:
        grammar.emit(Path(sys.argv[1]))
    print('grammar_productions', len(grammar.names), 'expanded_alternatives',
          sum(map(len, grammar.rules.values())), 'll1_conflicts', len(grammar.conflicts))
