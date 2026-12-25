from collections import defaultdict
from pathlib import Path
import re
import struct
import sys


def lower(text, lexical=False):
    # Lower EBNF choices to named BNF rules. Helpers keep nested choices
    # factored rather than distributing them over their enclosing rule.
    tokens = iter(re.findall(r'"[^"\s]+"|\?[^?]+\?|[A-Za-z]+|\S', text) + ['EOF'])
    token = next(tokens)
    rules = {}
    terminals = ['$']

    def take(expected):
        nonlocal token
        if token != expected:
            raise ValueError(f'expected {expected}, found {token}')
        token = next(tokens)

    def choice(name, stop):
        rules[name] = [[]]
        while token != stop:
            word = token
            if word == '|':
                rules[name].append([])
            elif word in ('(', '[', '{'):
                helper = f'_{len(rules)}'
                rules[name][-1].append(helper)
                take(word)
                choice(helper, dict(zip('([{', ')]}'))[word])
                if word == '{':
                    for seq in rules[helper]:
                        seq.append(helper)
                if word != '(':
                    rules[helper].append([])
                continue
            elif word.startswith('?') and lexical:
                helper = f'_{len(rules)}'
                rules[name][-1].append(helper)
                rules[helper] = [[f'"{chr(c)}"'] for c in range(128)
                                 if re.fullmatch(word[1:-1], chr(c))]
            elif word.startswith('"') or (word.isupper() and not lexical and word != 'EOF'):
                if not word.startswith('"'):
                    word = f'"{word}"'
                term = word[1:-1]
                if term not in terminals:
                    terminals.append(term)
                rules[name][-1].append(word)
            elif word.isalpha() and word != 'EOF':
                rules[name][-1].append(word)
            else:
                raise ValueError(f'unexpected {word}')
            take(token)
        take(stop)

    while token != 'EOF':
        name = token
        if not name.isalpha() or name in rules:
            raise ValueError(f'invalid rule {name}')
        take(name)
        take('=')
        choice(name, ';')
    return rules, terminals


def check(rules):
    first = {k: set() for k in rules}
    follow = {k: set() for k in rules}
    follow[next(iter(rules))].add('"$"')
    empty = set()

    def predict(seq, fallback):
        heads = set()
        for x in seq:
            heads.update({x} if x.startswith('"') else first[x])
            if x not in empty:
                return heads
        return heads | fallback

    while True:
        before = sum(map(len, first.values())) + len(empty)
        for k, alts in rules.items():
            for seq in alts:
                first[k].update(predict(seq, set()))
                if all(x in empty for x in seq):
                    empty.add(k)
        if before == sum(map(len, first.values())) + len(empty):
            break
    while True:
        before = sum(map(len, follow.values()))
        for k, alts in rules.items():
            for seq in alts:
                for i, x in enumerate(seq):
                    if x in rules:
                        follow[x].update(predict(seq[i+1:], follow[k]))
        if before == sum(map(len, follow.values())):
            break
    table = defaultdict(list)
    for k, alts in rules.items():
        if not follow[k] or not (first[k] or k in empty):
            raise ValueError(f'unusable rule {k}')
        for i, seq in enumerate(alts):
            for term in predict(seq, follow[k]):
                table[k, term].append(i)
    collisions = {pair: alts for pair, alts in table.items() if len(alts) > 1}
    if collisions:
        raise ValueError(f'LL(1) conflicts: {collisions}')
    return table


def grammar(text):
    start = re.search(r'(?m)^ID\s*=', text).start()
    rules, terms = lower(text[:start])
    lexical, _ = lower('token = ID | NUM | WS ; ' + text[start:], lexical=True)
    return rules, terms, lexical


