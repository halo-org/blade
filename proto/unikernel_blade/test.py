"""Run the canonical S1 bodies against an x86 paging oracle and fake devices.
No privileged instruction is executed on the host.
"""
from array import array
from collections import deque
from itertools import product
import operator
from pathlib import Path
from random import Random
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / 'test'))
from grammar_examples import read, functions, ops, execute as run

S1 = ROOT / 'grammar/tool/s1'
FILES = sorted(HERE.glob('*.blade'))
AXIOMS = {'inb', 'outb', 'mmio_read32', 'mmio_write32', 'cli', 'hlt', 'load_cr3'}
U64 = 2**64 - 1
NX = 1 << 63
PAGE = 4096
POOL = 0x100000
rng = Random(4521)
passed = 0


def expect(ok):
    global passed
    if not ok:
        raise AssertionError(f'oracle check {passed+1} failed')
    passed += 1


def bounded(n, bits=64):
    if not 0 <= n < (1 << bits):
        raise OverflowError(n)
    return n


def put(buf, i, v):
    if not 0 <= i < len(buf):
        raise IndexError(i)
    buf[i] = bounded(v)


def load():
    subprocess.run([S1, 'check', *FILES], check=True)
    functions.clear()
    ops.update({'>':operator.gt, '>=':operator.ge, 'and':operator.and_, 'put':put,
                '<<':lambda a, n: bounded(a << bounded(n, 6)), '>>':lambda a, n: a >> bounded(n, 6),
                '+':lambda a, b: bounded(a+b), '-':lambda a, b: bounded(a-b),
                '*':lambda a, b: bounded(a*b), 'u64':bounded, 'u8':lambda n: bounded(n, 8)})
    axioms = []
    for path in FILES:
        formatted = subprocess.check_output([S1, 'fmt', path])
        expect(path.read_bytes() == formatted)
        module, name, exports, imports, *decls = read(path)
        expect(module == 'module' and name == path.stem)
        for decl in decls:
            if decl[0] == 'axiom':
                expect(name == 'boot_axioms' and decl[-2][0] == 'pre' and decl[-1][0] == 'post')
                axioms.append(decl[1])
            else:
                expect(decl[0] == 'fn' and decl[1] not in functions)
                expect([x[0] for x in decl[-3:]] == ['spec', 'proof', 'body'])
                functions[decl[1]] = decl
    audit = subprocess.check_output([S1, 'audit', *FILES], text=True).splitlines()
    visible = [line.split()[1] for line in audit if line.startswith('(axiom ')]
    expect(visible == axioms and set(visible) == AXIOMS and len(visible) == len(AXIOMS))
    expect(not any('(body' in s or '(proof' in s for s in audit))
    return len(audit)


def boot_words(root):
    words = [0]*2048
    for depth in range(3):
        words[depth*512] = root + (depth+1)*PAGE + 3
    for i in range(512):
        if 16 <= i < 32:
            words[1536+i] = i*PAGE + 1
        if 32 <= i < 48 or 256 <= i < 320:
            words[1536+i] = NX + i*PAGE + 3
    return words


