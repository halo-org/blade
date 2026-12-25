"""Two executable semantics. A value is a sort and its entire truth table."""

from kernel import require

U8, BOOL = 0, 1
DOMAIN = bytes(range(256))


def source(ast):
    # Prefix tree: x, #<byte>, +, ^, <, ?; no textual parser in the theorem.
    require(type(ast) is bytes and 0 < len(ast) <= 128)
    stream, trace = iter(ast), []

    def node():
        op = next(stream, None)
        sort = U8
        if op == ord('x'):
            table = DOMAIN
        elif op == ord('#'):
            literal = next(stream, None)
            require(literal is not None)
            table = bytes([literal])*256
        elif op == ord('?'):
            (p, cond), (q, left), (r, right) = node(), node(), node()
            require((p, q, r) == (BOOL, U8, U8))
            table = bytes(left[i] if cond[i] else right[i] for i in DOMAIN)
        else:
            require(op in (ord('+'), ord('^'), ord('<')))
            (p, left), (q, right) = node(), node()
            require(p == q == U8)
            if op == ord('+'):
                table = bytes((a+b) % 256 for a, b in zip(left, right))
            elif op == ord('^'):
                table = bytes(a ^ b for a, b in zip(left, right))
            else:
                sort = BOOL
                table = bytes(a < b for a, b in zip(left, right))
        trace.append((sort, table))
        return trace[-1]

    require(node()[0] == U8 and next(stream, None) is None)
    return trace


def mir(code):
    # Three-byte records: opcode, result sort, literal (zero if unused).
    require(type(code) is bytes and 0 < len(code) <= 384 and len(code) % 3 == 0)
    stack, trace = [], []
    for pc in range(0, len(code), 3):
        op, sort, k = code[pc:pc+3]
        require(op <= 5 and sort == int(op == 4) and (op == 1 or k == 0))
        if op == 0:
            result = DOMAIN
        elif op == 1:
            result = bytes([k for _ in DOMAIN])
        else:
            require(len(stack) >= 2)
            r, b = stack.pop()
            l, a = stack.pop()
            require(l == r == U8)
            if op == 5:
                require(stack and stack[-1][0] == BOOL)
                flags = stack.pop()[1]
                result = bytes((y, x)[f] for f, x, y in zip(flags, a, b))
            elif op == 4:
                result = bytes(1 if a[i] < b[i] else 0 for i in DOMAIN)
            elif op == 3:
                result = bytes(a[i] ^ b[i] for i in DOMAIN)
            else:
                result = bytes((a[i]+b[i]) & 255 for i in DOMAIN)
        stack.append((sort, result))
        trace.append(tuple(stack))
    require(len(stack) == 1 and stack[0][0] == U8)
    return trace
