"""Check LL(1) conflicts and the self-hosted parser tables against the EBNF."""
import re

from native_cli import ROOT, forms

SIMPLE = {'(': 'group', ')': 'close', 'true': 'true', 'false': 'false'}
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
                assert choices[-1] and not quantifier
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
        assert choices[-1], lhs
        rules[lhs] = choices
    terms = {x for choices in rules.values() for rhs in choices for x in rhs if x not in rules}
    assert all(x.startswith('"') or x in lexical for x in terms)
    return rules, lexical, terms, len(pieces)//2


def predict(rules, terms):
    first = {t: {t} for t in terms} | {r: set() for r in rules}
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

    def size():
        return len(nullable) + sum(map(len, first.values())) + sum(map(len, follow.values()))

    before = -1
    while before != size():
        before = size()
        for r, choices in rules.items():
            for rhs in choices:
                first[r] |= starts(rhs, set())
                if all(x in nullable for x in rhs):
                    nullable.add(r)
                for i, x in enumerate(rhs):
                    if x in rules:
                        follow[x] |= starts(rhs[i+1:], follow[r])
    table = {}
    for r, choices in rules.items():
        assert first[r] and follow[r], r
        for rhs in choices:
            for token in starts(rhs, follow[r]):
                assert (r, token) not in table, f'LL(1) conflict: {r} on {token}'
                table[r, token] = tuple(rhs)
    return table


def classify(tokens):
    """Disambiguate declaration headers; synthetic terminals cannot be spelled."""
    words = list(tokens)
    functions, contracts = [], set()
    depth = 0
    for i, text in enumerate(words):
        if depth == 1 and i + 1 < len(words):
            if text == '(contract':
                contracts.add(words[i + 1])
            elif text == '(fn':
                functions.append(i)
        if text in ('(legacy-fn', '(input-node'):
            words[i] = '(f'
        depth += text.startswith('(') - (text == ')')
    for i in functions:
        if words[i + 1] not in contracts:
            words[i] = '(legacy-fn'
    return words


class Grammar:
    def __init__(self, filename):
        self.rules, self.lexical, terms, self.count = read(ROOT/'grammar'/filename)
        self.prediction = predict(self.rules, terms)
        # Append heads without renumbering existing Core tokens.
        heads = 'inv cond on match case generic needs instance pure effect op handle with state escape open-record mut-ref'
        heads += ' mut ct stack-fuel intrinsic checked-slices linear-memory arm64-linux arm64 rows source comptime'
        heads += ' macro rest test defer'
        heads += ' Map Seq calc cases contract else exists extern forall ghost-enum ghost-fn'
        heads += ' returns reveal rw spec-fn then unfold'
        extra = [f'"({name}"' for name in heads.split()]
        if '"("' in terms:
            extra.append('"("')
        extra += ['"(input-node"', '"(legacy-fn"']
        # The lexer retains these kinds for lowered nodes. Their source
        # spellings are reserved, with no parser action in any state.
        internal = {f'"({name}"' for name in ('var', 'put', 'field', 'call', 'meta')}
        assert terms.isdisjoint(internal)
        assert all(not self.lexical['head'].fullmatch(t[1:-1]) for t in internal)
        self.terms = sorted((terms | internal).difference(extra)) + extra
        self.literal = {t[1:-1]: t for t in self.terms if t.startswith('"')}

    def advance(self, pending, token):
        while pending and pending[0] in self.rules:
            rhs = self.prediction.get((pending[0], token))
            if rhs is None:
                return None
            pending = rhs + pending[1:]
        return pending[1:] if pending and pending[0] == token else None

    def first_error(self, tokens):
        """Index of the first invalid token, len(tokens) at early EOF, or None."""
        return self.classified_error(classify(tokens))

    def classified_error(self, tokens):
        pending = ('module',)
        for i, text in enumerate(tokens):
            t = self.literal.get(text)
            if t is None:
                matches = [n for n, regex in self.lexical.items() if regex.fullmatch(text)]
                if len(matches) != 1:
                    return i
                t = matches[0]
            pending = self.advance(pending, t)
            if pending is None:
                return i
        return len(tokens) if pending else None

    def accepts(self, tokens):
        return self.first_error(tokens) is None

    def machine(self):
        # A fused head begins a visibly nested list. Pre-expand predictions
        # to one action per token: (resume state, child state). Returning
        # from ')' restores the saved sibling continuation without backtracking.
        states = [(), ('module',)]
        ids = {seq: i for i, seq in enumerate(states)}
        rows = []

        def index(seq):
            if seq not in ids:
                ids[seq] = len(states)
                states.append(seq)
            return ids[seq]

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
        self.states = ids
        return rows


