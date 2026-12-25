"""Lower v128/v256 lane operations to SysV x86-64 and check their lane terms.

The proof treats primitive 32-bit FP operations as uninterpreted functions,
not real arithmetic: fusing or reassociating them changes the result term.
The trusted boundary is the instruction semantics below and the assembler.
"""

from dataclasses import dataclass


def check(condition, message):
    if not condition:
        raise ValueError(message)


class Terms:
    """Hash-cons expressions, so equality checks exact syntax even after 20 rounds."""
    def __init__(self):
        self.ids = {}

    def __call__(self, op, *args):
        return self.ids.setdefault((op, *args), len(self.ids))


@dataclass(frozen=True)
class Slice:
    owner: str
    base: str
    writable: bool = False


def authorize(slices):
    for i, a in enumerate(slices):
        for b in slices[:i]:
            check(a.owner != b.owner or not (a.writable or b.writable), 'aliasing slices')


def shuffle(lanes, imm):
    # PSHUFD selects four source words independently in each 128-bit half.
    return [lanes[(i & ~3) + ((imm >> (2 * (i % 4))) & 3)] for i in range(len(lanes))]


def rotation(bits):
    # A bit permutation is a rotation iff a single offset works for all bits.
    check(len(bits) == 32, 'word size')
    k = (-bits[0]) % 32
    check(bits == [(i - k) % 32 for i in range(32)], 'not a word rotation')
    return k