class Hardware:
    def __init__(self, statuses=(), fallback=0x60):
        self.statuses, self.fallback = deque(statuses), fallback
        self.log, self.regs, self.tx = [], {}, bytearray()
        self.ready, self.irq, self.cr3 = False, True, None
        self.mmio, self.pool = {}, None
        ops.update({name: getattr(self, name) for name in AXIOMS})

    def inb(self, port):
        if port != 0x3fd:
            raise ValueError(port)
        value = self.statuses.popleft() if self.statuses else self.fallback
        self.log.append(('in', port, value))
        self.ready = value != 255 and bool(value & 32)
        return value

    def outb(self, port, value):
        bounded(value, 8)
        self.log.append(('out', port, value))
        reg = port - 0x3f8
        if self.regs.get(3, 0) & 128 and reg in (0, 1):
            reg += 8
        if reg == 0:
            if not self.ready:
                raise ValueError('THR write before THRE')
            self.tx.append(value)
            self.ready = False
        self.regs[reg] = value

    def check_device(self, address):
        if address % 4 or not 0xf0000000 <= address < 0xf0001000:
            raise ValueError('invalid MMIO address')

    def mmio_write32(self, address, value):
        self.check_device(address)
        self.log.append(('write32', address, value))
        self.mmio[address] = bounded(value, 32)

    def mmio_read32(self, address):
        self.check_device(address)
        self.log.append(('read32', address))
        return self.mmio[address]

    def cli(self):
        self.irq = False
        self.log.append(('cli',))

    def hlt(self):
        self.log.append(('hlt',))

    def load_cr3(self, root):
        start = (root-POOL)//8
        expect(not self.irq and POOL <= root <= 0x13c000 and root % PAGE == 0)
        expect(list(self.pool[start:start+2048]) == boot_words(root))
        self.cr3 = root
        self.log.append(('cr3', root))


def device_contract():
    hw = Hardware()
    for address in [0xf0000000, 0xf0000ffc]:
        ops['mmio_write32'](address, 42)
        expect(ops['mmio_read32'](address) == 42)
        hw.mmio[address] = 0xffffffff
        expect(ops['mmio_read32'](address) == 0xffffffff)
        expect(hw.log[-3:] == [('write32', address, 42), ('read32', address), ('read32', address)])
    for address in [0xf0000001, 0xf0001000]:
        try:
            ops['mmio_write32'](address, 0)
        except ValueError:
            expect(address not in hw.mmio)
        else:
            raise AssertionError('invalid MMIO accepted')