def tag(token):
    if not token.startswith('"'):
        return token.title()
    if token[1:-1] in SIMPLE:
        return SIMPLE[token[1:-1]].title()
    assert token.startswith('"('), token
    name = token[2:-1]
    if name == 'input-node':
        return 'Inputs'
    return OPERATORS.get(name, name).replace('!', '').title().replace('-', '')


def check_tables(grammar):
    lex, = forms((ROOT / 'compiler/syntax/lex.blade').read_bytes())
    parser, = forms((ROOT / 'compiler/syntax/parse.blade').read_bytes())
    assert lex[1] == 'Lex' and parser[1] == 'Parse'
    constants = {}
    for decl in (*lex[4:], *parser[4:]):
        if decl[0] == 'const':
            name, value = decl[1], decl[3]
            assert name not in constants, name
            constants[name] = value[1:-1] if value.startswith('"') else value
    # Keyword rows 65 and up skip close, literals and general identifiers.
    heads = [x[2:-1] for x in grammar.terms[:65] + grammar.terms[72:-3]]
    assert heads[:65] == sorted(heads[:65]) and heads[65] == "inv" and all(len(h) < 15 for h in heads)
    assert constants['Heads'] == ''.join(h.ljust(15) for h in heads)
    # Store printable row numbers relative to the first head with this initial.
    first = [0] * 128
    for i, word in reversed(list(enumerate(heads))):
        first[ord(word[0])] = min(i, 64)
    slots = ['~'] * 1024
    for i, word in enumerate(heads):
        second = word[1] if len(word) > 1 else word[0]
        h = (486*len(word)+((381*ord(word[0])) ^ (288*ord(second)) ^ (70*ord(word[-1])))) & 1023
        assert slots[h] == '~'
        slots[h] = chr(32 + i - first[ord(word[0])])
        assert 32 <= ord(slots[h]) < 126
    initial = ''.join(chr(32 + n) for n in first)
    assert constants['InitialBase'] == initial.replace(chr(92), chr(92)*2).replace('"', chr(92) + '"')
    escaped = ''.join(slots).replace(chr(92), chr(92)*2).replace('"', chr(92) + '"')
    assert constants['Slots'] == escaped
    assert 'ExtraSlots' not in constants
    assert int(constants['BadToken']) == len(grammar.terms)
    kinds, = [d for d in lex[4:] if d[:2] == ('enum', 'Tok')]
    assert kinds[2] == 'u32'
    assert kinds[3:] == tuple((tag(t), str(i)) for i, t in enumerate(grammar.terms))
    # Mark statement heads including internal forms, but not ordinary value calls.
    statements = 'Return Call Let Var Set Put If When Cond Match While For Assert By Escape Mut Defer'.split()
    assert constants['StatementKinds'] == ''.join(tag(t)[0] if tag(t) in statements else '.' for t in grammar.terms)
    # Sparse triples: column equivalence class, child, resume state.
    rows = grammar.machine()
    # The adapter recognizes the continuation of the first sequence item
    # and the child state of a declaration's parameter group.
    for key, name in [('ItemTail', 'item*'), ('Parameters', 'parameter*')]:
        assert int(constants[key]) == grammar.states[name, '")"']
    # Each row gives the zero-column overlap with its predecessor and
    # the number of nonzero edges. State zero is the empty row.
    assert len(constants['Row']) == 4 * len(rows)
    assert len(constants['Column']) == 2 * len(grammar.terms)
    columns = list(zip(*rows, strict=True))
    unique = {col: i for i, col in enumerate(dict.fromkeys(columns))}
    labels = bytes(unique[col] for col in columns)
    edges, packed = bytearray(), bytearray()
    trailing = 0
    for row in zip(*unique, strict=True):
        used = [i for i, action in enumerate(row) if action]
        packed.extend((min(trailing, used[0]) if used else 0, len(used)))
        trailing = len(row) - 1 - used[-1] if used else 0
        for i, action in enumerate(row):
            if action:
                edges.extend((i, action >> 8, action & 255))
    for key, data in [('Column', labels), ('Row', packed), ('Edges', edges)]:
        assert data.hex() == constants[key], key
    # Pack denser rows first. The high half of each occupied cell identifies
    # its owner, so every missing transition still decodes to zero.
    # Keep the grammar's logical IDs in Column and Edges. Put sparse
    # columns first in the physical table so dense rows pack closely.
    columns = list(unique)
    order = sorted(range(len(unique)), key=lambda i: sum(map(bool, columns[i])))
    physical = bytes(order.index(i) for i in range(len(unique)))
    assert constants['Physical'] == physical.hex()
    # The decoder expands the token map backwards over this permutation.
    assert all(label <= k for k, label in enumerate(labels))
    cells = [[physical[i] for i, value in enumerate(row) if value]
             for row in zip(*unique, strict=True)]
    offsets, taken = [0] * len(rows), set()
    for state in sorted(range(1, len(rows)), key=lambda i: -len(cells[i])):
        start = 0
        while any(start + j in taken for j in cells[state]):
            start += 1
        offsets[state] = start
        taken.update(start + j for j in cells[state])
    assert constants['Placement'] == ''.join(f'{start:04x}' for start in offsets)
    assert all(cells[1:])  # Every decoded row has at least one edge.
    assert max(offsets) + len(unique) <= 3949
    return b''.join(action.to_bytes(2,'little') for row in rows for action in row)

