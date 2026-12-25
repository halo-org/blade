"""Trusted x86-64 fragment: exact ELF layout, byte decoder and stack model."""

from struct import pack
from kernel import require


def body(image):
    require(type(image) is bytes and 134 < len(image) <= 4096)
    # One RX segment; no interpreter, relocations, other entry or trailers.
    ident = b'\x7fELF\x02\x01\x01' + bytes(9)
    header = pack('<16sHHIQQQIHHHHHH', ident, 2, 62, 1, 0x400078, 64, 0,
                  0, 64, 56, 1, 0, 0, 0)
    segment = pack('<IIQQQQQQ', 1, 5, 0, 0x400000, 0x400000, len(image), len(image), 4096)
    # movzx edx, byte [rsp]; dec dl. Thus edx = (argc-1) mod 256.
    require(image[:126] == header + segment + bytes.fromhex('0f b6 14 24 fe ca'))
    # pop rdi; mov eax,60; syscall. One result remains at this boundary.
    require(image[-8:] == bytes.fromhex('5f b8 3c 00 00 00 0f 05'))
    return image[126:-8]


def execute(block, stack):
    # Scratch registers start undefined at each cut. Every defined register
    # and stack word is zero-extended from 8 bits. EDX is never overwritten.
    a = c = d = None
    peak = len(stack)
    while block:
        op, block = block[0], block[1:]
        if op == 0x89:                         # mov eax, edx
            require(block[:1] == b'\xd0')
            a, block = bytes(range(256)), block[1:]
        elif op == 0xb8:                       # mov eax, imm32
            require(block[1:4] == bytes(3))
            a, block = block[:1]*256, block[4:]
        elif op == 0x50:                       # push rax
            require(a is not None)
            stack.append(a)
            peak = max(peak, len(stack))
        elif op in (0x58, 0x59, 0x5f):         # pop rax/rcx/rdi
            require(stack)
            if op == 0x58:
                a = stack.pop()
            elif op == 0x59:
                c = stack.pop()
            else:
                d = stack.pop()
        else:
            require(a is not None and c is not None)
            if op in (0x00, 0x30):             # add/xor al, cl
                require(block[:1] == b'\xc8')
                block = block[1:]
                a = bytes(((x+y) & 255) if op == 0 else x ^ y for x, y in zip(a, c))
            elif op == 0x38:                   # cmp cl, al; setb al
                require(block[:4] == bytes.fromhex('c1 0f 92 c0'))
                a, block = bytes(x < y for x, y in zip(c, a)), block[4:]
            else:                              # test edi, edi; cmovne eax, ecx
                require(op == 0x85 and block[:4] == bytes.fromhex('ff 0f 45 c1'))
                require(d is not None)
                a, block = bytes(y if f else x for f, x, y in zip(d, a, c)), block[4:]
    return peak
