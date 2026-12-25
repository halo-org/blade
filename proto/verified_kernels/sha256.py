"""One SHA-256 compression loop for a whole number of 64-byte blocks.
The schedule and 64 rounds are statically unrolled, not data-dependent.
"""
import re
from mir import MIR, Block, le, lt


def constants(source, name):
    table = source.split(name, 1)[1].split('}', 1)[0]
    return [int(x, 16) for x in re.findall(r'0x[0-9a-f]{8}', table)]


def sha256(size, source):
    if size % 64:
        raise ValueError('this specialization requires whole blocks')
    k = constants(source, 'uint32_t k[64]')
    initial = constants(source, 'uint32_t initial[]')
    m = MIR(size + 352)
    blocks = m.region(0, size // 4 + 16, 4)
    state = m.region(size + 64, 8, 4)
    w = m.region(size + 96, 64, 4)
    step = Block('compress', ('DI',), lambda p: [le(0, p), le(p, size // 4)])
    entry = Block('sha256', (), lambda: [])
    m.start(entry)
    for i, word in enumerate(initial):
        m.store(state, i, m.const('AX', word, 32))
    tail = b'\x80' + bytes(55) + (size * 8).to_bytes(8, 'big')
    for i in range(16):
        word = int.from_bytes(tail[4*i:4*i+4], 'little')
        m.store(blocks, size // 4 + i, m.const('AX', word, 32))
    m.edge(step, [m.const('DI', 0)])
    p, = m.start(step)

    def add(x, y): return m.binary('add', x, y)
    def xor(x, y): return m.binary('xor', x, y)
    def band(x, y): return m.binary('and', x, y)

    def sigma(x, i, j, k, final, dest):
        a = m.shift('ROR', m.copy(dest, x), i)
        b = m.shift('ROR', m.copy('R14', x), j)
        partial = xor(a, b)
        return xor(partial, m.shift(final, m.copy('R14', x), k))

    def schedule(i):
        if i < 16:
            word = m.load('SI', blocks, p, i)
            # BSWAP ESI is a fixed two-byte opcode absent from T24's ALU enum.
            m.emit('x_put(c, 0xce0f, 2);')
            value = m.define('SI', 'bswap', word, width=32)
        else:
            x, y = m.load('SI', w, i - 15), m.load('BP', w, i - 2)
            s0 = sigma(x, 7, 18, 3, 'SHR', 'R12')
            s1 = sigma(y, 17, 19, 10, 'SHR', 'R13')
            left = add(s0, m.load('SI', w, i - 16))
            right = add(s1, m.load('BP', w, i - 7))
            value = add(left, right)
        m.store(w, i, value)
        return value

    lanes = [m.load(reg, state, i) for i, reg in enumerate(
        ['AX', 'BX', 'CX', 'DX', 'R8', 'R9', 'R10', 'R11'])]
    for i in range(64):
        a, b, c, d, e, f, g, h = lanes
        t1 = add(add(h, k[i]), schedule(i))
        s1 = sigma(e, 6, 11, 25, 'ROR', 'R12')
        choice = xor(band(xor(m.copy('SI', f), g), e), g)
        t1 = add(t1, add(s1, choice))
        s0 = sigma(a, 2, 13, 22, 'ROR', 'R13')
        majority = xor(band(xor(m.copy('SI', a), b), c), band(m.copy('BP', a), b))
        t2 = add(s0, majority)
        new_e = add(d, t1)
        lanes = [add(t1, t2), a, b, c, new_e, e, f, g]
    for i, value in enumerate(lanes):
        m.store(state, i, add(value, m.load('SI', state, i)))
    nxt = m.advance('DI', p, 16)
    m.edge(step, [nxt], le(nxt, size // 4), [lt(p, nxt)])
    m.finish()
    return m
