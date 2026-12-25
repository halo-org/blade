"""Untrusted compiler, proof generator and kernel written as finite Horn rules."""

import struct

# Example: x < 128 ? (x + 200) : (x ^ 42).
SAMPLE = b'?<x#\x80+x#\xc8^x#\x2a'


def lower(ast):
    stream = iter(ast)
    code, positions = bytearray(), bytearray()

    def walk():
        op = b'x#+^<?'.index(next(stream))
        for _ in range((0, 0, 2, 2, 2, 3)[op]):
            walk()
        code.extend((op, int(op == 4), next(stream) if op == 1 else 0))
        positions.append(len(code)//3)

    walk()
    return bytes(code), bytes(positions)


def emit(code):
    text, ends = bytearray(), bytearray()
    for i in range(0, len(code), 3):
        op, _, value = code[i:i+3]
        if op == 0:
            text.extend(b'\x89\xd0')
        elif op == 1:
            text.extend(b'\xb8' + value.to_bytes(4, 'little'))
        else:
            text.extend(b'\x58\x59')
            text.extend(bytes.fromhex(('00 c8', '30 c8', '38 c1 0f 92 c0',
                                       '5f 85 ff 0f 45 c1')[op-2]))
        text.append(0x50)
        ends.extend(len(text).to_bytes(2, 'little'))

    # Emit ELF fields independently of the checker's header predicate.
    image = bytearray(120)
    image.extend(bytes.fromhex('0f b6 14 24 fe ca'))
    image.extend(text)
    image.extend(bytes.fromhex('5f b8 3c 00 00 00 0f 05'))
    image[:7] = b'\x7fELF\x02\x01\x01'
    struct.pack_into('<HHIQQ', image, 16, 2, 62, 1, 0x400078, 64)
    struct.pack_into('<HHH', image, 52, 64, 56, 1)
    struct.pack_into('<II', image, 64, 1, 5)
    struct.pack_into('<QQQQQ', image, 80, 0x400000, 0x400000, len(image), len(image), 4096)
    return bytes(image), bytes(ends)


def kernel():
    # A rule consumes two masks (checked facts, established judgements) and
    # adds its conclusion. The verifier admits no trusted inference opcodes.
    def edge(x, y):
        return 1 << (3*x+y)

    sm, mx = edge(0, 1), edge(1, 2)
    rules = [(sm, 0, sm), (mx, 0, mx)]
    for x in range(3):
        rules.append((0, 0, edge(x, x)))
        for y in range(3):
            rules.append((0, edge(x, y), edge(y, x)))
            for z in range(3):
                rules.append((0, edge(x, y) | edge(y, z), edge(x, z)))
    trans = rules.index((0, sm | mx, edge(0, 2)))
    return b''.join(struct.pack('<HHH', *rule) for rule in rules), bytes([0, 1, trans])


def compile_ast(ast):
    code, schedule = lower(ast)
    image, cuts = emit(code)
    program, proof = kernel()
    return ast, code, image, schedule, cuts, program, proof
