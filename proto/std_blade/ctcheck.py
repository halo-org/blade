"""Conservative information flow for the CT routines in this S1 subset.

Only lengths are public on entry. All loads yield secret data. This checks
source addresses and control, not timing of any eventual compiler output.
"""


def constant_time(functions, entry):
    def inspect(name, tainted, chain):
        fn = functions[name]
        if name in chain or fn[4] != ['meta', 'ct', 'true']:
            raise ValueError(f'not a CT callee: {name}')
        secret = {arg for (arg, _), bit in zip(fn[2][1:], tainted, strict=True) if bit}
        returned = []

        def public(bits, site):
            if any(bits):
                raise ValueError(f'{name}: secret operand at {site}')

        def expr(e):
            if not isinstance(e, list):
                return e in secret
            op = e[0]
            bits = [expr(a) for a in e[1:]]
            if op in functions:
                return inspect(op, bits, chain + [name])
            if op == 'at':
                public(bits[1:], e)
                return True
            if op == 'len':
                return False
            if op in ('<<', '>>'):
                public(bits[1:], e)
            elif op in ('/', '%', 'and', 'or'):
                public(bits, e)
            elif op not in ('+', '-', '*', '&', '|', '^', '<', '>', '==', '!=', 'u64', 'u8'):
                raise ValueError(f'unmodeled CT operation {op}')
            return any(bits)

        def block(body):
            for s in body[1:]:
                op, arg = s[:2]
                if op in ('let', 'set!', 'var'):
                    if (op != 'var' or len(s) > 3) and expr(s[-1]):
                        secret.add(arg)
                elif op == 'put':
                    public([expr(s[2])], s)
                    expr(s[3])
                elif op in ('if', 'when'):
                    public([expr(arg)], s)
                    for arm in s[2:]:
                        block(arm)
                elif op == 'for':
                    public([expr(s[2]), expr(s[3])], s)
                    while True:
                        before = len(secret)
                        block(s[-1])
                        if len(secret) == before:
                            break
                elif op == 'return':
                    returned.append(expr(arg))
                elif op == 'call':
                    expr(s[1:])
                else:
                    raise ValueError(f'unmodeled CT statement {op}')
        block(fn[-1])
        return any(returned)

    inspect(entry, [True]*(len(functions[entry][2])-1), [])