def witness_words(grammar):
    words = {'name': 'x', 'integer': '1', 'head': '(f', 'bytes': '"b"'}
    return [words.get(t, t[1:-1]) for t in grammar.terms]


def machine_cases(grammar):
    """Reach each parser row, then exercise every lookahead in that context.

    A row encodes two independent continuations: the contents of a newly
    opened list and the following siblings. A close completes the current
    list, not a transition back to the module start (also numbered 1).
    """
    rows = grammar.machine()
    examples = witness_words(grammar)

    def edges(state):
        for word, action in zip(examples, rows[state], strict=True):
            if action:
                child, resume = divmod(action, 256)
                if word == ')':
                    assert action == 1
                    resume = 0
                yield word, child, resume

    # Relax lengths to a fixed point. Every continuation must have a
    # finite completion, including recursive declarations and expressions.
    finish = {0: ()}
    changed = True
    while changed:
        changed = False
        for state in range(1, len(rows)):
            for word, child, resume in edges(state):
                if child in finish and resume in finish:
                    candidate = (word,) + finish[child] + finish[resume]
                    if state not in finish or len(candidate) < len(finish[state]):
                        finish[state] = candidate
                        changed = True
    assert len(finish) == len(rows), 'unproductive parser state'

    # Carry the parent's suffix into the child. Conversely, fill a child
    # before trying an action at its sibling continuation.
    contexts = {1: ((), ()), 0: (finish[1], ())}
    todo = [1]
    for state in todo:
        left, right = contexts[state]
        for word, child, resume in edges(state):
            if child not in contexts:
                contexts[child] = left + (word,), finish[resume] + right
                todo.append(child)
            if resume not in contexts:
                contexts[resume] = left + (word,) + finish[child], right
                todo.append(resume)
    assert len(contexts) == len(rows), 'unreachable parser state'
    for state, (left, right) in contexts.items():
        accepts = {word: finish[child] + finish[resume] for word, child, resume in edges(state)}
        for word in examples:
            # For a missing action, insert that lookahead immediately
            # before an otherwise complete, valid suffix.
            stream = left + (word,) + accepts.get(word, finish[state]) + right
            yield state, word, stream, word in accepts