def byte_mask(k):
    return [4 * word + (i - k // 8) % 4 for word in range(4) for i in range(4)]


class Kernel:
    def __init__(self, op, width, slices, count, size=1):
        check(width in (16, 32), 'vector width')
        check(size in (1, 4, 64), 'unsupported element size')
        authorize(slices)
        self.avx = width == 32
        self.name = 'blade_' + op + ('_avx2' if self.avx else '_sse2')
        self.width, self.scale = width, size
        self.address_scale = size if size <= 8 else 1
        self.count, self.slices = count, {s.owner: s for s in slices}
        self.advance = op in ('copy', 'fill')
        self.t = Terms()
        self.lines = ['.p2align 5', '.globl ' + self.name,
                      f'.type {self.name}, @function', self.name + ':']
        if not self.advance:
            self.emit('xor eax, eax')

    def emit(self, insn):
        self.lines.append('    ' + insn)

    def label(self, suffix):
        return '.L' + self.name + '_' + suffix

    def mark(self, suffix):
        self.lines.append(self.label(suffix) + ':')

    def reg(self, i):
        return ('ymm' if self.width == 32 else 'xmm') + str(i)

    def begin(self, step, label='main'):
        # For a valid slice N*scale <= SIZE_MAX, maintain i+remaining=N.
        # remaining>=step proves both i+step<=N and remaining-step>=0.
        check(0 < step and step * self.scale < 2**31, 'unsafe induction')
        self.step = step
        self.emit(f'cmp {self.count}, {step}')
        self.emit('jb ' + self.label(label + '_end'))
        self.emit('.p2align 4')
        self.mark(label)

    def mem(self, owner, offset, size, write=False):
        s = self.slices[owner]
        check(not write or s.writable, 'write through shared slice')
        check(0 <= offset and size > 0 and offset + size <= self.step * self.scale,
              'unproved slice range')
        if self.advance:
            return f'[{s.base} + {offset}]'
        return f'[{s.base} + rax*{self.address_scale} + {offset}]'

    def end(self, label='main'):
        if self.advance:
            for s in self.slices.values():
                self.emit(f'add {s.base}, {self.step * self.scale}')
        else:
            self.emit(f'add rax, {self.step * self.scale // self.address_scale}')
        self.emit(f'sub {self.count}, {self.step}')
        self.emit(f'cmp {self.count}, {self.step}')
        self.emit('jae ' + self.label(label))
        self.mark(label + '_end')

    def finish(self, tail=None):
        if self.avx:
            self.emit('vzeroupper')
        self.emit('jmp ' + tail if tail else 'ret')
        self.lines.append(f'.size {self.name}, .-{self.name}')
        return '\n'.join(self.lines)

    def binary(self, op, dst, rhs):
        d = self.reg(dst)
        src = self.reg(rhs) if isinstance(rhs, int) else rhs
        if self.avx:
            self.emit(f'v{op} {d}, {d}, {src}')
        else:
            self.emit(f'{op} {d}, {src}')

    def mv(self, dst, src):
        # All external slices can be unaligned.
        self.emit(('vmovdqu ' if self.avx else 'movdqu ') + dst + ', ' + src)

    def broadcast(self):
        needle = self.t('dl')
        if self.avx:
            self.emit('vmovd xmm0, edx')
            self.emit('vpbroadcastb ymm0, xmm0')
            return [needle] * 32
        self.emit('movd xmm0, edx')
        self.emit('punpcklbw xmm0, xmm0')
        self.emit('punpcklwd xmm0, xmm0')
        self.emit('pshufd xmm0, xmm0, 0')
        # Broadcast the low word after duplicating the first byte four times.
        return [needle] * 4 * 4


@dataclass(frozen=True)
class Vector:
    """Portable vector value. No implicit resizing or type reinterpretation."""
    kind: str
    lanes: tuple

    def __post_init__(self):
        check(self.kind in ('u8', 'u32', 'f32'), 'lane type')
        check(self.width in (16, 32), 'vector width')

    @property
    def width(self):
        return len(self.lanes) * (1 if self.kind == 'u8' else 4)

    def binary(self, other, operation):
        check((self.kind, self.width) == (other.kind, other.width), 'lane mismatch')
        return Vector(self.kind, tuple(map(operation, self.lanes, other.lanes)))

    def shuffle32(self, imm):
        check(0 <= imm <= 255, 'shuffle control')
        check(self.kind != 'u8', 'word shuffle')
        return Vector(self.kind, tuple(shuffle(self.lanes, imm)))


def scan_group(k, splat, inputs):
    # Represent each mask bit by the set of byte comparisons ORed into it.
    masks = []
    for i, vector in enumerate(inputs):
        mem = k.mem('a', k.width * i, k.width)
        d = k.reg(i + 1)
        if k.avx:
            k.emit(f'vpcmpeqb {d}, ymm0, {mem}')
        else:
            k.mv(d, mem)
            k.emit(f'pcmpeqb {d}, xmm0')
        masks.append(vector.binary(splat, lambda x, y: frozenset([k.t('eq', x, y)])))
    # A group with any match re-enters the ordered vector loop at its
    # first byte. The fast path only needs to prove absence of matches.
    stride = 1
    while stride < len(masks):
        for i in range(0, len(masks), 2 * stride):
            k.binary('por', i + 1, i + stride + 1)
            masks[i] = masks[i].binary(masks[i + stride], frozenset.union)
        stride *= 2
    k.emit(('v' if k.avx else '') + 'pmovmskb ecx, ' + k.reg(1))
    k.emit('test ecx, ecx')
    bits = masks[0].lanes
    expected = [k.t('eq', k.t('input', j), k.t('dl')) for j in range(k.step)]
    if len(inputs) > 1:
        check(frozenset.union(*bits) == frozenset(expected), 'scan coverage')
        k.emit('jnz ' + k.label('main_end'))
    else:
        # MSB(PCMPEQB(x,y)) == (x==y). PMOVMSKB writes byte j to
        # bit j, and BSF on this nonzero mask selects the least match.
        check(bits == tuple(frozenset([x]) for x in expected), 'scan order')
        k.emit('jnz ' + k.label('hit'))


def byte_kernel(op, width):
    check(op in ('scan', 'copy', 'fill'), 'byte kernel')
    scan, copy = op == 'scan', op == 'copy'
    slices = [Slice('a', 'rdi', not scan)]
    if copy:
        slices.append(Slice('b', 'rsi'))
    k = Kernel(op, width, slices, 'rdx' if copy else 'rsi')
    splat = None if copy else Vector('u8', tuple(k.broadcast()))
    for unroll, label in ((4 if scan else 8, 'main'), (1, 'vector')):
        k.begin(width * unroll, label)
        vectors = [Vector('u8', tuple(k.t('input', i*width + j) for j in range(width)))
                   for i in range(unroll)]
        if scan:
            scan_group(k, splat, vectors)
        else:
            # Ownership guarantees all loads can move above all stores.
            regs = {0: splat}
            if copy:
                for i, vector in enumerate(vectors):
                    k.mv(k.reg(i + 1), k.mem('b', i*width, width))
                    regs[i + 1] = vector
            actual = []
            for i in range(unroll):
                src = i + 1 if copy else 0
                k.mv(k.mem('a', i*width, width, write=True), k.reg(src))
                actual.extend(regs[src].lanes)
            expected = [k.t('input', j) if copy else k.t('dl') for j in range(k.step)]
            check(actual == expected, 'byte lane order')
        k.end(label)
    k.begin(1, 'tail')
    if scan:
        k.emit('cmp byte ptr ' + k.mem('a', 0, 1) + ', dl')
        k.emit('je ' + k.label('done'))
    else:
        if copy:
            k.emit('mov cl, ' + k.mem('b', 0, 1))
        k.emit('mov ' + k.mem('a', 0, 1, write=True) + (', cl' if copy else ', dl'))
    k.end('tail')
    if scan:
        k.emit('jmp ' + k.label('done'))
        k.mark('hit')
        k.emit('bsf ecx, ecx')
        k.emit('add rax, rcx')
        k.mark('done')
    return k.finish()


def dot_kernel(width):
    k = Kernel('dot', width, [Slice('x', 'rdi'), Slice('y', 'rsi')], 'rdx', 4)
    lanes = width // 4
    groups = 32 // lanes
    add = lambda a, b: k.t('add32', a, b)
    # Arbitrary incoming accumulators give the induction hypothesis.
    state = [k.t('acc', i) for i in range(32)]
    regs = [state[i:i + lanes] for i in range(0, 32, lanes)]
    for i in range(groups):
        d = k.reg(i)
        k.emit(f'vxorps {d}, {d}, {d}' if k.avx else f'xorps {d}, {d}')
    k.begin(32)
    for i, acc in enumerate(regs):
        x, y = (k.mem(a, width * i, width) for a in ('x', 'y'))
        if k.avx:
            k.mv('ymm8', x)
            k.emit(f'vfmadd231ps {k.reg(i)}, ymm8, {y}')
        else:
            k.mv('xmm8', x)
            k.mv('xmm9', y)
            k.emit('mulps xmm8, xmm9')
            k.binary('addps', i, 8)
        for j, prev in enumerate(acc):
            a, b = (k.t(s, lanes * i + j) for s in ('x', 'y'))
            acc[j] = k.t('fma32', a, b, prev) if k.avx else add(prev, k.t('mul32', a, b))
    k.end()
    spec = []
    for j, prev in enumerate(state):
        x, y = k.t('x', j), k.t('y', j)
        spec.append(k.t('fma32', x, y, prev) if width == 32 else add(prev, k.t('mul32', x, y)))
    regs = [Vector('f32', tuple(row)) for row in regs]
    check([x for row in regs for x in row.lanes] == spec, 'dot induction')
    while groups > 1:
        groups //= 2
        for i in range(groups):
            k.binary('addps', i, i + groups)
            regs[i] = regs[i].binary(regs[i + groups], add)
    v = regs[0]
    if k.avx:
        k.emit('vextractf128 xmm1, ymm0, 1')
        k.width = 16
        k.binary('addps', 0, 1)
        v = Vector('f32', tuple(map(add, v.lanes[:4], v.lanes[4:])))
    for imm in (0x4e, 0xb1):
        k.emit(('v' if k.avx else '') + f'pshufd xmm1, xmm0, {imm}')
        k.binary('addps', 0, 1)
        v = v.binary(v.shuffle32(imm), add)
    while len(spec) > 1:
        half = len(spec) // 2
        spec = list(map(add, spec[:half], spec[half:]))
    check(v.lanes[0] == spec[0], 'dot reduction order')
    k.begin(1, 'tail')
    x, y = k.mem('x', 0, 4), k.mem('y', 0, 4)
    if k.avx:
        k.emit(f'vmovss xmm1, {x}')
        k.emit(f'vfmadd231ss xmm0, xmm1, {y}')
    else:
        k.emit(f'movss xmm1, {x}')
        k.emit(f'mulss xmm1, {y}')
        k.emit('addss xmm0, xmm1')
    k.end('tail')
    return k.finish()


def block_spec(t, words):
    # Independent scalar specification: RFC 8439 section 2.3.1.
    s = words.copy()
    for _ in range(10):
        for a, b, c, d in ((0,4,8,12), (1,5,9,13), (2,6,10,14), (3,7,11,15),
                           (0,5,10,15), (1,6,11,12), (2,7,8,13), (3,4,9,14)):
            for u, v in ((16, 12), (8, 7)):
                s[a] = t('add', s[a], s[b])
                s[d] = t('rol', t('xor', s[d], s[a]), u)
                s[c] = t('add', s[c], s[d])
                s[b] = t('rol', t('xor', s[b], s[c]), v)
    return [t('add', x, y) for x, y in zip(s, words)]


class ChaCha(Kernel):
    def op(self, op, i, j):
        self.binary({'add': 'paddd', 'xor': 'pxor'}[op], i, j)
        self.rows[i] = self.rows[i].binary(self.rows[j], lambda a, b: self.t(op, a, b))

    def rol(self, i, n):
        d = self.reg(i)
        if self.avx and n in (8, 16):
            self.emit(f'vpshufb {d}, {d}, [rip + .Lrol{n}]')
            mask = byte_mask(n)
            for j in range(4):
                bits = [8 * (mask[4*j + b//8] - 4*j) + b%8 for b in range(32)]
                check(rotation(bits) == n, 'shuffle rotation')
        else:
            left, right = n, 32 - n
            if self.avx:
                self.emit(f'vpslld ymm8, {d}, {left}')
                self.emit(f'vpsrld {d}, {d}, {right}')
            else:
                self.emit(f'movdqa xmm8, {d}')
                self.emit(f'pslld xmm8, {left}')
                self.emit(f'psrld {d}, {right}')
            self.binary('por', i, 8)
            bits = [b - left if b >= left else b + right for b in range(32)]
            check(rotation(bits) == n, 'shift rotation')
        self.rows[i] = Vector('u32', tuple(self.t('rol', x, n) for x in self.rows[i].lanes))

    def permute(self, base, imm):
        for i, control in enumerate(imm, base + 1):
            d = self.reg(i)
            self.emit(('v' if self.avx else '') + f'pshufd {d}, {d}, {control}')
            self.rows[i] = self.rows[i].shuffle32(control)

    def load(self, reg, row, words):
        # Four rows of width/4 words give width words per bank.
        off = (row // 4) * self.width + row % 4 * 4
        self.mv(f'xmm{reg}', self.mem('s', 4*off, 16))
        lanes = words[off:off+4]
        if self.avx:
            hi = self.mem('s', 4*off + 64, 16)
            self.emit(f'vinserti128 ymm{reg}, ymm{reg}, {hi}, 1')
            lanes += words[off+16:off+20]
        self.rows[reg] = Vector('u32', tuple(lanes))

    def batch(self, label, groups):
        # Interleave independent banks to break the ARX dependency chain.
        self.begin(groups * self.width // 16, label)
        words = [self.t('word', j) for j in range(16 * self.step)]
        self.rows = {}
        for i in range(4 * groups):
            self.load(i, i, words)
        self.emit('mov ecx, 10')
        self.mark(label + '_round')
        # Prove ten iterations but keep just one identical body in code.
        start = len(self.lines)
        body = None
        for _ in range(10):
            for controls in ((0x39, 0x4e, 0x93), (0x93, 0x4e, 0x39)):
                for i, j, k, n in ((0, 1, 3, 16), (2, 3, 1, 12), (0, 1, 3, 8), (2, 3, 1, 7)):
                    for base in range(0, 4 * groups, 4):
                        self.op('add', base+i, base+j)
                        self.op('xor', base+k, base+i)
                        self.rol(base+k, n)
                for base in range(0, 4 * groups, 4):
                    self.permute(base, controls)
            check(body is None or body == self.lines[start:], 'nonuniform round')
            body = self.lines[start:]
            del self.lines[start:]
        self.lines.extend(body)
        self.emit('dec ecx')
        self.emit('jnz ' + self.label(label + '_round'))
        outputs = [None] * len(words)
        for i in range(4 * groups):
            self.load(8, i, words)
            self.op('add', i, 8)
            off = (i // 4) * self.width + i % 4 * 4
            self.mv(self.mem('s', 4*off, 16, True), f'xmm{i}')
            outputs[off:off+4] = self.rows[i].lanes[:4]
            if self.avx:
                hi = self.mem('s', 4*off + 64, 16, True)
                self.emit(f'vextracti128 {hi}, ymm{i}, 1')
                outputs[off+16:off+20] = self.rows[i].lanes[4:]
        for off in range(0, len(words), 16):
            spec = block_spec(self.t, words[off:off+16])
            check(outputs[off:off+16] == spec, 'block lane mismatch')
        self.end(label)

    def generate(self):
        self.batch('main', 2)
        if self.avx:
            self.emit('add rdi, rax')
            return self.finish('blade_chacha20_sse2')
        self.batch('tail', 1)
        return self.finish()


def generate():
    text = ['.intel_syntax noprefix', '.text']
    for width in (16, 32):
        text.extend(byte_kernel(op, width) for op in ('scan', 'copy', 'fill'))
        text.append(dot_kernel(width))
        text.append(ChaCha('chacha20', width, [Slice('s', 'rdi', True)], 'rsi', 64).generate())
    text.append('.section .rodata')
    for n in (8, 16):
        text.extend(['.p2align 5', f'.Lrol{n}:', '.byte ' + ','.join(map(str, byte_mask(n) * 2))])
    text.append('.section .note.GNU-stack,"",@progbits')
    return '\n'.join(text)


if __name__ == '__main__':
    print(generate())