def lexer(terminals, lexical):
    # Determinize the regular token productions alongside the fixed literals.
    # Each state holds possible token labels and unconsumed symbol sequences.
    initial = [(k, (k,)) for k in ('ID', 'NUM', 'WS')]
    initial.extend((k, tuple(f'"{c}"' for c in k)) for k in terminals[1:] if k not in lexical)
    states = [frozenset(), frozenset(initial)]
    ids = {s: i for i, s in enumerate(states)}
    edge, accept = bytearray(), bytearray()
    for state in states:
        todo, seen, final = list(state), set(state), set()
        move = defaultdict(set)
        while todo:
            label, seq = todo.pop()
            if not seq:
                final.add(label)
            elif seq[0] in lexical:
                for alt in lexical[seq[0]]:
                    item = label, tuple(alt) + seq[1:]
                    if item not in seen:
                        todo.append(item)
                        seen.add(item)
            else:
                move[ord(seq[0][1])].add((label, seq[1:]))
        if len(final) > 1:
            final.discard('ID')  # exact keyword wins over an identifier
        if len(final) > 1:
            raise ValueError(f'ambiguous token: {final}')
        if 'NUM' in final:
            for code in range(128):
                if (chr(code).isalnum() or code == 95) and code not in move:
                    move[code].add(('bad', ()))
        label = next(iter(final), 'bad')
        accept.append({'bad': 255, 'WS': 254}[label] if label not in terminals
                      else terminals.index(label))
        for code in range(128):
            dest = frozenset(move[code])
            if dest not in ids:
                ids[dest] = len(states)
                states.append(dest)
            edge.append(ids[dest])
    accept[0] = len(terminals)
    return edge, accept


def generate(text, out):
    rules, terminals, lexical = grammar(text)
    check(lexical)
    table = check(rules)
    n = len(terminals)
    symbols = ['"' + t + '"' for t in terminals] + list(rules)
    if len(symbols) > 254:
        raise ValueError('symbols exceed byte table')
    jumps = bytearray(len(rules)*n)
    width = max(len(seq) for alts in rules.values() for seq in alts) + 1
    rhs = bytearray(width)
    for r, (k, alts) in enumerate(rules.items()):
        for i, seq in enumerate(alts):
            for j, look in enumerate(symbols[:n]):
                if table.get((k, look)) == [i]:
                    jumps[r*n + j] = len(rhs)//width
            rhs.append(len(seq))
            rhs.extend(symbols.index(x) for x in reversed(seq))
            rhs.extend(bytes(width-1-len(seq)))
    edge, accept = lexer(terminals, lexical)
    data = dict(edge=edge, accept=accept, jumps=jumps, rhs=rhs)
    out.mkdir(parents=True, exist_ok=True)
    packed = bytearray(2*len(data)) + bytes([width])
    with (out/'grammar.h').open('w') as f:
        print(f'enum {{ START = {n}, WIDTH = {width} }};', file=f)
        for i, word in enumerate(terminals):
            if word.isalpha():
                print(f'enum {{ T_{word} = {i} }};', file=f)
        for i, rule in enumerate(rules, n):
            if not rule.startswith('_'):
                print(f'enum {{ N_{rule} = {i} }};', file=f)
        blanks = [c for c in range(128) if edge[128+c] and accept[edge[128+c]] == 254]
        print('static const unsigned char blank[256] = {', file=f)
        print(', '.join(f'[{c}] = 1' for c in blanks), '};', file=f)
        for i, (name, values) in enumerate(data.items()):
            struct.pack_into('<H', packed, 2*i, len(packed))
            packed.extend(values)
            print(f'static const unsigned char {name}[] = {{', file=f)
            for pos in range(0, len(values), 32):
                print(','.join(map(str, values[pos:pos+32])) + ',', file=f)
            print('};', file=f)
    (out/'grammar.bin').write_bytes(packed)
    print('grammar_productions', sum(k.isalpha() and k != 'token' for k in (*rules, *lexical)),
          'bnf_alternatives', len(rhs)//width-1, 'll1_conflicts', 0,
          'table_bytes', len(packed))


if __name__ == '__main__':
    generate(Path('blade.ebnf').read_text(), Path(sys.argv[1]))