def group_edits(stream):
    """Operate on complete child spans rather than individual tokens."""
    stack = []
    for i, word in enumerate(stream):
        if word.startswith('('):
            stack.append(i)
        elif word == ')':
            start = stack.pop()
            if not stack:
                continue
            end = i + 1
            before, group, after = stream[:start], stream[start:end], stream[end:]
            yield before + after
            yield before + group + group + after
            yield before + ('x',) + after
            yield before + ('(f', '1', ')') + after
            yield before + group  # unfinished parent at EOF
            # Exchange a closed list and the next atom without changing
            # the net nesting depth or the number of children.
            if after and after[0] != ')' and not after[0].startswith('('):
                yield before + after[:1] + group + after[1:]
            for head in ('(if', '(not', '(let', '(body'):
                if head != group[0]:
                    yield before + (head,) + group[1:] + after
    assert not stack


def span_machine(grammar):
    """Return the first failing token and the still-open parent token."""
    rows = grammar.machine()
    columns = {term: i for i, term in enumerate(grammar.terms)}

    def scan(stream):
        state, stack = 1, []
        for i, word in enumerate(classify(stream)):
            term = grammar.literal.get(word)
            if term is None:
                term, = (kind for kind, pattern in grammar.lexical.items()
                         if pattern.fullmatch(word))
            action = rows[state][columns[term]]
            if not action:
                return i, stack[-1][1] if stack else None
            if word == ')':
                assert action == 1
                state, _ = stack.pop()
            elif word.startswith('('):
                state, resume = divmod(action, 256)
                stack.append((resume, i))
            else:
                state = action
        if state or stack:
            return len(stream), stack[-1][1] if stack else None
        return None

    return scan


def check_continuations(grammar, valid):
    # The prediction walk expands productions onto one flat stack. Here
    # run the generated machine instead, saving exactly one continuation
    # per open group. Edits can change the nesting or just the next sibling.
    rows = grammar.machine()
    columns = {word: i for i, word in enumerate(witness_words(grammar))}
    assert len(columns) == len(grammar.terms)

    def error_at(stream):
        state, stack = 1, []
        for i, word in enumerate(stream):
            action = rows[state][columns[word]]
            if not action:
                return i
            if word == ')':
                if not stack:
                    return i
                state = stack.pop()
            elif word.startswith('('):
                state, resume = divmod(action, 256)
                stack.append(resume)
            else:
                state = action
        return None if state == 0 and not stack else len(stream)

    edits = set()
    for stream in valid:
        assert error_at(stream) is None, stream
        for i in range(len(stream)):
            edits.add(stream[:i] + stream[i+1:])
            edits.add(stream[:i+1] + stream[i:])
            if i and stream[i-1] != stream[i]:
                edits.add(stream[:i-1] + (stream[i], stream[i-1]) + stream[i+1:])
    edits.difference_update(valid)
    accepted = 0
    for stream in edits:
        expected = grammar.classified_error(stream)
        assert error_at(stream) == expected, (stream, expected)
        accepted += expected is None
    assert 0 < accepted < len(edits)
    print(f'continuation_edit_accepts={accepted} continuation_edit_rejects={len(edits) - accepted}')

    # Compare the first missing action as well as final acceptance. A bad
    # resume can reject a valid sibling or defer a failure until EOF.
    group_cases = {edit for stream in valid for edit in group_edits(stream)}
    group_cases.difference_update(valid, edits)
    complete = premature = missing = 0
    for stream in group_cases:
        expected = grammar.classified_error(stream)
        assert error_at(stream) == expected, (stream, expected)
        if expected is None:
            complete += 1
        elif expected == len(stream):
            premature += 1
        else:
            missing += 1
    assert complete and premature and missing
    print(f'continuation_group_accepts={complete} continuation_group_eof={premature} '
          f'continuation_group_rejects={missing}')


