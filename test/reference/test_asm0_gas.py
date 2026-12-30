"""Independent GNU as checks. The seed and native tests require no binutils."""

from itertools import islice
import re

from native_cli import checked, elf, workspace
from test_asm0 import ASM, REGS, build, run


def assemble(directory, source):
    obj, raw = directory / 'check.o', directory / 'check.bin'
    obj.unlink(missing_ok=True)
    raw.unlink(missing_ok=True)
    text = '.intel_syntax noprefix\n.text\n' + source + '\n'
    checked('as', '--64', '-o', obj, data=text.encode(), timeout=10)
    checked('objcopy', '-O', 'binary', '-j', '.text', obj, raw, timeout=10)
    return raw.read_bytes()


def seed_annotations():
    # Reassemble the human-readable column, independently of hex digits,
    # offsets, branch distances and the packed verb keys.
    for line in ASM.read_text().splitlines():
        digits, _, comment = line.partition('#')
        if not digits.strip():
            if comment.startswith(' .set ') or comment == ' end:':
                yield comment
            continue
        _, instruction = comment.split(maxsplit=1)
        entry = re.fullmatch(r'(.*)"(\w+)"\s+(\S+)', instruction)
        if entry:
            label, name, value = entry.groups()
            packed = sum((ord(c) & 31) * 39**i for i, c in enumerate(reversed(name)))
            width = max(1, (packed.bit_length() + 7) // 8)
            key = ', '.join(map(str, packed.to_bytes(width, 'little')))
            yield f'{label} .byte {key}, {value}'
        else:
            yield instruction


def instructions():
    yield 'cqo'
    for dst in REGS:
        for op in ('inc', 'dec', 'neg', 'not', 'idiv'):
            yield f'{op} {dst}'
        for count in range(64):
            yield f'sar {dst}, {count}'
        for immediate in (-2**31, -129, -1, 0, 1, 127, 128, 2**31 - 1):
            yield f'test {dst}, {immediate}'
        for src in REGS:
            yield f'imul {dst}, {src}'
            yield f'test {dst}, {src}'
            for disp in (-2**31, -129, -128, -127, -1, 1, 126, 127, 128, 2**31 - 1):
                yield f'test {dst}, [{src}{disp:+}]'
                yield f'test [{src}{disp:+}], {dst}'


# The seed names a whole register even for byte and zero-extending moves.
LOW = 'al cl dl bl spl bpl sil dil'.split() + [f'r{i}b' for i in range(8, 16)]
WORD = 'ax cx dx bx sp bp si di'.split() + [f'r{i}w' for i in range(8, 16)]
DWORD = 'eax ecx edx ebx esp ebp esi edi'.split() + [f'r{i}d' for i in range(8, 16)]
ALU = ('add', 'or', 'and', 'sub', 'xor', 'cmp')


def operands():
    """Pair seed syntax with GAS syntax. Let GAS encode all bytes and offsets."""
    for i, dst in enumerate(REGS):
        for op in ('push', 'pop'):
            yield f'{op} {dst}', f'{op} {dst}'
        for op in ('shl', 'shr'):
            # GAS uses the implicit-one encoding; asm0 uses an explicit byte.
            for count in (0, *range(2, 64)):
                line = f'{op} {dst}, {count}'
                yield line, line
        for value in (-2**63, -2**31 - 1, -2**31, -129, -128, -1, 0, 127, 128,
                      2**31 - 1, 2**31, 2**32 - 1, 2**32, 2**63 - 1, 2**63, 2**64 - 1):
            if 0 <= value < 2**32:
                gas = f'mov {DWORD[i]}, {value}'
            else:
                gas = f'mov {dst}, {value}'
            yield f'mov {dst}, {value}', gas
        for op in ALU:
            for imm in (-2**31, -129, -128, -1, 0, 1, 127, 128, 2**31 - 1):
                # GAS shortens wide RAX immediates to the accumulator form.
                if dst == 'rax' and not -128 <= imm <= 127:
                    continue
                line = f'{op} {dst}, {imm}'
                yield line, line
        for j, src in enumerate(REGS):
            for op in ('mov', *ALU):
                line = f'{op} {dst}, {src}'
                yield line, line
            # Even AL..BL receive the neutral REX prefix from asm0.
            rex = 'rex ' if i < 4 and j < 4 else ''
            yield f'movb {dst}, {src}', f'{rex}mov {LOW[i]}, {LOW[j]}'
            # Include disp32 values whose low byte or word, taken alone,
            # would look like an in-range signed displacement.
            for disp in (-2**31, -2**24, -65537, -32768, -256, -129, -128, -127,
                         -1, 0, 1, 126, 127, 128, 255, 256, 32767, 65536, 2**24, 2**31 - 1):
                mem = f'[{src}{disp:+}]' if disp else f'[{src}]'
                # asm0 always emits a displacement, including for RSP/R12
                # bases with a mandatory SIB and no explicit offset.
                prefix = '' if disp else '{disp8} '
                for op in ('mov', *ALU):
                    for args in (f'{dst}, {mem}', f'{mem}, {dst}'):
                        line = f'{op} {args}'
                        yield line, prefix + line
                yield f'movb {dst}, {mem}', f'{prefix}movzx {dst}, byte ptr {mem}'
                rex = 'rex ' if i < 4 and j < 8 else ''
                yield f'movb {mem}, {dst}', f'{prefix}{rex}mov {mem}, {LOW[i]}'


def boundary_operands():
    # Cross the narrow-displacement transitions with independent upper-byte
    # patterns. Hex input and decimal GAS spellings must denote the same word.
    edges = (2, 125, 130, 257, 32769, 65408, 0x1007f, 0x7fffff80)
    for i, reg in enumerate(REGS):
        for base in REGS:
            for value in edges:
                for disp in (value, -value):
                    seed = f'[{base}{disp:+#x}]'
                    gas = f'[{base}{disp:+}]'
                    for op in ('mov', *ALU, 'test'):
                        yield f'{op} {reg},{seed}', f'{op} {reg},{gas}'
                        yield f'{op} {seed},{reg}', f'{op} {gas},{reg}'
                    yield f'movb {reg},{seed}', f'movzx {reg},byte ptr {gas}'
                    rex = 'rex ' if i < 4 and base in REGS[:8] else ''
                    yield f'movb {seed},{reg}', f'{rex}mov {gas},{LOW[i]}'


def displacement_bytes():
    # Complete the disp8 space for word and byte moves in both directions.
    # This pairs every possible ModRM r/m and reg field with every disp8,
    # including SIB bases and the low-byte registers that require REX.
    covered = {-128, -127, -1, 0, 1, 126, 127, -2, 2, -125, 125}
    for disp in range(-128, 128):
        if disp in covered:  # operands and boundary_operands
            continue
        for j, base in enumerate(REGS):
            mem = f'[{base}{disp:+}]'
            for i, reg in enumerate(REGS):
                for pair in (f'{reg},{mem}', f'{mem},{reg}'):
                    yield f'mov {pair}', f'mov {pair}'
                yield f'movb {reg},{mem}', f'movzx {reg},byte ptr {mem}'
                rex = 'rex ' if i < 4 and j < 8 else ''
                yield f'movb {mem},{reg}', f'{rex}mov {mem},{LOW[i]}'


def sib_fields():
    # RSP and R12 need a no-index SIB even when the displacement is zero.
    # Cross each remaining signed byte with the ALU direction bits, then
    # test the same low bytes under two distinct upper-word patterns.
    for base in ('rsp', 'r12'):
        for i, reg in enumerate(REGS):
            for high in (0, 0x7f8000, -0x808100):
                for low in range(-128, 128):
                    if not high and low in (-128, -127, -125, -2, -1, 0, 1, 2, 125, 126, 127):
                        continue  # Already exercised by the operand matrices.
                    disp = high + low
                    seed = f'[{base}{disp:+#x}]'
                    gas = f'[{base}{disp:+}]'
                    for op in (*ALU, 'test'):
                        yield f'{op} {reg},{seed}', f'{op} {reg},{gas}'
                        yield f'{op} {seed},{reg}', f'{op} {gas},{reg}'
                    if high:
                        yield f'mov {reg},{seed}', f'mov {reg},{gas}'
                        yield f'mov {seed},{reg}', f'mov {gas},{reg}'
                        yield f'movb {reg},{seed}', f'movzx {reg},byte ptr {gas}'
                        rex = 'rex ' if i < 4 and base == 'rsp' else ''
                        yield f'movb {seed},{reg}', f'{rex}mov {gas},{LOW[i]}'


def alu_operands():
    # Complete the disp8 matrix for ALU operations and TEST. Operand order
    # selects a different ALU opcode, but must leave TEST unchanged.
    for base in REGS:
        for reg in REGS:
            for line in (f'test {reg},[{base}]', f'test [{base}],{reg}'):
                yield line, '{disp8} ' + line
        if base in ('rsp', 'r12'):
            continue  # sib_fields
        for disp in range(-128, 128):
            if disp in (-128, -127, -125, -2, -1, 0, 1, 2, 125, 126, 127):
                continue  # operands, instructions and boundary_operands
            mem = f'[{base}{disp:+}]'
            for reg in REGS:
                for op in (*ALU, 'test'):
                    for line in (f'{op} {reg},{mem}', f'{op} {mem},{reg}'):
                        yield line, line


def extreme_displacements():
    # Hold the upper 24 bits at either signed endpoint. Even a low byte
    # that could stand alone as a short displacement must use disp32 here.
    for high in (-2**31, 2**31 - 256):
        for low in range(256):
            disp = high + low
            if disp in (-2**31, -0x7fffff80, 0x7fffff80, 2**31 - 1):
                continue  # already covered for all register pairs
            for j, base in enumerate(REGS):
                seed, gas = f'[{base}{disp:+#x}]', f'[{base}{disp:+}]'
                for i, reg in enumerate(REGS):
                    for op in ('mov', 'add', 'sub'):
                        yield f'{op} {reg},{seed}', f'{op} {reg},{gas}'
                        yield f'{op} {seed},{reg}', f'{op} {gas},{reg}'
                    yield f'movb {reg},{seed}', f'movzx {reg},byte ptr {gas}'
                    rex = 'rex ' if i < 4 and j < 8 else ''
                    yield f'movb {seed},{reg}', f'{rex}mov {gas},{LOW[i]}'


def displacement_carries():
    # Borrow through one or two zero bytes, in both directions from a
    # signed power of two. Compare hex offsets with decimal GAS operands.
    # Leave out the exact powers and neighbors in the boundary tables.
    logical = ('and', 'or', 'xor', 'cmp')
    for pivot in (-2**24, -2**16, 2**16, 2**24):
        for delta in range(-126, 127):
            if abs(delta) < 2:
                continue
            disp = pivot + delta
            for j, base in enumerate(REGS):
                seed, gas = f'[{base}{disp:+#x}]', f'[{base}{disp:+}]'
                for i, reg in enumerate(REGS):
                    op = logical[(delta + i + j) % len(logical)]
                    yield f'{op} {reg},{seed}', f'{op} {reg},{gas}'
                    yield f'{op} {seed},{reg}', f'{op} {gas},{reg}'
                    yield f'movb {reg},{seed}', f'movzx {reg},byte ptr {gas}'
                    rex = 'rex ' if i < 4 and j < 8 else ''
                    yield f'movb {seed},{reg}', f'{rex}mov {gas},{LOW[i]}'


def lane_operands(disp, lane):
    for j, base in enumerate(REGS):
        seed, gas = f'[{base}{disp:+#x}]', f'[{base}{disp:+}]'
        for i, reg in enumerate(REGS):
            op = ALU[(lane + i + j) % len(ALU)]
            yield f'{op} {reg},{seed}', f'{op} {reg},{gas}'
            yield f'{op} {seed},{reg}', f'{op} {gas},{reg}'
            yield f'test {seed},{reg}', f'test {reg},{gas}'
            yield f'movb {reg},{seed}', f'movzx {reg},byte ptr {gas}'
            rex = 'rex ' if i < 4 and j < 8 else ''
            yield f'movb {seed},{reg}', f'{rex}mov {gas},{LOW[i]}'


def displacement_lanes():
    # Walk the two interior bytes of disp32. Keep the low byte just
    # inside or outside the signed range, and a different nonzero high
    # byte on either side of zero. Spell the seed operands in hex.
    for shift, pattern in ((8, 0x6780007f), (8, -0x12ff0081),
                           (16, 0x2300ff80), (16, -0x5600807f)):
        for lane in range(256):
            disp = abs(pattern) | (lane << shift)
            if pattern < 0:
                disp = -disp
            yield from lane_operands(disp, lane)


def displacement_seams():
    # Straddle a carry into the high word and a change in the low
    # word's sign bit. Neither is a change of displacement width.
    # A nonuniform high word makes accidental sign extension visible.
    for high in (-0x6996, 0x6996):
        for boundary in (0, 0x8000):
            for delta in range(-128, 128):
                yield from lane_operands((high << 16) + boundary + delta, delta)


def displacement_signs():
    # Complete the high byte of disp32 with all four combinations of
    # sign bits in its two lowest bytes. Even 00 and FF in the high byte
    # leave the displacement outside the short range. Use a signed high
    # coefficient so a negative operand needs no separate hex conversion.
    for low in (0x817f00, 0x7e0080, 0xffdc01, 0x00a3ff):
        for high in range(-128, 128):
            disp = (high << 24) + low
            for j, base in enumerate(REGS):
                seed, gas = f'[{base}{disp:+#x}]', f'[{base}{disp:+}]'
                for i, reg in enumerate(REGS):
                    op = ALU[(high + j + i) % len(ALU)]
                    yield f'{op} {reg},{seed}', f'{op} {reg},{gas}'
                    yield f'{op} {seed},{reg}', f'{op} {gas},{reg}'
                    yield f'mov {reg},{seed}', f'mov {reg},{gas}'
                    yield f'movb {reg},{seed}', f'movzx {reg},byte ptr {gas}'
                    rex = 'rex ' if i < 4 and j < 8 else ''
                    yield f'movb {seed},{reg}', f'{rex}mov {gas},{LOW[i]}'


def displacement_ends():
    # Couple the outer bytes of disp32. Independently flip the low
    # seven bits and the sign bit across the pair. Fixed interior bytes
    # rule out disp8 and make a swapped or sign-filled lane observable.
    for flip in (0, 0x7f, 0x80, 0xff):
        for high in range(-128, 128):
            low = (high & 255) ^ flip
            disp = (high << 24) | 0x2ad500 | low
            for j, base in enumerate(REGS):
                seed, gas = f'[{base}{disp:+#x}]', f'[{base}{disp:+}]'
                for i, reg in enumerate(REGS):
                    op = ALU[(i + j + low) % len(ALU)]
                    yield f'{op} {seed},{reg}', f'{op} {gas},{reg}'
                    yield f'{op} {reg},{seed}', f'{op} {reg},{gas}'
                    yield f'mov {seed},{reg}', f'mov {gas},{reg}'
                    yield f'movb {reg},{seed}', f'movzx {reg},byte ptr {gas}'
                    rex = 'rex ' if i < 4 and j < 8 else ''
                    yield f'movb {seed},{reg}', f'{rex}mov {gas},{LOW[i]}'


def adjacent_bytes():
    # Walk the two middle bytes in lockstep, one increment apart. At
    # the wrap and sign boundaries either byte can cross first. Unlike
    # the earlier walks both vary, and neither order can give 0x2ad5.
    for high, low in ((0x4b, 0x87), (-0x4b, 0x78)):
        for lane in range(256):
            for step in (-1, 1):
                neighbor = (lane + step) & 255
                disp = (high << 24) | (lane << 16) | (neighbor << 8) | low
                yield from lane_operands(disp, lane)


def alternating_bytes():
    # Match the low byte of each half-word or flip just its sign bit.
    # This separates a duplicated byte from a sign-extended short offset.
    # The fixed 5a byte excludes earlier walks through both high bytes.
    for high in (0x35, -0x35):
        for lane in range(256):
            for flip in (0, 0x80):
                disp = (high << 24) | (lane << 16) | 0x5a00 | (lane ^ flip)
                yield from lane_operands(disp, lane)


def mirrored_words():
    # Repeat the high half of a signed disp32, then complement just
    # the low half. With one byte free in each half this covers every
    # low byte without letting the high word collapse to a sign fill.
    for high in (0x6c, -0x64):
        for lane in range(256):
            word = (high << 8) | lane
            for mask in (0, 0xffff):
                disp = (word << 16) | ((word ^ mask) & 0xffff)
                yield from lane_operands(disp, lane)


def nibble_displacements():
    # Swap the nibbles between bytes zero and two. Walk both sides of
    # the low word's sign boundary, with the sign of disp32 independent
    # of that boundary. A shifted or repeated nibble changes the offset.
    for high in (0x52, -0x52):
        for lane in range(256):
            low = ((lane & 15) << 4) | (lane >> 4)
            for middle in (0x7f, 0x80):
                disp = (high << 24) | (lane << 16) | (middle << 8) | low
                yield from lane_operands(disp, lane)


def rotated_displacements():
    # Move the sign bit of the third byte into bit zero and invert
    # alternating bits of the second byte. Both signs of disp32 see
    # every byte in each of the three low positions.
    for high in (0x3c, -0x3c):
        for lane in range(256):
            low = ((lane << 1) & 255) | (lane >> 7)
            for mask in (0x55, 0xaa):
                disp = (high << 24) | (lane << 16) | ((lane ^ mask) << 8) | low
                yield from lane_operands(disp, lane)


def gray_displacements():
    # Consecutive Gray codes change a single bit in the middle byte.
    # Flip that byte's sign or all its bits while the outer bytes
    # distinguish reversal, sign extension and a plain byte swap.
    for high in (0x27, -0x27):
        for lane in range(256):
            low = int(f'{lane:08b}'[::-1], 2)
            gray = lane ^ (lane >> 1)
            for flip in (0, 0x80, 0xff):
                disp = (high << 24) | (lane << 16) | ((gray ^ flip) << 8) | low
                yield from lane_operands(disp, lane)


def shifted_displacements():
    # Repeat byte two at an odd bit offset in the low word. A one
    # immediately below the copy marks the shift even for a zero byte.
    # Both signs of the high byte require disp32, independent of the
    # sign bits in either copy.
    for high in (0x19, -0x19):
        for lane in range(256):
            for shift in (1, 3, 5, 7):
                low = (lane << shift) | (1 << (shift - 1))
                disp = (high << 24) | (lane << 16) | low
                yield from lane_operands(disp, lane)


def spread_displacements():
    # Interleave byte two with a fixed byte in the low word. Toggle
    # the odd bits of each low byte independently. Neither the sign
    # of the offset nor the sign of its low word depends on the lane.
    for high in (0x43, -0x43):
        for lane in range(256):
            even = sum(((lane >> i) & 1) << (2 * i) for i in range(8))
            for odd in (0, 0xaa, 0xaa00, 0xaaaa):
                disp = (high << 24) | (lane << 16) | even | odd
                yield from lane_operands(disp, lane)


def packed_displacements():
    # Store the same byte as binary and as three packed decimal digits.
    # Cross both low-word sign boundaries without changing the high byte
    # or the displacement width, even when the digits are all zero.
    for high in (0x2e, -0x2e):
        for lane in range(256):
            digits = int(str(lane), 16)
            for tag in (0, 7, 8, 15):
                disp = (high << 24) | (lane << 16) | (tag << 12) | digits
                yield from lane_operands(disp, lane)


def zigzag_displacements():
    # Place a signed byte beside its zigzag encoding, where bit zero
    # carries the sign. Vary the intervening byte across both signed
    # boundaries independently of the high byte and the source sign.
    for high in (0x4e, -0x4e):
        for lane in range(256):
            signed = lane if lane < 128 else lane - 256
            low = 2 * signed if signed >= 0 else -2 * signed - 1
            for middle in (0, 0x7f, 0x80, 0xff):
                disp = (high << 24) | (lane << 16) | (middle << 8) | low
                yield from lane_operands(disp, lane)


def ripple_displacements():
    # Bias a repeated-byte word across its low-byte carry. Keep the
    # original byte in the next lane so adding to both copies or
    # carrying past the word boundary changes the address.
    for high in (0x36, -0x36):
        for lane in range(256):
            for bias in (1, 127, 128, 255):
                word = (lane * 257 + bias) & 0xffff
                disp = (high << 24) | (lane << 16) | word
                yield from lane_operands(disp, lane)


def borrow_displacements():
    # Subtract the lane from its shifted copy. For nonzero lanes this
    # borrows across the byte boundary. Flip the two low sign bits
    # independently while leaving the original lane in byte two.
    for high in (0x49, -0x49):
        for lane in range(256):
            word = (lane << 8) - lane
            for flip in (0, 0x80, 0x8000, 0x8080):
                disp = (high << 24) | (lane << 16) | (word ^ flip)
                yield from lane_operands(disp, lane)


def square_displacements():
    # Put a byte and its full square in adjacent fields. Carries from
    # the low product byte feed the next one, with independent sign
    # toggles to distinguish both bytes from sign-extended operands.
    for high in (0x2f, -0x2f):
        for lane in range(256):
            product = lane * lane
            for toggle in (0, 0x80, 0x8000, 0x8080):
                disp = (high << 24) | (lane << 16) | (product ^ toggle)
                yield from lane_operands(disp, lane)


def complementary_rotations():
    # The low word has complementary bytes, so no rotation shorter
    # than sixteen bits leaves it unchanged. Keep the source lane
    # intact above it to distinguish rotations of different words.
    for high in (0x3b, -0x3b):
        for lane in range(256):
            word = (lane << 8) | (lane ^ 255)
            for bits in (1, 4, 8, 12):
                low = ((word << bits) | (word >> (16 - bits))) & 0xffff
                disp = (high << 24) | (lane << 16) | low
                yield from lane_operands(disp, lane)


def move_lanes():
    # Walk a changed byte through every lane of two nonuniform constants.
    # A write to a 32-bit register zeroes its high half. Every 64-bit
    # pattern here needs a full movabs even after replacing its top byte.
    for width, pattern in ((4, 0x7f80fe01), (8, 0xa5c3ff00807f01fe)):
        for shift in range(0, 8 * width, 8):
            for byte in range(256):
                value = (pattern & ~(255 << shift)) | (byte << shift)
                if value == pattern:
                    continue
                for i, reg in enumerate(REGS):
                    target = f'mov {DWORD[i]}' if width == 4 else f'movabs {reg}'
                    yield f'mov {reg},{value:#x}', f'{target},{value}'


def wide_moves():
    # Exhaust both 16-bit halves of the low dword with opposite sign
    # bits. The low dword is never zero, so negation always borrows
    # from the high dword. Neither 1 nor -2 there is an extension of
    # the low dword. Expect a full imm64 for both signs, on every GPR.
    for word in range(65536):
        magnitude = (1 << 32) | (word << 16) | (word ^ 0x8000)
        for value in (magnitude, -magnitude):
            for reg in REGS:
                yield f'mov {reg},{value:#x}', f'movabs {reg},{value}'


def high_dword_moves():
    # A zero low dword prevents a borrow when negating the literal.
    # Exhaust the two bytes above it while keeping bit 48 set in the
    # magnitude. Neither sign can use a shortened immediate.
    for word in range(65536):
        magnitude = (65536 + word) << 32
        for value in (magnitude, -magnitude):
            for reg in REGS:
                yield f'mov {reg},{value}', f'movabs {reg},{value:#x}'


def split_word_moves():
    # The variable word straddles the dword boundary. Negating a
    # magnitude with 24 low ones borrows through the entire low dword
    # and changes the upper byte of that word as well. Both signs need
    # a full immediate even at the two ends of the word range.
    for word in range(65536):
        magnitude = (0x7ffffe << 40) | (word << 24) | 0xffffff
        for value in (magnitude, -magnitude):
            for reg in REGS:
                yield f'mov {reg},{value:#x}', f'movabs {reg},{value}'


def separated_byte_moves():
    # Vary bytes zero and six independently. Only a nonzero low byte
    # borrows through the three zero bytes below the fixed 0x7fa5 word
    # when negated. The high byte rules out either short extension.
    for high in range(256):
        for low in range(256):
            magnitude = (0x23 << 56) | (high << 48) | (0x7fa5 << 32) | low
            for value in (magnitude, -magnitude):
                for reg in REGS:
                    yield f'mov {reg},{value}', f'movabs {reg},{value:#x}'


def complementary_moves():
    # Pair the two halfwords on opposite sides of the dword boundary.
    # They always disagree bit for bit, and the fixed low halfword
    # forces a borrow across both when negated. Both signs need imm64.
    for word in range(65536):
        magnitude = (0x4010 << 48) | (word << 32) | ((word ^ 0xffff) << 16) | 0x8000
        for value in (magnitude, -magnitude):
            for reg in REGS:
                yield f'mov {reg},{value:#x}', f'movabs {reg},{value}'


def borrow_moves():
    # Place every word above five low bytes. Negating an even word
    # leaves those bytes zero. A low one on odd words borrows across
    # all five, as if the high word had increased by one.
    # Neither sign can use a shortened immediate.
    for word in range(65536):
        magnitude = (0x31 << 56) | (word << 40) | (word & 1)
        for value in (magnitude, -magnitude):
            for reg in REGS:
                yield f'mov {reg},{value}', f'movabs {reg},{value:#x}'


def swapped_moves():
    # Repeat every word in reversed byte order across a run of ones.
    # The halves must retain their order even when negating a value
    # that borrows across the middle of the immediate.
    for word in range(65536):
        swapped = ((word & 255) << 8) | (word >> 8)
        magnitude = 0x2d000000ffff0000 | (word << 32) | swapped
        for value in (magnitude, -magnitude):
            for reg in REGS:
                yield f'mov {reg},{value:#x}', f'movabs {reg},{value}'


def decimal_moves():
    # Cross the carry from eighteen trailing nines to eighteen zeros.
    # Both signs fit in a signed qword but require all eight immediate
    # bytes. Let GAS read the same values in hexadecimal.
    for delta in range(-32768, 32768):
        magnitude = 9_000_000_000_000_000_000 + delta
        for value in (magnitude, -magnitude):
            for reg in REGS:
                yield f'mov {reg},{value}', f'movabs {reg},{value:#x}'


def unaligned_moves():
    # Put a word and its complement four bits off the byte boundaries.
    # Both span three bytes. A nonzero low nibble forces a borrow through
    # both fields on negation, even when one word is all zeros.
    for word in range(65536):
        magnitude = (0x5b << 56) | (word << 36) | ((word ^ 0xffff) << 4) | 7
        for value in (magnitude, -magnitude):
            for reg in REGS:
                yield f'mov {reg},{value:#x}', f'movabs {reg},{value}'


def extended_moves():
    # Repeat each raw word as a sign-extended dword across a zero
    # separator. Bit 15 determines whether two bytes are
    # zero or all ones. Negating a nonzero word borrows across the
    # separator as well. The leading byte always requires movabs.
    for word in range(65536):
        signed = word if word < 32768 else word - 65536
        magnitude = (0x6e << 56) | (word << 40) | (signed & 0xffffffff)
        for value in (magnitude, -magnitude):
            for reg in REGS:
                yield f'mov {reg},{value}', f'movabs {reg},{value:#x}'


def signed_words():
    # Vary every byte of a disp32 against a nonzero background. Pass that
    # same signed word through the immediate encoder in a different radix.
    # Rotate the other register so the REX.B and REX.R bits vary separately.
    for shift in range(0, 32, 8):
        for byte in range(256):
            bits = (0xa5c37f80 & ~(255 << shift)) | byte << shift
            word = int.from_bytes(bits.to_bytes(4, 'little'), 'little', signed=True)
            for index, base in enumerate(REGS):
                reg = REGS[(byte + index + shift // 8) % 16]
                op = ALU[(byte + index + shift) % len(ALU)]
                seed, gas = f'[{base}{word:+#x}]', f'[{base}{word:+}]'
                yield f'{op} {seed},{reg}', f'{op} {gas},{reg}'
                yield f'{op} {reg},{seed}', f'{op} {reg},{gas}'
                # Use TEST for RAX. GAS shortens other wide ALU operations.
                immediate = 'test' if reg == 'rax' else op
                yield f'{immediate} {reg},{word}', f'{immediate} {reg},{word:#x}'


def immediate_operands(value):
    for i, reg in enumerate(REGS):
        target = DWORD[i] if value >= 0 else reg
        yield f'mov {reg},{value:#x}', f'mov {target},{value}'
        yield f'test {reg},{value:#x}', f'test {reg},{value}'
        if i == 0 and not -128 <= value < 128:
            continue  # GAS uses the accumulator-only opcode.
        for op in ALU:
            yield f'{op} {reg},{value:#x}', f'{op} {reg},{value}'


def immediate_bytes():
    # Repeat each low byte with different upper bytes in the same word.
    # Only the true signed byte can use the short Group 1 encoding. Use
    # different input radices and leave encoding selection to GNU as.
    covered = {-2**31, -129, -128, -1, 0, 1, 127, 128, 2**31 - 1}
    for base in (0, -65536, -2**31 + 128, 2**31 - 128):
        for low in range(-128, 128):
            value = base + low
            if value in covered:
                continue
            yield from immediate_operands(value)


def immediate_carries():
    # Sweep through carries across the low word and into the top byte
    # of a signed imm32. All 256 low bytes occur on either side, but
    # none may select an imm8. Positive MOVs must zero extend, negative
    # MOVs must sign extend. The other seven operations use the same
    # low four bytes for both signs.
    for high in (0x61, -0x61):
        for byte in (0, 1, 0x80, 0xff):
            pivot = (high << 24) + (byte << 16)
            for delta in range(-1024, 1024):
                yield from immediate_operands(pivot + delta)


def interleaved():
    # References to several live forward chains are resolved throughout
    # the block. Other users point back over already patched instructions.
    labels = [f'node_{i}' for i in range(64)]
    jumps = 'jmp jo jb jae je jne jbe ja js jns jl jge jle jg call'.split()
    for i, here in enumerate(labels):
        yield f':{here} db {i}', f'{here}: .byte {i}'
        for j, op in enumerate(jumps):
            target = labels[(i + j * 17) % len(labels)]
            line = f'{op} {target}'
            yield line, line if op == 'call' else '{disp32} ' + line
        for j, reg in enumerate(REGS):
            target = labels[(63 - i + j * 13) % len(labels)]
            yield f'lea {reg},{target}', f'lea {reg},[rip+{target}]'
        value = (i + 1) * 0x01010101
        yield f'dd {value}', f'.long {value}'
        yield f'dq {-value}', f'.quad {-value}'
        if i in (0, 15, 31, 47, 62):
            gap = (i + 1) * 1024 + 1
            yield '"' + 'q' * gap + '"', f'.fill {gap}, 1, 113'


def crossing_chains():
    # Multiple live references to the same case-sensitive labels, resolved
    # in reverse order. Cross 16-bit distances in both directions.
    names = [f'tail_{suffix}' for suffix in ('a', 'A', 'a0', 'A0', 'aa', 'AA')]
    for i in range(256):
        yield f':back_{i} db {i}', f'back_{i}: .byte {i}'
        for j, target in enumerate(names):
            reg = REGS[(i + j) % 16]
            yield f'lea {reg},{target}', f'lea {reg},[rip+{target}]'
            yield f'jne {target}', f'{{disp32}} jne {target}'
    yield '"' + 'X' * 65535 + '"', '.fill 65535, 1, 88'
    for j, target in reversed(list(enumerate(names))):
        yield f':{target} ret', f'{target}: ret'
        for i in range(256):
            line = f'call back_{(i * 31 + j) % 256}'
            yield line, line


def nested_chains():
    # A block refers both to its enclosing labels and to the next inner
    # pair. Resolve the pending ends inside out across several 64 KiB gaps.
    for i in range(48):
        yield f':left_{i} call right_{i}', f'left_{i}: call right_{i}'
        for j, reg in enumerate(REGS):
            target = f'right_{(i + j) % 48}'
            yield f'lea {reg},{target}', f'lea {reg},[rip+{target}]'
            yield f'jb {target}', f'{{disp32}} jb {target}'
        if i % 8 == 7:
            gap = 65536 + i - 24
            yield '"' + 'v' * gap + '"', f'.fill {gap}, 1, 118'
    for i in reversed(range(48)):
        yield f':right_{i} call left_{i}', f'right_{i}: call left_{i}'
        for j, reg in enumerate(REGS):
            target = f'left_{(i + j) % 48}' if j % 2 else f'right_{(i + j + 1) % 48}'
            yield f'lea {reg},{target}', f'lea {reg},[rip+{target}]'
            yield f'jge {target}', f'{{disp32}} jge {target}'


def strided_fixups():
    # A fixed 128-byte cell leaves no opportunity to hide a PC-relative
    # off-by-one behind variable instruction widths. Interleave links to
    # the same cell, immediate neighbors and targets across 32/64 KiB.
    jumps = ('jo', 'jns', 'jb', 'jae', 'je', 'jne', 'jl', 'jg')
    for i in range(640):
        yield f':cell_{i} call cell_{639-i}', f'cell_{i}: call cell_{639-i}'
        for j, delta in enumerate((0, 1, -1, 255, -256, 511, -512, 513)):
            target = f'cell_{(i + delta) % 640}'
            reg = REGS[(i + j) % len(REGS)]
            jump = jumps[(i + j) % len(jumps)]
            yield f'lea {reg},{target}', f'lea {reg},[rip+{target}]'
            yield f'{jump} {target}', f'{{disp32}} {jump} {target}'
        # 5 + 8 * (7 + 6) + 19 = 128.
        yield '"' + 'p' * 19 + '"', '.fill 19, 1, 112'


def shift_chains():
    # SAR by one has a shorter encoding. Cross each possible count with
    # forward and backward references and the low and extended registers.
    jumps = 'jo jb jae je jne jbe ja js jns jl jge jle jg'.split()
    for count in range(64):
        for i, reg in enumerate(REGS):
            n = count * 16 + i
            other = f'bit_{1023 - n}'
            yield f':bit_{n} sar {reg},{count:#x}', f'bit_{n}: sar {reg},{count}'
            yield f'lea {reg},{other}', f'lea {reg},[rip+{other}]'
            branch = f'{jumps[n % len(jumps)]} {other}'
            yield branch, '{disp32} ' + branch


def arithmetic_chains():
    # A two-register IMUL can set both REX.R and REX.B. IDIV only has
    # one explicit operand. Patch across both and cross the branch back
    # with a RIP-relative load of the mirrored block's address.
    for i, dst in enumerate(REGS):
        for j, src in enumerate(REGS):
            here, other = f'prod_{i}_{j}', f'quot_{j}_{i}'
            yield f':{here} imul {dst},{src}', f'{here}: imul {dst},{src}'
            yield f'jo {other}', f'{{disp32}} jo {other}'
            yield f'lea {src},{other}', f'lea {src},[rip+{other}]'
            yield f':quot_{i}_{j} cqo', f'quot_{i}_{j}: cqo'
            yield f'idiv {dst}', f'idiv {dst}'
            yield f'jmp {here}', f'{{disp32}} jmp {here}'


def variable_cells():
    # Forward and backward links cross changes in SIB, displacement size
    # and implicit shift counts. Use the same target for Jcc and RIP but
    # different instruction ends when resolving their displacements.
    jumps = 'jo jb jae je jne jbe ja js jns jl jge jle jg'.split()
    for k, disp in enumerate((-2**31, -129, -128, -1, 1, 127, 128, 2**31 - 1)):
        for i, reg in enumerate(REGS):
            for j, base in enumerate(REGS):
                cell = 256 * k + 16 * i + j
                target = f'cell_{2047 - cell}'
                mem = f'[{base}{disp:+}]'
                yield f':cell_{cell} add {reg},{mem}', f'cell_{cell}: add {reg},{mem}'
                branch = f'{jumps[cell % len(jumps)]} {target}'
                yield branch, '{disp32} ' + branch
                yield f'sar {reg},{cell % 64}', f'sar {reg},{cell % 64}'
                yield f'lea {base},{target}', f'lea {base},[rip+{target}]'
                yield f'call cell_{cell ^ 3}', f'call cell_{cell ^ 3}'


def product_links():
    # The same RIP target has three users with different instruction
    # ends. Vary the intervening length with SIB, shift and ALU forms.
    jumps = 'jo jb jae je jne jbe ja js jns jl jge jle jg'.split()
    for count in range(64):
        for i, reg in enumerate(REGS):
            k = 16 * count + i
            target = f'mix_{k ^ 1023}'
            src = REGS[(i + count) % len(REGS)]
            base = ('rsp', 'r12', 'rbp', 'r13')[(count + i) % 4]
            disp = (-129, -128, 127, 128)[(count // 4 + i) % 4]
            yield f':mix_{k} imul {reg},{src}', f'mix_{k}: imul {reg},{src}'
            jump = f'{jumps[k % len(jumps)]} {target}'
            yield jump, '{disp32} ' + jump
            op = 'sar' if count == 1 else ('shl', 'shr')[i % 2]
            yield f'{op} {reg},{count:#x}', f'{op} {reg},{count}'
            yield f'lea {src},{target}', f'lea {src},[rip+{target}]'
            yield f'xor {reg},[{base}{disp:+#x}]', f'xor {reg},[{base}{disp:+}]'
            yield 'cqo', 'cqo'
            yield f'idiv {src}', f'idiv {src}'
            yield f'call {target}', f'call {target}'


def quotient_links():
    # Link six bands of 256 register pairs. The branch skips to the
    # opposite half, LEA crosses one band, and CALL transposes a pair.
    # Only compare encodings, since no divisor values are supplied here.
    jumps = 'jo jb jae je jne jbe ja js jns jl jge jle jg'.split()
    for band, disp in enumerate((-65537, -129, -128, 127, 128, 65537)):
        for i, dst in enumerate(REGS):
            for j, src in enumerate(REGS):
                k = 256 * band + 16 * i + j
                pair = f'q_{256 * band + 16 * j + i}'
                target = f'q_{(k + 256) % 1536}'
                base = ('rsp', 'rbp', 'r12', 'r13')[(i + j + band) % 4]
                yield f':q_{k} cqo', f'q_{k}: cqo'
                yield f'idiv {src}', f'idiv {src}'
                yield f'lea {dst},{target}', f'lea {dst},[rip+{target}]'
                count = (16 * i + j + band) % 64
                op = 'sar' if count == 1 else ('shr', 'shl')[(i + j) % 2]
                yield f'{op} {src},{count:#x}', f'{op} {src},{count}'
                yield f'imul {dst},{src}', f'imul {dst},{src}'
                yield f'cmp [{base}{disp:+#x}],{dst}', f'cmp [{base}{disp:+}],{dst}'
                jump = f'{jumps[k % len(jumps)]} q_{(k + 768) % 1536}'
                yield jump, '{disp32} ' + jump
                yield f'call {pair}', f'call {pair}'


def byte_links():
    # Pair each byte store with a zero-extending load. Reference the
    # store from the mirrored cell, the load from a neighbor and both
    # from the same cell. Their distances differ by the variable width
    # of a store, including the neutral REX for low bytes on old bases.
    jumps = 'jo jb jae je jne jbe ja js jns jl jge jle jg'.split()
    for band, disp in enumerate((-129, -128, 127, 128)):
        for i, reg in enumerate(REGS):
            for j, base in enumerate(REGS):
                n = 256 * band + 16 * i + j
                here, other = f'store_{n}', f'load_{n}'
                rex = 'rex ' if i < 4 and j < 8 else ''
                seed, gas = f'[{base}{disp:+#x}]', f'[{base}{disp:+}]'
                yield f':{here} movb {seed},{reg}', f'{here}: {rex}mov {gas},{LOW[i]}'
                yield f':{other} movb {reg},{seed}', f'{other}: movzx {reg},byte ptr {gas}'
                yield f'lea {reg},{here}', f'lea {reg},[rip+{here}]'
                yield f'lea {base},{other}', f'lea {base},[rip+{other}]'
                count = (i + 16 * band) % 64
                yield f'sar {reg},{count}', f'sar {reg},{count}'
                yield f'imul {reg},{base}', f'imul {reg},{base}'
                jump = f'{jumps[n % len(jumps)]} store_{1023 - n}'
                yield jump, '{disp32} ' + jump
                yield 'cqo', 'cqo'
                yield f'idiv {base}', f'idiv {base}'
                call = f'call load_{n ^ 1}'
                yield call, call


def compare_links():
    # Link both ends of each comparison to another register pair.
    # The near branch and LEA must agree on the end label even when
    # the memory operand gains a SIB or grows from disp8 to disp32.
    jumps = 'jo jb jae je jne jbe ja js jns jl jge jle jg'.split()
    for band, disp in enumerate((-129, -128, 127, 128)):
        for i, reg in enumerate(REGS):
            for j, base in enumerate(REGS):
                n = 256 * band + 16 * i + j
                other = (n + 257) % 1024
                seed, gas = f'[{base}{disp:+#x}]', f'[{base}{disp:+}]'
                yield f':start_{n} cmp {seed},{reg}', f'start_{n}: cmp {gas},{reg}'
                jump = f'{jumps[n % len(jumps)]} end_{other}'
                yield f':end_{n} {jump}', f'end_{n}: {{disp32}} {jump}'
                yield f'lea {reg},end_{other}', f'lea {reg},[rip+end_{other}]'
                count = 16 * band + j
                op = 'sar' if count == 1 else ('shl', 'shr')[i % 2]
                yield f'{op} {reg},{count:#x}', f'{op} {reg},{count}'
                yield f'imul {base},{reg}', f'imul {base},{reg}'
                yield 'cqo', 'cqo'
                yield f'idiv {reg}', f'idiv {reg}'
                call = f'call start_{other}'
                yield call, call


def width_links():
    # Bracket an ALU immediate with two labels. LEA and Jcc target
    # opposite ends of the same immediate in a band of the other width.
    # Vary the memory displacement independently and cross the register
    # banks on CALL. Use TEST for RAX to avoid GAS's short accumulator form.
    edges = (-129, -128, 127, 128)
    jumps = 'jo jb jae je jne jbe ja js jns jl jge jle jg'.split()
    for band, imm in enumerate(edges):
        for i, reg in enumerate(REGS):
            for j, base in enumerate(REGS):
                n = 256 * band + 16 * i + j
                other = n ^ 512
                op = 'test' if i == 0 else 'sub'
                yield f':imm_{n} {op} {reg},{imm:#x}', f'imm_{n}: {op} {reg},{imm}'
                disp = edges[(i + j) % 4]
                yield f':mem_{n} or [{base}{disp:+#x}],{reg}', f'mem_{n}: or [{base}{disp:+}],{reg}'
                yield f'lea {reg},imm_{other}', f'lea {reg},[rip+imm_{other}]'
                count = 16 * band + i
                yield f'sar {base},{count:#x}', f'sar {base},{count}'
                yield f'imul {reg},{base}', f'imul {reg},{base}'
                jump = f'{jumps[n % len(jumps)]} mem_{other}'
                yield jump, '{disp32} ' + jump
                yield 'cqo', 'cqo'
                yield f'idiv {base}', f'idiv {base}'
                call = f'call imm_{n ^ 255}'
                yield call, call


def direction_links():
    # The labels mark a register-first operation and its memory-first
    # counterpart. The second base toggles between neighboring ModRM
    # fields, gaining or losing a SIB on SP/BP and R12/R13. Swap the
    # displacement widths on the opposite side of each pair of bands.
    edges = (-129, -128, 127, 128)
    jumps = 'jo jb jae je jne jbe ja js jns jl jge jle jg'.split()
    for band, disp in enumerate(edges):
        for i, reg in enumerate(REGS):
            for j, base in enumerate(REGS):
                n = 256 * band + 16 * i + j
                op = ALU[(i + j + band) % len(ALU)]
                load = f'{op} {reg},[{base}{disp:+}]'
                store = f'{op} [{REGS[j ^ 1]}{edges[band ^ 1]:+}],{reg}'
                yield f':read_{n} {load}', f'read_{n}: {load}'
                yield f':write_{n} {store}', f'write_{n}: {store}'
                other = n ^ 257
                yield f'lea {base},read_{other}', f'lea {base},[rip+read_{other}]'
                yield f'lea {reg},write_{other}', f'lea {reg},[rip+write_{other}]'
                yield f'cmp {base},{reg}', f'cmp {base},{reg}'
                jump = f'{jumps[n % len(jumps)]} read_{other}'
                yield jump, '{disp32} ' + jump
                call = f'call write_{other}'
                yield call, call
                yield 'ret', 'ret'


def constant_links():
    # Reference both ends of a MOV across the signed and unsigned imm32
    # limits. A register can gain a REX prefix independently of whether
    # the move needs a full imm64. Visit register pairs in reverse order
    # across each boundary so the same block contains both fixup senses.
    limits = (-2**31 - 1, -2**31, 2**32 - 1, 2**32)
    jumps = 'jo jb jae je jne jbe ja js jns jl jge jle jg'.split()
    for band, value in enumerate(limits):
        for i, reg in enumerate(REGS):
            dest = DWORD[i] if 0 <= value < 2**32 else reg
            for j, base in enumerate(REGS):
                n = 256 * band + 16 * i + j
                other = n ^ 511
                yield f':value_{n} mov {reg},{value:#x}', f'value_{n}: mov {dest},{value}'
                disp = (-129, -128, 127, 128)[j % 4]
                test = f'test [{base}{disp:+}],{reg}'
                yield f':after_{n} {test}', f'after_{n}: {test}'
                yield f'lea {reg},value_{other}', f'lea {reg},[rip+value_{other}]'
                yield f'lea {base},after_{other}', f'lea {base},[rip+after_{other}]'
                jump = f'{jumps[n % len(jumps)]} after_{other}'
                yield jump, '{disp32} ' + jump
                call = f'call value_{other}'
                yield call, call
                yield 'ret', 'ret'


def stack_links():
    # Link to both sides of a memory operand. Toggle the register
    # banks on both stack instructions and cross the short displacement
    # boundary at the same time, in each direction.
    jumps = 'jo jb jae je jne jbe ja js jns jl jge jle jg'.split()
    for band, disp in enumerate((-129, -128, 127, 128)):
        for i, reg in enumerate(REGS):
            for j, base in enumerate(REGS):
                n = 256 * band + 16 * i + j
                # Flip both register banks and the low bit of the band
                # to pair each forward reference with a backward one.
                other = n ^ 0x188
                yield f':save_{n} push {reg}', f'save_{n}: push {reg}'
                load = f'mov {reg},[{base}{disp:+}]'
                yield load, load
                yield f':take_{n} pop {base}', f'take_{n}: pop {base}'
                yield f'lea {base},save_{other}', f'lea {base},[rip+save_{other}]'
                yield f'lea {reg},take_{other}', f'lea {reg},[rip+take_{other}]'
                jump = f'{jumps[n % len(jumps)]} save_{other}'
                yield jump, '{disp32} ' + jump
                call = f'call take_{other}'
                yield call, call
                yield 'ret', 'ret'


def payload_links():
    # Bracket inline data with labels. The width of the data and
    # the displacement of the following store change independently.
    # Transpose register pairs across bands so LEA, Jcc and CALL all
    # reference the same resume address with different relative bases.
    widths = (('db', '.byte', 8), ('dd', '.long', 32), ('dq', '.quad', 64))
    jumps = 'jo jb jae je jne jbe ja js jns jl jge jle jg'.split()
    for band, (seed, gas, bits) in enumerate(widths):
        for i, reg in enumerate(REGS):
            for j, base in enumerate(REGS):
                n = 256 * band + 16 * i + j
                other = 256 * ((band + 1) % 3) + 16 * j + i
                value = (i * 16 + j) - 128
                raw = value & ((1 << bits) - 1)
                yield f':data_{n} {seed} {raw:#x}', f'data_{n}: {gas} {value}'
                disp = (-129, -128, 127, 128)[(i + j + band) % 4]
                store = f'mov [{base}{disp:+}],{reg}'
                yield f':resume_{n} {store}', f'resume_{n}: {store}'
                yield f'lea {reg},data_{other}', f'lea {reg},[rip+data_{other}]'
                yield f'lea {base},resume_{other}', f'lea {base},[rip+resume_{other}]'
                jump = f'{jumps[n % len(jumps)]} resume_{other}'
                yield jump, '{disp32} ' + jump
                call = f'call resume_{other}'
                yield call, call
                yield 'ret', 'ret'


def byte_access_links():
    # Fix up both sides of a byte load and store. Across the link,
    # change the base register bank and cross a displacement boundary.
    # One LEA points at the load and the other just past its store.
    edges = (-129, -128, 127, 128)
    jumps = 'jo jb jae je jne jbe ja js jns jl jge jle jg'.split()
    for band, disp in enumerate(edges):
        for i, reg in enumerate(REGS):
            for j, base in enumerate(REGS):
                n = 256 * band + 16 * i + j
                other = n ^ 0x108
                src = f'[{base}{disp:+}]'
                dst = f'[{base}{edges[band ^ 1]:+}]'
                rex = 'rex ' if i < 4 and j < 8 else ''
                yield f':get_{n} movb {reg},{src}', f'get_{n}: movzx {reg},byte ptr {src}'
                yield f'movb {dst},{reg}', f'{rex}mov {dst},{LOW[i]}'
                lea = f'lea {reg},get_{other}'
                gas = f'lea {reg},[rip+get_{other}]'
                yield f':past_{n} {lea}', f'past_{n}: {gas}'
                yield f'lea {base},past_{other}', f'lea {base},[rip+past_{other}]'
                jump = f'{jumps[n % len(jumps)]} get_{other}'
                yield jump, '{disp32} ' + jump
                call = f'call past_{other}'
                yield call, call
                yield 'ret', 'ret'


def word_boundary_links():
    # Label both the move and the data word that follows it. Changing
    # the immediate width changes the distance between the labels.
    values = (-2**31, 2**31, 2**32 - 1, 2**32)
    for band, value in enumerate(values):
        for i, reg in enumerate(REGS):
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                # Flip both register banks and the low bit of the band
                # to pair each forward reference with a backward one.
                other = n ^ 0x188
                target = DWORD[i] if 0 <= value < 2**32 else reg
                yield f':imm_{n} mov {reg},{value:#x}', f'imm_{n}: mov {target},{value}'
                yield f':word_{n} dq {value}', f'word_{n}: .quad {value}'
                yield f'lea {dst},imm_{other}', f'lea {dst},[rip+imm_{other}]'
                yield f'lea {reg},word_{other}', f'lea {reg},[rip+word_{other}]'
                call = f'call imm_{other}'
                yield call, call
                branch = f'jne word_{other}'
                yield branch, '{disp32} ' + branch
                yield 'ret', 'ret'


def alias_links():
    # Two labels share an address but have separate forward fixup
    # chains. Pair opposite register banks across the short/long
    # displacement boundary. Both chains also have backward users.
    for band, disp in enumerate((-129, -128, 127, 128)):
        for i, reg in enumerate(REGS):
            for j, base in enumerate(REGS):
                n = band * 256 + i * 16 + j
                other = n ^ 0x188
                load = f'mov {reg},[{base}{disp:+}]'
                yield f':left_{n} :right_{n} {load}', f'left_{n}: right_{n}: {load}'
                yield f'lea {reg},left_{other}', f'lea {reg},[rip+left_{other}]'
                yield f'lea {base},right_{other}', f'lea {base},[rip+right_{other}]'
                call = f'call left_{other}'
                yield call, call
                jump = f'je right_{other}'
                yield jump, '{disp32} ' + jump
                yield 'ret', 'ret'


def extension_links():
    # Two moves have the same low dword. Only the second can use a
    # sign- or zero-extending encoding. Pair opposite signs and register
    # banks so each link crosses a change in the second move's length.
    for band, value in enumerate((-2**31, -1, 0, 2**31 - 1)):
        wide = (1 << 32) | (value & 0xffffffff)
        for i, reg in enumerate(REGS):
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                other = n ^ 0x288
                target = dst if value < 0 else DWORD[j]
                yield f':wide_{n} mov {reg},{wide:#x}', f'wide_{n}: movabs {reg},{wide}'
                yield f':low_{n} mov {dst},{value}', f'low_{n}: mov {target},{value}'
                yield f'lea {dst},wide_{other}', f'lea {dst},[rip+wide_{other}]'
                yield f'lea {reg},low_{other}', f'lea {reg},[rip+low_{other}]'
                call = f'call low_{other}'
                yield call, call
                jump = f'jb wide_{other}'
                yield jump, '{disp32} ' + jump
                yield 'ret', 'ret'


def adjacent_links():
    # Each cell refers to a load in another cell and branches to the
    # move immediately after it. Paired loads use different displacement
    # widths. Also call the preceding load, wrapping at the first cell.
    for band, disp in enumerate((-129, -128, 127, 128)):
        for i, reg in enumerate(REGS):
            for j, base in enumerate(REGS):
                n = band * 256 + i * 16 + j
                other = n ^ 0x188
                yield f'lea {reg},addr_{other}', f'lea {reg},[rip+addr_{other}]'
                load = f'mov {reg},[{base}{disp:+}]'
                yield f':addr_{n} {load}', f'addr_{n}: {load}'
                value = -(n + 1) << 32
                yield f':next_{n} mov {base},{value}', f'next_{n}: movabs {base},{value}'
                branch = f'jns next_{other}'
                yield branch, '{disp32} ' + branch
                call = f'call addr_{(n - 1) % 1024}'
                yield call, call
                yield f'lea {base},next_{other}', f'lea {base},[rip+next_{other}]'
                yield 'ret', 'ret'


def padded_links():
    # The first branch skips exactly the payload, including the carry
    # out of its lowest displacement byte at 256. Other cells also
    # reference both labels across a change in payload size.
    for band, gap in enumerate((127, 128, 255, 256)):
        for i, reg in enumerate(REGS):
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                other = n ^ 0x188
                yield f':skip_{n} jl hit_{n}', f'skip_{n}: {{disp32}} jl hit_{n}'
                yield '"' + 'q' * gap + '"', f'.fill {gap}, 1, 113'
                test = f'test {reg},{dst}'
                yield f':hit_{n} {test}', f'hit_{n}: {test}'
                yield f'lea {reg},skip_{other}', f'lea {reg},[rip+skip_{other}]'
                yield f'lea {dst},hit_{other}', f'lea {dst},[rip+hit_{other}]'
                call = f'call hit_{other}'
                yield call, call
                jump = f'jg skip_{other}'
                yield jump, '{disp32} ' + jump
                yield 'ret', 'ret'


def backward_links():
    # A near conditional branch takes six bytes. Cross both negative
    # displacement boundaries measured from the end of the branch.
    # Link to adjacent bands so each target is also used at a distance.
    for band, distance in enumerate((128, 129, 256, 257)):
        gap = distance - 6
        for i, reg in enumerate(REGS):
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                other = (n + 257) % 1024
                yield f':pad_{n} "' + 'z' * gap + '"', f'pad_{n}: .fill {gap},1,122'
                yield f'jns pad_{n}', f'{{disp32}} jns pad_{n}'
                yield f':done_{n} cmp {reg},{dst}', f'done_{n}: cmp {reg},{dst}'
                yield f'lea {dst},pad_{other}', f'lea {dst},[rip+pad_{other}]'
                yield f'lea {reg},done_{other}', f'lea {reg},[rip+done_{other}]'
                call = f'call done_{other}'
                yield call, call
                jump = f'jo pad_{other}'
                yield jump, '{disp32} ' + jump
                yield 'ret', 'ret'


def lea_gap_links():
    # A RIP-relative LEA takes seven bytes. Put its target just across
    # a signed-byte boundary, then link bands with opposite directions.
    for band, delta in enumerate((-129, -128, 127, 128)):
        gap = -delta - 7 if delta < 0 else delta
        for i, reg in enumerate(REGS):
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                other = n ^ 0x388
                pad = '"' + 'r' * gap + '"'
                if delta < 0:
                    yield f':base_{n} {pad}', f'base_{n}: .fill {gap},1,114'
                    yield f'lea {reg},base_{n}', f'lea {reg},[rip+base_{n}]'
                else:
                    yield f':base_{n} lea {reg},end_{n}', f'base_{n}: lea {reg},[rip+end_{n}]'
                    yield pad, f'.fill {gap},1,114'
                test = f'test {reg},{dst}'
                yield f':end_{n} {test}', f'end_{n}: {test}'
                yield f'lea {dst},base_{other}', f'lea {dst},[rip+base_{other}]'
                call = f'call end_{other}'
                yield call, call
                jump = f'jne base_{other}'
                yield jump, '{disp32} ' + jump
                yield 'ret', 'ret'


def call_gap_links():
    # Calls bracket a payload. The forward distance equals its size,
    # but the backward distance includes the five bytes of the call.
    # Exercise both sides of -128 and +127, then link the same labels
    # from a different band and the opposite register bank.
    for band, gap in enumerate((123, 124, 127, 128)):
        for i, reg in enumerate(REGS):
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                other = n ^ 0x288
                call = f'call after_{n}'
                yield call, call
                pad = '"' + 't' * gap + '"'
                yield f':data_{n} {pad}', f'data_{n}: .fill {gap},1,116'
                yield f':after_{n} call data_{n}', f'after_{n}: call data_{n}'
                yield f'lea {reg},data_{other}', f'lea {reg},[rip+data_{other}]'
                yield f'lea {dst},after_{other}', f'lea {dst},[rip+after_{other}]'
                branch = f'jl after_{other}'
                yield branch, '{disp32} ' + branch
                yield 'ret', 'ret'


def jump_gap_links():
    # Force both conditional jumps to six bytes. The forward displacement
    # is the gap, while the backward one is -(gap + 6). Check the rel8
    # limits and the first values outside, then reuse both targets in
    # calls and RIP-relative loads of their addresses across bands.
    for band, gap in enumerate((122, 123, 127, 128)):
        for i, reg in enumerate(REGS):
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                other = n ^ 0x188
                yield f'jo after_{n}', f'{{disp32}} jo after_{n}'
                pad = '"' + 'u' * gap + '"'
                yield f':data_{n} {pad}', f'data_{n}: .fill {gap},1,117'
                yield f':after_{n} jns data_{n}', f'after_{n}: {{disp32}} jns data_{n}'
                yield f'lea {reg},after_{other}', f'lea {reg},[rip+after_{other}]'
                yield f'lea {dst},data_{other}', f'lea {dst},[rip+data_{other}]'
                call = f'call after_{other}'
                yield call, call
                yield 'ret', 'ret'


def word_gap_links():
    # Bracket each payload with calls. The backward distance includes
    # five instruction bytes. Straddle the signed and unsigned word
    # limits in both directions, then link across the two sets of bands.
    gaps = (32763, 32764, 32767, 32768, 65531, 65532, 65535, 65536)
    for band, gap in enumerate(gaps):
        call = f'call tail_{band}'
        yield call, call
        pad = '"' + 'w' * gap + '"'
        yield f':blob_{band} {pad}', f'blob_{band}: .fill {gap},1,119'
        yield f':tail_{band} call blob_{band}', f'tail_{band}: call blob_{band}'
        for i, reg in enumerate(REGS):
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                other = n ^ 0x488
                start = f'blob_{band ^ 4}'
                yield f':ref_{n} lea {reg},{start}', f'ref_{n}: lea {reg},[rip+{start}]'
                yield f'lea {dst},tail_{band}', f'lea {dst},[rip+tail_{band}]'
                jump = f'jne ref_{other}'
                yield jump, jump
                call = f'call ref_{other}'
                yield call, call
                yield 'ret', 'ret'


def conditional_gap_links():
    # Six-byte conditional branches put the backward signed-word edge
    # six bytes before the forward one. Cross the same boundaries with
    # RIP-relative addresses and interleaved branches in separate bands.
    gaps = (32762, 32763, 32767, 32768, 65530, 65531, 65535, 65536)
    for band, gap in enumerate(gaps):
        yield f'jle end_{band}', f'jle end_{band}'
        pad = '"' + 'c' * gap + '"'
        yield f':body_{band} {pad}', f'body_{band}: .fill {gap},1,99'
        jump = f'jg body_{band}'
        yield f':end_{band} {jump}', f'end_{band}: {jump}'
        for i, reg in enumerate(REGS):
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                body = f'body_{band ^ 2}'
                tail = f'end_{band ^ 4}'
                yield f':cell_{n} lea {reg},{body}', f'cell_{n}: lea {reg},[rip+{body}]'
                yield f'lea {dst},{tail}', f'lea {dst},[rip+{tail}]'
                less = f'jl cell_{n ^ 0x52a}'
                above = f'jae cell_{n ^ 0x331}'
                yield less, less
                yield above, above


def address_gap_links():
    # A backwards RIP-relative LEA includes its own seven bytes in
    # the distance. Straddle both word boundaries, then cross bands
    # with calls and branches between variable-width stack operands.
    gaps = (32761, 32762, 32767, 32768, 65529, 65530, 65535, 65536)
    for band, gap in enumerate(gaps):
        yield f'lea rcx,end_{band}', f'lea rcx,[rip+end_{band}]'
        pad = '"' + 'r' * gap + '"'
        yield f':body_{band} {pad}', f'body_{band}: .fill {gap},1,114'
        yield f':end_{band} lea r9,body_{band}', f'end_{band}: lea r9,[rip+body_{band}]'
        for i, reg in enumerate(REGS):
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                body = f'body_{band ^ 1}'
                tail = f'end_{band ^ 4}'
                yield f':cell_{n} push {reg}', f'cell_{n}: push {reg}'
                yield f'lea {reg},{body}', f'lea {reg},[rip+{body}]'
                call = f'call cell_{n ^ 0x488}'
                yield call, call
                yield f'lea {dst},{tail}', f'lea {dst},[rip+{tail}]'
                jump = f'jbe cell_{n ^ 0x233}'
                yield jump, jump
                yield f'pop {dst}', f'pop {dst}'


def stack_gap_links():
    # A PUSH and POP add two to four bytes to the gap depending on
    # the register banks. This puts the backward CALL on either side
    # of -128 and the forward JMP on either side of +127 without
    # changing the padding. Always request a near JMP from GAS.
    for band, gap in enumerate((119, 120, 124, 125)):
        pad = '"' + 's' * gap + '"'
        for i, reg in enumerate(REGS):
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                other = n ^ 0x388
                yield f'jmp tail_{n}', f'{{disp32}} jmp tail_{n}'
                yield f':head_{n} push {reg}', f'head_{n}: push {reg}'
                yield pad, f'.fill {gap},1,115'
                yield f'pop {dst}', f'pop {dst}'
                yield f':tail_{n} call head_{n}', f'tail_{n}: call head_{n}'
                yield f'lea {reg},tail_{other}', f'lea {reg},[rip+tail_{other}]'
                yield f'lea {dst},head_{other}', f'lea {dst},[rip+head_{other}]'
                jump = f'js head_{other}'
                yield jump, jump


def memory_gap_links():
    # An extra SIB byte takes the backward call from -128 to -129
    # or the forward branch from 127 to 128. Cross the same gaps with
    # disp32 loads, three bytes longer than their disp8 neighbors.
    for band, disp in enumerate((-129, -128, 127, 128)):
        for edge, gap in enumerate((119, 123)):
            pad = '"' + 'm' * gap + '"'
            for i, base in enumerate(REGS):
                for j, dst in enumerate(REGS):
                    n = band * 512 + edge * 256 + i * 16 + j
                    other = n ^ 0x788
                    load = f'mov {dst},[{base}{disp:+}]'
                    yield f'jbe tail_{n}', f'{{disp32}} jbe tail_{n}'
                    yield f':head_{n} {load}', f'head_{n}: {load}'
                    yield pad, f'.fill {gap},1,109'
                    yield f':tail_{n} call head_{n}', f'tail_{n}: call head_{n}'
                    yield f'lea {base},tail_{other}', f'lea {base},[rip+tail_{other}]'
                    jump = f'jne head_{other}'
                    yield jump, jump


def immediate_gap_links():
    # The same MOV takes five, six, seven or ten bytes. A 121-byte
    # gap puts the forward branch at 126, 127, 128 or 131. Shorten
    # the gap by six to put the backward LEA at -127, -128 or beyond.
    values = (-2**31 - 1, -2**31, -1, 0, 2**31, 2**32 - 1, 2**32, 2**63 - 1)
    for band, value in enumerate(values):
        for i, reg in enumerate(REGS):
            target = DWORD[i] if 0 <= value < 2**32 else reg
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                other = n ^ 0x588
                gap = 115 if j & 1 else 121
                yield f'je end_{n}', f'{{disp32}} je end_{n}'
                yield f':mov_{n} mov {reg},{value}', f'mov_{n}: mov {target},{value}'
                yield '"' + 'v' * gap + '"', f'.fill {gap},1,118'
                yield f':end_{n} lea {dst},mov_{n}', f'end_{n}: lea {dst},[rip+mov_{n}]'
                call = f'call end_{other}'
                yield call, call
                jump = f'jb mov_{other}'
                yield jump, jump


def shift_gap_links():
    # SAR by one saves one byte, putting the branch at 127 instead
    # of 128. With shorter gaps the backward LEA reaches -127 through
    # -129. Pair distant cells across both count and register changes.
    for band, count in enumerate((1, 0, 2, 3, 7, 31, 32, 63)):
        for i, reg in enumerate(REGS):
            for j, dst in enumerate(REGS):
                n = band * 256 + i * 16 + j
                other = n ^ 0x389
                gap = (124, 118, 124, 117)[j % 4]
                yield f'jne end_{n}', f'{{disp32}} jne end_{n}'
                shift = f'sar {reg},{count}'
                yield f':bit_{n} {shift}', f'bit_{n}: {shift}'
                yield '"' + 's' * gap + '"', f'.fill {gap},1,115'
                yield f':end_{n} lea {dst},bit_{n}', f'end_{n}: lea {dst},[rip+bit_{n}]'
                call = f'call bit_{other}'
                yield call, call
                jump = f'jns end_{other}'
                yield jump, jump


def byte_gap_links():
    # MOVZX needs an extra opcode byte, and RSP and R12 need a SIB.
    # Offset the three-byte difference between disp8 and disp32 to
    # land at 127..129 for JA or -127..-129 for the backward LEA.
    for band, disp in enumerate((-129, -128, 127, 128)):
        for load in range(2):
            for i, base in enumerate(REGS):
                mem = f'[{base}{disp:+}]'
                for j, reg in enumerate(REGS):
                    n = band * 512 + load * 256 + i * 16 + j
                    other = n ^ 0x6cd
                    gap = (116 if j & 1 else 123) - (0 if -128 <= disp < 128 else 3)
                    yield f'ja tail_{n}', f'{{disp32}} ja tail_{n}'
                    if load:
                        op, gas = f'movb {reg},{mem}', f'movzx {reg},byte ptr {mem}'
                    else:
                        rex = 'rex ' if j < 4 and i < 8 else ''
                        op, gas = f'movb {mem},{reg}', f'{rex}mov {mem},{LOW[j]}'
                    yield f':byte_{n} {op}', f'byte_{n}: {gas}'
                    yield '"' + 'b' * gap + '"', f'.fill {gap},1,98'
                    yield f':tail_{n} lea {reg},byte_{n}', f'tail_{n}: lea {reg},[rip+byte_{n}]'
                    call = f'call byte_{other}'
                    yield call, call
                    jump = f'jle tail_{other}'
                    yield jump, jump


def flag_gap_links():
    # Let just the SIB byte push a forward LEA from 127 to 128 or
    # a backward JNE from -128 to -129. Keep the TEST operand widths
    # independent of the local gap and cross bands in both directions.
    for band, disp in enumerate((-32768, -1, 1, 32767)):
        for edge, distance in enumerate((122, 127)):
            gap = distance - (4 if -128 <= disp < 128 else 7)
            for i, base in enumerate(REGS):
                for j, reg in enumerate(REGS):
                    n = band * 512 + edge * 256 + i * 16 + j
                    other = n ^ 0x5b6
                    mem = f'[{base}{disp:+}]'
                    yield f'lea {reg},tail_{n}', f'lea {reg},[rip+tail_{n}]'
                    yield f':head_{n} test {mem},{reg}', f'head_{n}: test {reg},{mem}'
                    yield '"' + 't' * gap + '"', f'.fill {gap},1,116'
                    yield f':tail_{n} jne head_{n}', f'tail_{n}: {{disp32}} jne head_{n}'
                    call = f'call tail_{other}'
                    yield call, call
                    yield f'lea {base},head_{other}', f'lea {base},[rip+head_{other}]'


def xor_gap_links():
    # Mix both directions of memory XOR. Keep the two signed branch
    # limits one SIB byte away and pair each cell with another that
    # changes register bank, displacement size and operand order.
    for band, disp in enumerate((-257, -64, 64, 257)):
        for store in range(2):
            for i, base in enumerate(REGS):
                mem = f'[{base}{disp:+}]'
                for j, reg in enumerate(REGS):
                    n = band * 512 + store * 256 + i * 16 + j
                    other = n ^ 0x38b
                    gap = (122 if j & 1 else 127) - (4 if -128 <= disp < 128 else 7)
                    op = f'xor {mem},{reg}' if store else f'xor {reg},{mem}'
                    yield f'jns out_{n}', f'{{disp32}} jns out_{n}'
                    yield f':mix_{n} {op}', f'mix_{n}: {op}'
                    yield '"' + 'x' * gap + '"', f'.fill {gap},1,120'
                    yield f':out_{n} jbe mix_{n}', f'out_{n}: {{disp32}} jbe mix_{n}'
                    call = f'call mix_{other}'
                    yield call, call
                    yield f'lea {reg},out_{other}', f'lea {reg},[rip+out_{other}]'


def subtraction_gap_links():
    # The forward branch skips the pad and SUB, while the backward
    # call spans five more bytes. A SIB takes one of these distances
    # just outside rel8. Link each cell to the opposite operand order,
    # register banks and displacement width in another band.
    for band, disp in enumerate((-129, -128, 127, 128)):
        for store in range(2):
            for i, base in enumerate(REGS):
                mem = f'[{base}{disp:+}]'
                for j, reg in enumerate(REGS):
                    n = band * 512 + store * 256 + i * 16 + j
                    other = n ^ 0x5cb
                    gap = (123 if j & 1 else 127) - (4 if -128 <= disp < 128 else 7)
                    pad = '"' + 's' * gap + '"'
                    op = f'sub {mem},{reg}' if store else f'sub {reg},{mem}'
                    yield f'jge end_{n}', f'{{disp32}} jge end_{n}'
                    yield f':start_{n} {pad}', f'start_{n}: .fill {gap},1,115'
                    yield op, op
                    yield f':end_{n} call start_{n}', f'end_{n}: call start_{n}'
                    yield f'lea {base},start_{other}', f'lea {base},[rip+start_{other}]'
                    yield f'jl end_{other}', f'{{disp32}} jl end_{other}'


def branches():
    # GAS normally relaxes short branches. Force rel32 at and on either
    # side of the rel8 boundary; also compare unforced long branches below.
    jumps = 'jmp jo jb jae je jne jbe ja js jns jl jge jle jg call'.split()
    for i, op in enumerate(jumps):
        for gap in (0, 1, 122, 123, 127, 128, 129, 256):
            here, far = f'here_{i}_{gap}', f'far_{i}_{gap}'
            force = '{disp32} ' if op != 'call' and gap < 128 else ''
            yield f':{here} {op} {far}', f'{here}: {force}{op} {far}'
            if gap:
                yield '"' + 'z' * gap + '"', f'.fill {gap}, 1, 122'
            yield f':{far} {op} {here}', f'{far}: {force}{op} {here}'
    for reg in REGS:
        for label in ('here_0_0', 'finish'):
            yield f'lea {reg}, {label}', f'lea {reg}, [rip+{label}]'
    yield ':finish ret', 'finish: ret'
    for gap in (1, 120, 121, 122, 127, 128, 255, 256, 32767, 32768):
        head, tail = f'head_{gap}', f'tail_{gap}'
        for reg in REGS:
            yield f'lea {reg}, {tail}', f'lea {reg}, [rip+{tail}]'
        yield f':{head} "' + 'A' * gap + '"', f'{head}: .fill {gap}, 1, 65'
        yield f':{tail} ret', f'{tail}: ret'
        for reg in REGS:
            yield f'lea {reg}, {head}', f'lea {reg}, [rip+{head}]'


def cross_check(asm, pairs):
    source, reference = zip(*pairs, strict=True)
    data = '\n'.join(source).encode()
    assert len(data) <= 2**20
    expected = elf(assemble(asm.parent, '\n'.join(reference)))
    actual = run(asm, data)
    if actual != expected:
        # Ignore the file size fields when finding the first bad encoding.
        common = min(len(actual), len(expected))
        pos = next((i for i in range(120, common) if actual[i] != expected[i]), common)
        raise AssertionError((pos - 120, actual[pos:pos+16].hex(), expected[pos:pos+16].hex()))
    return len(source)


def cross_independent(asm, pairs):
    # Keep the input under asm0's 1 MiB limit. Never split a block of
    # labels and references this way, only independent instructions.
    count = 0
    while block := list(islice(pairs, 16384)):
        count += cross_check(asm, block)
    return count


def outside_seed():
    """Real x86 forms that asm0 deliberately does not accept."""
    for i, reg in enumerate(REGS):
        for aliases in (LOW, WORD, DWORD):
            yield f'mov {aliases[i]}, {aliases[15 - i]}'
            yield f'add {aliases[i]}, 7'
        for op in ('rol', 'ror', 'rcl', 'rcr', 'bt', 'btr', 'bts', 'btc'):
            yield f'{op} {reg}, 7'
        for op in ('movsx', 'movzx'):
            yield f'{op} {reg}, {LOW[15 - i]}'
            yield f'{op} {reg}, word ptr [{reg}+2]'
        for op in ('bswap', 'mul'):
            yield f'{op} {reg}'
        for alias in (LOW[i], WORD[i], DWORD[i]):
            yield f'mov {alias}, [{reg}-128]'
            yield f'test [{reg}+128], {alias}'
        yield f'div {reg}'
        yield f'imul {reg}, {reg}, 17'
        yield f'shl {reg}, cl'
        for scale in (1, 2, 4, 8):
            yield f'mov {reg}, [{reg}+rdx*{scale}+128]'
        for cc in 'o no b ae e ne be a s ns p np l ge le g'.split():
            yield f'cmov{cc} {reg}, {REGS[15 - i]}'
            yield f'set{cc} {LOW[i]}'

    # GNU as accepts these register widths, shift counts and memory
    # sources. asm0 supports only its own whole-register dialect.
    for i, base in enumerate(REGS):
        for disp in (-129, -128, 127, 128):
            mem = f'[{base}{disp:+}]'
            for width in (WORD, DWORD, REGS):
                reg = width[15 - i]
                for cc in 'o no b ae e ne be a s ns p np l ge le g'.split():
                    yield f'cmov{cc} {reg},{mem}'
                for op in ('bt', 'btc', 'btr', 'bts'):
                    yield f'{op} {mem},{reg}'
            for width in ('byte', 'word', 'dword', 'qword'):
                for op in ('shl', 'shr', 'sar'):
                    yield f'{op} {width} ptr {mem},cl'

            # Unary multiplication and division require a width when
            # the source is memory. IMUL also has a signed immediate form.
            for size in ('byte', 'word', 'dword', 'qword'):
                for op in ('div', 'idiv', 'mul', 'imul'):
                    yield f'{op} {size} ptr {mem}'
            for width in (WORD, DWORD, REGS):
                yield f'imul {width[i]},{mem},{disp}'
        for width in (LOW, WORD, DWORD, REGS):
            yield f'sar {width[i]},cl'
            yield f'shl {width[i]},64'

    # GAS supports conditional moves and implicit-accumulator operations
    # on RIP-relative data. The seed only takes a label in LEA.
    for i, reg in enumerate(REGS):
        for disp in (-2**31, -129, -128, 127, 128, 2**31 - 1):
            mem = f'[rip{disp:+}]'
            for cc in 'o no b ae e ne be a s ns p np l ge le g'.split():
                yield f'cmov{cc} {reg},{mem}'
            shift = ('shld', 'shrd')[i % 2]
            yield f'{shift} {mem},{reg},cl'
            yield f'imul {reg},{mem},{i - 8}'
    for size in ('byte', 'word', 'dword', 'qword'):
        for op in ('mul', 'div', 'imul', 'idiv'):
            for disp in (-129, -128, 127, 128):
                yield f'{op} {size} ptr [rip{disp:+}]'

    # Explicit indices and scales are outside the seed dialect. Exercise
    # every real base/index pair including R12 as an index (unlike RSP).
    for i, base in enumerate(REGS):
        for j, index in enumerate(REGS):
            if index == 'rsp':
                continue
            for k, scale in enumerate((1, 2, 4, 8)):
                reg = REGS[(i + j + k) % 16]
                for disp in (-129, -128, 127, 128):
                    mem = f'[{base}+{index}*{scale}{disp:+}]'
                    yield f'mov {reg},{mem}' if disp < 0 else f'xor {mem},{reg}'
                # Valid SIB addressing with one implicit operand or an
                # extra immediate. Vary both register bank and width.
                disp = (-129, -128, 127, 128)[(i + j + k) % 4]
                mem = f'[{base}+{index}*{scale}{disp:+}]'
                size = ('byte', 'word', 'dword', 'qword')[(i + k) % 4]
                op = ('mul', 'div', 'imul', 'idiv')[(j + k) % 4]
                yield f'{op} {size} ptr {mem}'
                yield f'cmovne {reg},{mem}'
                yield f'shrd {mem},{reg},cl'
                yield f'imul {reg},{mem},{disp}'
                narrow = (WORD, DWORD)[(i + j) % 2][(i + j + k) % 16]
                cond = ('l', 'ge', 'a', 'be')[k]
                yield f'cmov{cond} {narrow},{mem}'
                yield f'shld {mem},{narrow},{(i + j) % 16}'
                yield f'ror {size} ptr {mem},cl'
                yield f'imul {narrow},{mem},{disp}'
                yield f'cmovs {reg},{mem}'
                yield f'shrd {mem},{narrow},{(j + k) % 16}'
                yield f'bt {mem},{reg}'
                yield f'bts {mem},{reg}'
                yield f'xchg {mem},{narrow}'
                yield f'rol {size} ptr {mem},cl'
                yield f'cmovg {reg},{mem}'
                yield f'rcr {size} ptr {mem},cl'
                yield f'setbe byte ptr {mem}'
                yield f'xadd {mem},{reg}'
                yield f'cmpxchg {mem},{narrow}'
                yield f'bsf {reg},{mem}'
                yield f'bsr {narrow},{mem}'
                yield f'movzx {reg},byte ptr {mem}'
                yield f'movsx {reg},word ptr {mem}'
                yield f'movsxd {reg},dword ptr {mem}'
                yield f'cmovns {reg},{mem}'
                yield f'shld {mem},{reg},cl'
                divide = 'idiv' if op == 'div' else 'div'
                multiply = 'imul' if op == 'mul' else 'mul'
                yield f'{divide} qword ptr {mem}'
                yield f'{multiply} byte ptr {mem}'
                yield f'cmovbe {reg},{mem}'
                yield f'cmovp {narrow},{mem}'
                yield f'shld {mem},{reg},{(i + j + k) % 64}'
                yield f'btr {mem},{narrow}'
                yield f'btc {mem},{reg}'
                yield f'sar qword ptr {mem},cl'
                yield f'cmovnp {reg},{mem}'
                yield f'xadd {mem},{narrow}'
                yield f'cmpxchg {mem},{reg}'
                yield f'cmovo {narrow},{mem}'
                yield f'setns byte ptr {mem}'
                yield f'rcl {size} ptr {mem},cl'
                yield f'cmovno {reg},{mem}'
                yield f'setnp byte ptr {mem}'
                yield f'bsf {narrow},{mem}'
                yield f'cmovle {reg},{mem}'
                yield f'setl byte ptr {mem}'
                yield f'bsr {reg},{mem}'
                yield f'cmove {reg},{mem}'
                yield f'setne byte ptr {mem}'
                yield f'lzcnt {narrow},{mem}'
                yield f'cmovb {reg},{mem}'
                yield f'setg byte ptr {mem}'
                yield f'tzcnt {narrow},{mem}'
                yield f'cmovge {reg},{mem}'
                yield f'setle byte ptr {mem}'
                yield f'popcnt {reg},{mem}'
                yield f'cmovae {reg},{mem}'
                yield f'sets byte ptr {mem}'
                yield f'popcnt {narrow},{mem}'
                yield f'cmova {reg},{mem}'
                yield f'setae byte ptr {mem}'
                yield f'lzcnt {reg},{mem}'
                yield f'cmovl {reg},{mem}'
                yield f'setp byte ptr {mem}'
                yield f'tzcnt {reg},{mem}'


def rejected(asm):
    lines = list(outside_seed())
    assert assemble(asm.parent, '\n'.join(lines))
    for line in lines:
        assert run(asm, f'ret {line}'.encode(), 1) == b'', line
    # Also reject malformed operands in both dialects. Include a valid
    # instruction first to ensure no partial output survives either error.
    obj = asm.parent / 'bad.o'
    count = 0
    for reg in ('rax', 'rsp', 'rbp', 'r8', 'r12', 'r13', 'r15'):
        cases = [f'mov [{reg}], [{reg}]', f'mov {reg}, [{reg}+r9*3]',
                 f'neg {reg}, 7', f'shr {reg}, r8', f'test {reg},', f'add {reg}, [rsp',
                 f'xor {reg},[{reg}+]', f'test [{reg}-],r9', f'sar {reg},256',
                 f'cmp {reg},[r12+r9*16]', f'mov r9,[{reg}+rsp*2-128]',
                 f'mov [r12+{reg}*5+127],r8', f'lea r15,[{reg}+r8*8+]',
                 f'cmovne {reg},byte ptr [r12]', f'bt word ptr [{reg}],r15',
                 f'shr qword ptr [{reg}],dl', f'movzx {reg},qword ptr [r13]',
                 f'idiv {reg},127', f'imul {reg},dword ptr [r13],127',
                 f'div qword ptr [{reg}+r9*3]', f'cmova {reg},r9d',
                 f'shrd {reg},r9,dl', f'cmovb {reg},word ptr [r13+r12*8]',
                 f'imul {reg},byte ptr [r12],3', f'mul qword ptr [{reg}+r10*7]',
                 f'lea {reg},[rip+r10*2]', f'mov {reg},[rip+r12]',
                 f'cmovg {reg},word ptr [rip-129]', f'cmovns {reg},[rip+r12*4]',
                 f'imul {reg},[rip+8],cl', f'idiv byte ptr [rip+{reg}]',
                 f'shld [r12+128],{reg},al', f'shrd {reg},word ptr [rip],7',
                 f'cmovb {reg},byte ptr [{reg}+r12*4]', f'cmove {reg},[r12+{reg}*3]',
                 f'mul {reg},word ptr [rip]', f'div dword ptr [{reg}],1',
                 f'shld [{reg}],r12d,dl', f'ror qword ptr [rip+{reg}],cl',
                 f'imul {reg},word ptr [rsp-129],128', f'cmpxchg [{reg}],7',
                 f'cmovs {reg},dword ptr [r13+r9*4-128]', f'cmovp [{reg}],r13',
                 f'shrd dword ptr [{reg}+r12*8],r8w,cl', f'shld {reg},r12b,1',
                 f'idiv qword ptr [{reg}+rsp*8]', f'imul {reg},[rip+r13*2],-128',
                 f'bt byte ptr [{reg}],r12b', f'movzx {reg},qword ptr [{reg}+r10*4]',
                 f'cmovns {reg},byte ptr [r12+r13*4-129]', f'cmovle [{reg}],r10d',
                 f'shld word ptr [{reg}+r11],r9d,cl', f'shrd {reg},r12b,63',
                 f'imul {reg},byte ptr [rip+127],-129', f'mul qword ptr [{reg}+rsp*4]',
                 f'div byte ptr [rip+{reg}*8]', f'jmp qword ptr [{reg}+r14*3]',
                 f'cmovbe byte ptr [{reg}+r12*4],r15b', f'cmovge {reg},dword ptr [rip+127]',
                 f'shld qword ptr [{reg}+r12*8],r13d,cl', f'shrd {reg},r10,bl',
                 f'mul qword ptr [{reg}+r11*5]', f'idiv qword ptr [rip+r13*4+127]',
                 f'imul {reg},word ptr [rip-128],7', f'call byte ptr [{reg}+r14*3]',
                 f'btr byte ptr [{reg}+r12*8+127],al', f'btc word ptr [{reg}-129],r10d',
                 f'bts [{reg}+rsp*4-128],r9', f'bt qword ptr [rip+{reg}*2],r12',
                 f'shld dword ptr [{reg}+128],r15w,cl', f'shrd {reg},r13b,cl',
                 f'movzx {reg},dword ptr [{reg}+127]', f'movsx {reg},qword ptr [{reg}-128]',
                 f'movsxd {reg},dword ptr [{reg}+rsp*4]', f'movsx {reg},[rip+{reg}*8-129]',
                 f'movzx word ptr [{reg}+128],al', f'movsxd byte ptr [{reg}],r8d',
                 f'bsf {reg},word ptr [{reg}+127]', f'bsr {reg},r15d',
                 f'bsr {reg},qword ptr [{reg}+rsp*4]', f'bsf {reg},[rip+{reg}*8-129]',
                 f'bsf qword ptr [{reg}-128],r10', f'bsr {reg},byte ptr [{reg}+128]',
                 f'xadd byte ptr [{reg}-129],r11', f'cmpxchg r12d,{reg}',
                 f'cmpxchg qword ptr [{reg}+rsp*8],r9', f'xadd [rip+{reg}*4],r11',
                 f'xadd {reg},qword ptr [r12+127]', f'cmpxchg {reg},[r13-128]',
                 f'rol qword ptr [{reg}-128],dl', f'rol {reg},[r13+128]',
                 f'cmovg byte ptr [{reg}],r9b', f'cmovg {reg},word ptr [r12+127]',
                 f'cmovg {reg},[rip+{reg}*4]', f'rol dword ptr [{reg}+rsp*2],cl',
                 f'rcr {reg},dl', f'rcr qword ptr [{reg}],{reg}',
                 f'rcr byte ptr [{reg}+rsp*4],cl', f'setbe {reg},al',
                 f'setbe word ptr [{reg}+127]', f'setbe byte ptr [{reg}+r9*3]',
                 f'bts byte ptr [{reg}+127],r9b', f'bts {reg},word ptr [r12]',
                 f'bts [rip+{reg}*8],r10', f'xchg word ptr [{reg}-129],r10d',
                 f'xchg {reg},7', f'xchg [{reg}+rsp*4],r10',
                 f'cmovnp {reg},word ptr [{reg}-129]', f'cmovnp [{reg}],r10d',
                 f'xadd dword ptr [{reg}+128],r10', f'xadd [{reg}+r9*3],r10w',
                 f'cmpxchg {reg},byte ptr [r13]', f'cmpxchg [{reg}+rsp*2],r10',
                 f'cmovo {reg},word ptr [{reg}+127]', f'cmovo qword ptr [{reg}],r8',
                 f'setns word ptr [{reg}-128]', f'setns byte ptr [{reg}+r13*5]',
                 f'rcl byte ptr [{reg}+128],dl', f'rcl dword ptr [rip+{reg}*4],cl',
                 f'cmovno {reg},word ptr [{reg}-128]', f'cmovno dword ptr [{reg}],r9d',
                 f'setnp word ptr [{reg}+127]', f'setnp byte ptr [{reg}+r13*3]',
                 f'bsf {reg},byte ptr [{reg}+128]', f'bsf r11d,[rip+{reg}*4]',
                 f'cmovle {reg},dword ptr [{reg}-129]', f'cmovle [{reg}+128],r13',
                 f'setl word ptr [{reg}-127]', f'setl byte ptr [{reg}+rsp*8]',
                 f'bsr r9d,qword ptr [{reg}+127]', f'bsr {reg},[rip+{reg}*2]',
                 f'cmove {reg},word ptr [{reg}+128]', f'cmove [{reg}-128],r10',
                 f'setne qword ptr [{reg}+127]', f'setne byte ptr [{reg}+rsp*2]',
                 f'lzcnt {reg},byte ptr [{reg}-129]', f'lzcnt r8d,[rip+{reg}*4]',
                 f'cmovb {reg},byte ptr [{reg}-128]', f'cmovb [{reg}+127],r9',
                 f'setg dword ptr [{reg}+128]', f'setg byte ptr [{reg}+rsp*4]',
                 f'tzcnt {reg},word ptr [{reg}-129]', f'tzcnt r8d,[rip+{reg}*2]',
                 f'cmovge {reg},word ptr [{reg}-127]', f'cmovge [{reg}+129],r10',
                 f'setle dword ptr [{reg}-129]', f'setle byte ptr [{reg}+rsp*2]',
                 f'popcnt {reg},word ptr [{reg}+128]', f'popcnt r9d,[rip+{reg}*4]',
                 f'cmovae {reg},word ptr [{reg}+127]', f'cmovae [{reg}-129],r10',
                 f'sets qword ptr [{reg}+128]', f'sets byte ptr [{reg}+rsp*8]',
                 f'popcnt r8d,word ptr [{reg}-128]', f'popcnt r8d,[rip+{reg}*8]',
                 f'cmova {reg},word ptr [{reg}-128]', f'cmova [{reg}+128],r9',
                 f'setae dword ptr [{reg}+127]', f'setae byte ptr [{reg}+rsp*4]',
                 f'lzcnt {reg},dword ptr [{reg}-129]', f'lzcnt r10,[rip+{reg}*2]',
                 f'cmovl {reg},dword ptr [{reg}+127]', f'cmovl [{reg}-129],r11',
                 f'setp word ptr [{reg}-128]', f'setp byte ptr [{reg}+rsp*8]',
                 f'tzcnt {reg},byte ptr [{reg}+128]', f'tzcnt r11d,[rip+{reg}*4]']
        for value in (-2**31 - 1, 2**31):
            cases.extend([f'mov r9,[{reg}{value:+}]', f'mov [{reg}{value:+}],r9'])
            cases.extend(f'{op} {reg},{value}' for op in (*ALU, 'test'))
        for line in cases:
            obj.unlink(missing_ok=True)
            source = f'.intel_syntax noprefix\n.text\nret\n{line}\n'.encode()
            result = checked('as', '--64', '-o', obj, data=source, status=1, error=None)
            assert result.stderr and not obj.exists(), line
            assert run(asm, f'ret {line}'.encode(), 1) == b'', line
            count += 1
    return len(lines), count


def differential(asm):
    directory = asm.parent
    assert assemble(directory, '\n'.join(seed_annotations())) == asm.read_bytes()
    batch = list(instructions())
    text = '\n'.join(batch)
    assert run(asm, text.encode()) == elf(assemble(directory, text))
    # Force near branches in both directions; asm0 always emits rel32.
    for op in ('jo', 'js', 'jns'):
        source = f':back {op} forward "' + 'x' * 128 + f'" :forward {op} back'
        reference = f'back: {op} forward\n.fill 128, 1, 120\nforward: {op} back'
        assert run(asm, source.encode()) == elf(assemble(directory, reference)), op
    extra = cross_independent(asm, operands())
    assert extra == 87112, extra
    edges = cross_independent(asm, boundary_operands())
    assert edges == 73728, edges
    disp8 = cross_independent(asm, displacement_bytes())
    assert disp8 == 250880, disp8
    sib = cross_independent(asm, sib_fields())
    assert sib == 404672, sib
    alu = cross_independent(asm, alu_operands())
    assert alu == 768832, alu
    extreme = cross_independent(asm, extreme_displacements())
    assert extreme == 1040384, extreme
    carries = cross_independent(asm, displacement_carries())
    assert carries == 1024000, carries
    interior = cross_independent(asm, displacement_lanes())
    assert interior == 1310720, interior
    seams = cross_independent(asm, displacement_seams())
    assert seams == 1310720, seams
    signs = cross_independent(asm, displacement_signs())
    assert signs == 1310720, signs
    ends = cross_independent(asm, displacement_ends())
    assert ends == 1310720, ends
    adjacent = cross_independent(asm, adjacent_bytes())
    assert adjacent == 1310720, adjacent
    alternating = cross_independent(asm, alternating_bytes())
    assert alternating == 1310720, alternating
    mirrored = cross_independent(asm, mirrored_words())
    assert mirrored == 1310720, mirrored
    nibbles = cross_independent(asm, nibble_displacements())
    assert nibbles == 1310720, nibbles
    rotated = cross_independent(asm, rotated_displacements())
    assert rotated == 1310720, rotated
    gray = cross_independent(asm, gray_displacements())
    assert gray == 1966080, gray
    shifted = cross_independent(asm, shifted_displacements())
    assert shifted == 2621440, shifted
    spread = cross_independent(asm, spread_displacements())
    assert spread == 2621440, spread
    packed = cross_independent(asm, packed_displacements())
    assert packed == 2621440, packed
    zigzag = cross_independent(asm, zigzag_displacements())
    assert zigzag == 2621440, zigzag
    ripple = cross_independent(asm, ripple_displacements())
    assert ripple == 2621440, ripple
    borrow = cross_independent(asm, borrow_displacements())
    assert borrow == 2621440, borrow
    square = cross_independent(asm, square_displacements())
    assert square == 2621440, square
    complementary = cross_independent(asm, complementary_rotations())
    assert complementary == 2621440, complementary
    lanes = cross_independent(asm, move_lanes())
    assert lanes == 48960, lanes
    wide = cross_independent(asm, wide_moves())
    assert wide == 2097152, wide
    high = cross_independent(asm, high_dword_moves())
    assert high == 2097152, high
    split = cross_independent(asm, split_word_moves())
    assert split == 2097152, split
    separated = cross_independent(asm, separated_byte_moves())
    assert separated == 2097152, separated
    complements = cross_independent(asm, complementary_moves())
    assert complements == 2097152, complements
    borrows = cross_independent(asm, borrow_moves())
    assert borrows == 2097152, borrows
    swapped = cross_independent(asm, swapped_moves())
    assert swapped == 2097152, swapped
    decimal = cross_independent(asm, decimal_moves())
    assert decimal == 2097152, decimal
    unaligned = cross_independent(asm, unaligned_moves())
    assert unaligned == 2097152, unaligned
    extended = cross_independent(asm, extended_moves())
    assert extended == 2097152, extended
    words = cross_independent(asm, signed_words())
    assert words == 49152, words
    immediates = cross_independent(asm, immediate_bytes())
    assert immediates == 125580, immediates
    widened = cross_independent(asm, immediate_carries())
    assert widened == 1998848, widened
    fixups = cross_check(asm, branches()) + cross_check(asm, interleaved())
    assert fixups == 2899, fixups
    chains = cross_check(asm, crossing_chains())
    assert chains == 4871, chains
    nested = cross_check(asm, nested_chains())
    assert nested == 3174, nested
    strided = cross_check(asm, strided_fixups())
    assert strided == 11520, strided
    shifts = cross_check(asm, shift_chains())
    assert shifts == 3072, shifts
    arithmetic = cross_check(asm, arithmetic_chains())
    assert arithmetic == 1536, arithmetic
    variable = cross_check(asm, variable_cells())
    assert variable == 10240, variable
    products = cross_check(asm, product_links())
    assert products == 8192, products
    quotients = cross_check(asm, quotient_links())
    assert quotients == 12288, quotients
    links = cross_check(asm, byte_links())
    assert links == 10240, links
    comparisons = cross_check(asm, compare_links())
    assert comparisons == 8192, comparisons
    widths = cross_check(asm, width_links())
    assert widths == 9216, widths
    directions = cross_check(asm, direction_links())
    assert directions == 8192, directions
    constants = cross_check(asm, constant_links())
    assert constants == 7168, constants
    stacks = cross_check(asm, stack_links())
    assert stacks == 8192, stacks
    payloads = cross_check(asm, payload_links())
    assert payloads == 5376, payloads
    accesses = cross_check(asm, byte_access_links())
    assert accesses == 7168, accesses
    boundaries = cross_check(asm, word_boundary_links())
    assert boundaries == 7168, boundaries
    aliases = cross_check(asm, alias_links())
    assert aliases == 6144, aliases
    extensions = cross_check(asm, extension_links())
    assert extensions == 7168, extensions
    neighbors = cross_check(asm, adjacent_links())
    assert neighbors == 7168, neighbors
    padded = cross_check(asm, padded_links())
    assert padded == 8192, padded
    backward = cross_check(asm, backward_links())
    assert backward == 8192, backward
    gaps = cross_check(asm, lea_gap_links())
    assert gaps == 7168, gaps
    calls = cross_check(asm, call_gap_links())
    assert calls == 7168, calls
    jumps = cross_check(asm, jump_gap_links())
    assert jumps == 7168, jumps
    wide_gaps = cross_check(asm, word_gap_links())
    assert wide_gaps == 10264, wide_gaps
    conditional = cross_check(asm, conditional_gap_links())
    assert conditional == 8216, conditional
    addresses = cross_check(asm, address_gap_links())
    assert addresses == 12312, addresses
    stack_gaps = cross_check(asm, stack_gap_links())
    assert stack_gaps == 8192, stack_gaps
    memory_gaps = cross_check(asm, memory_gap_links())
    assert memory_gaps == 12288, memory_gaps
    immediate_gaps = cross_check(asm, immediate_gap_links())
    assert immediate_gaps == 12288, immediate_gaps
    shift_gaps = cross_check(asm, shift_gap_links())
    assert shift_gaps == 12288, shift_gaps
    byte_gaps = cross_check(asm, byte_gap_links())
    assert byte_gaps == 12288, byte_gaps
    flag_gaps = cross_check(asm, flag_gap_links())
    assert flag_gaps == 12288, flag_gaps
    xor_gaps = cross_check(asm, xor_gap_links())
    assert xor_gaps == 12288, xor_gaps
    subtraction_gaps = cross_check(asm, subtraction_gap_links())
    assert subtraction_gaps == 12288, subtraction_gaps
    relative = fixups + chains + nested + strided + shifts + arithmetic
    relative += variable + products + quotients + links + comparisons + widths
    relative += directions + constants + stacks + payloads + accesses + boundaries
    relative += aliases + extensions + neighbors + padded + backward + gaps + calls + jumps
    relative += wide_gaps + conditional + addresses + stack_gaps + memory_gaps
    relative += immediate_gaps + shift_gaps + byte_gaps + flag_gaps + xor_gaps
    relative += subtraction_gaps
    unsupported, malformed = rejected(asm)
    assert (unsupported, malformed) == (74064, 1295)
    total = len(batch) + 6 + extra + edges + disp8 + sib
    total += alu + extreme + carries + interior + seams + signs + ends + adjacent
    total += alternating + mirrored + nibbles + rotated + gray
    total += shifted + spread + packed + zigzag + ripple + borrow + square
    total += complementary
    total += lanes + wide + high + split + separated + complements + borrows
    total += swapped + decimal + unaligned + extended + words + immediates + widened
    print(f'GNU as: exact seed match, {total} instructions, '
          f'{relative} branch, data and RIP-relative lines, '
          f'{unsupported} seed rejects, {malformed} shared rejects')


if __name__ == '__main__':
    with workspace() as tmp:
        differential(build(tmp))