def serial():
    hw = Hardware()
    run('uart_init')
    sequence = [(1,0), (3,128), (0,3), (1,0), (3,3), (2,199), (4,11)]
    expect(hw.log == [('out', 0x3f8+port, v) for port, v in sequence])
    expect(hw.regs[3] == 3 and hw.regs[1] == 0 and 115200//(hw.regs[8]+256*hw.regs[9]) == 38400)
    for status in range(256):
        hw = Hardware(fallback=status)
        should_send = bool(status & 32) and status != 255
        expect(run('send_byte', 42) == should_send)
        expect(hw.tx == (b'*' if should_send else b''))
        expect(len(hw.log) == (2 if should_send else 1 if status == 255 else 64))
    for delay in range(66):
        hw = Hardware([0]*delay)
        expect(run('send_byte', 255) == (delay < 64))
        expect(sum(event[0] == 'in' for event in hw.log) == min(delay+1, 64))
    for cut in range(65):
        hw = Hardware([32]*cut + [0]*64)
        q = bytearray(65)
        seq = rng.randbytes(64)
        for b in seq:
            expect(run('enqueue', q, b))
        expect(not run('enqueue', q, 42) and q[0] == 64 and q[1:] == seq)
        expect(run('drain', q) == cut and hw.tx == seq[:cut])
        expect(q[0] == 64-cut and q[1:1+q[0]] == seq[cut:])
        expect(run('drain', q) == 64-cut and not q[0] and hw.tx == seq)
        expect(run('drain', q) == 0 and hw.tx == seq)


def paging():
    for value in [0, 1, PAGE, 2**52-PAGE, 2**52, U64, *range(PAGE, 2*PAGE)]:
        expect(run('frame_ok', value) == (0 < value < 2**52 and value % PAGE == 0))
    for level, high, low in product(range(5), (0, NX), range(4096)):
        valid = (level < 4 and low % 2 and low < (512 if level == 0 else 64))
        expected = high + POOL + low if valid else 0
        expect(run('pack_entry', POOL, high+low, level) == expected)
    for bit in range(12, 63):
        expect(run('pack_entry', POOL, 1 + 2**bit, 0) == 0)
    for va in [0, 2**47-1, 2**47, 2**64-2**47-1, 2**64-2**47, U64,
               *(rng.getrandbits(64) for _ in range(256))]:
        expect(run('canonical', va) == (va < 2**47 or va >= 2**64-2**47))
        for level in range(4):
            expect(run('index_of', va, level) == va//(PAGE*512**level) % 512)

    root, va, target = 0x5000, 0xffffa12345678abc, 2**52-PAGE
    slots = [d*512 + va//(PAGE*512**(3-d)) % 512 for d in range(4)]
    tables = [0]*2048
    # Access mask bits 0/1/2 represent W/U/X. Enumerate every tuple of
    # ancestor and leaf rights; the effective rights are their intersection.
    for rights in product(range(8), repeat=4):
        for d, access in enumerate(rights):
            frame = target if d == 3 else root+(d+1)*PAGE
            tables[slots[d]] = frame + 1 + (access % 4)*2 + (0 if access >= 4 else NX)
        effective = rights[0] & rights[1] & rights[2] & rights[3]
        for request in range(8):
            actual = run('translate', tables, root, va, bool(request&1), bool(request&2), bool(request&4))
            expect(actual == (target+va%PAGE if request & ~effective == 0 else 0))
    for d, slot in enumerate(slots):
        for bit in [0, *range(52, 63)] + ([7, 12] if d < 3 else []):
            tables[slot] ^= 1 << bit
            expect(not run('translate', tables, root, va, False, False, False))
            tables[slot] ^= 1 << bit
    for r, address in [(root+1, va), (2**52-PAGE, va), (root, va & (2**48-1))]:
        expect(not run('translate', tables, r, address, False, False, False))
    expect(not run('translate', tables[:-1], root, va, False, False, False))

    tables = [U64]*2048
    run('boot_map', tables, root)
    expect(tables == boot_words(root))
    for i in range(512):
        address, rx = i*PAGE+4095, 16 <= i < 32
        rw = 32 <= i < 48 or 256 <= i < 320
        for flags, ok in [((False,False,False),rx or rw), ((True,False,False),rw),
                          ((False,False,True),rx), ((False,True,False),False)]:
            expect(run('translate', tables, root, address, *flags) == (address if ok else 0))


def entry():
    for mask in [0, U64, 0x1111111111111111, *(rng.getrandbits(64) for _ in range(512))]:
        used = [mask]
        free = [i for i in range(16) if (mask >> (4*i)) % 16 == 0]
        result = run('take_tables', used)
        expect(result == (POOL + free[0]*16384 if free else 0))
        expect(used == [mask + ((15 << (4*free[0])) if free else 0)])
    for available in range(17):
        hw = Hardware()
        pool = hw.pool = memoryview(array('Q', [U64]*32768))
        used = [U64 if available == 16 else U64 ^ (15 << (4*available))]
        q = bytearray(65)
        expect(run('kernel_entry', pool, used, q) == (available != 16))
        expect(hw.log[0] == ('cli',) and hw.log[-1] == ('hlt',) and not hw.irq)
        expect(hw.cr3 == (None if available == 16 else POOL + 16384*available))
        expect(hw.tx == (b'' if available == 16 else b'OK\n') and used[0] == U64)
        start = available*2048
        expect(all(x == U64 for x in pool[:start]) and all(x == U64 for x in pool[start+2048:]))
    hw = Hardware([32], fallback=0)
    hw.pool = memoryview(array('Q', [0]*32768))
    q = bytearray(65)
    expect(not run('kernel_entry', hw.pool, [0], q))
    expect(hw.cr3 == POOL and hw.tx == b'O' and q[:3] == b'\x02K\n')
    expect(hw.log[-1] == ('hlt',))


if __name__ == '__main__':
    lines = load()
    device_contract()
    serial()
    paging()
    entry()
    print('blade_loc', sum(len(f.read_text().splitlines()) for f in FILES))
    print('spec_audit_lines', lines)
    print('hardware_axioms_count', len(AXIOMS))
    print('oracle_tests_passed', passed)
    print('canon_fmt_exact', 1)