def check_resume_stacks(grammar, valid):
    # A row alone cannot tell us what happens when its list closes. Keep
    # every distinct stack reached by the witnesses, including contexts
    # that use the same child but return to different sibling sequences.
    rows = grammar.machine()
    states = {i: seq for seq, i in grammar.states.items()}
    columns = {word: i for i, word in enumerate(witness_words(grammar))}

    def step(stack, word):
        action = rows[stack[0]][columns[word]]
        if not action:
            return None
        if word == ')':
            assert action == 1 and len(stack) > 1
            return stack[1:]
        if word.startswith('('):
            return divmod(action, 256) + stack[1:]
        return (action,) + stack[1:]

    def flatten(stack):
        return tuple(symbol for i in stack for symbol in states[i])

    contexts = {(1,)}
    for stream in valid:
        stack = (1,)
        pending = ('module',)
        for word in stream:
            pending = grammar.advance(pending, grammar.terms[columns[word]])
            stack = step(stack, word)
            assert stack and flatten(stack) == pending, (stream, word, stack)
            contexts.add(stack)
        assert stack == (0,)

    # Check the whole remaining derivation, not just whether this token
    # is allowed. A wrong parent can otherwise go unnoticed until EOF.
    enabled = disabled = 0
    for stack in contexts:
        pending = flatten(stack)
        for word, index in columns.items():
            expected = grammar.advance(pending, grammar.terms[index])
            after = step(stack, word)
            if expected is None:
                assert after is None, (stack, word, after)
                disabled += 1
            else:
                assert after and flatten(after) == expected, (stack, word, expected)
                enabled += 1
    assert {stack[0] for stack in contexts} == set(states)
    assert enabled and disabled and len(contexts) > len(rows)
    print(f'resume_stacks={len(contexts)} enabled={enabled} disabled={disabled}')


def spell_witness(stream):
    """Make the classifier reproduce the intended top-level machine action."""
    out = []
    depth = 0
    for i, word in enumerate(stream):
        if depth == 1 and word == '(fn':
            out.extend('(contract paired (params ) (returns u64 ) )'.split())
        if depth == 2 and word == 'x' and stream[i - 1] in ('(fn', '(legacy-fn'):
            word = 'paired' if stream[i - 1] == '(fn' else 'legacy'
        out.append('(fn' if word == '(legacy-fn' else word)
        depth += word.startswith('(') - (word == ')')
    return tuple(out)


def check_predictions(grammar):
    # Compare packed machine witnesses to a direct walk over productions.
    valid, invalid = set(), set()
    for state, word, stream, accepted in machine_cases(grammar):
        assert (grammar.classified_error(stream) is None) == accepted, (state, word, stream)
        if accepted:
            valid.add(stream)
        elif word in ('x', '(f', '1', ')'):
            invalid.add(stream)
    assert valid.isdisjoint(invalid)
    check_continuations(grammar, valid)
    check_resume_stacks(grammar, valid)
    print(f'prediction_cells={len(grammar.states) * len(grammar.terms)} '
          f'unique_witnesses={len(valid)} rejection_samples={len(invalid)}')
    return {spell_witness(s) for s in valid}, {spell_witness(s) for s in invalid}


if __name__ == '__main__':
    full = Grammar('blade.ebnf')
    check_tables(full)
    check_predictions(full)
    check_predictions(Grammar('blade_core.ebnf'))
