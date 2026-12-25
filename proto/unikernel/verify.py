"""Check the emitted image, then execute its bytes in a closed hardware model."""
from pathlib import Path
from struct import unpack_from
import os
import subprocess


BASE = 0x400000
PAGE = 4096
NX = 1 << 63
VGA = 0xb8000
UART = 0x3f8
EFER = 0xc0000080
ELF = Path('build/kernel.elf')
TRUST = Path('build/trust.sexpr')
checks = set()


def require(ok, name):
    if not ok:
        raise ValueError(name)
    checks.add(name)


def tool(*args):
    return subprocess.check_output([*args, ELF], env={**os.environ, 'LC_ALL': 'C'}, text=True)


def headers(data):
    def read(fmt, off):
        return unpack_from('<'+fmt, data, off)

    ident, et, arch, version, entry, ph, sh, flags, *fields = read('16sHHIQQQIHHHHHH', 0)
    require(ident == b'\x7fELF\x02\x01\x01' + bytes(9), 'ELF64 little endian')
    require((et, arch, version, flags) == (2,62,1,0), 'ET_EXEC x86_64')
    require(fields == [64,56,2,64,9,8], 'ELF table dimensions')
    require(entry == BASE+256 and ph == 64 and sh+9*64 == len(data), 'ELF offsets')
    require(read('II6Q', ph) == (1,5,0,BASE,BASE,PAGE,PAGE,PAGE), 'RX segment')
    require(read('II6Q', ph+56) == (1,6,PAGE,BASE+PAGE,BASE+PAGE,6*PAGE,10*PAGE,PAGE),
            'RW and zero fill')
    sections = [read('II4QIIQQ', sh+64*i) for i in range(9)]
    require(not any(sections[0]), 'null section')
    require(sections[-1][1:5] == (3,0,0,7*PAGE), 'section strings')
    names = data[7*PAGE:sh]
    expected = [('.multiboot2',192,2), ('.boot32',256,6), ('.text',512,6), ('.gdt',2048,2),
                ('.pgtables',PAGE,3), ('.idt',6*PAGE,3), ('.stack',7*PAGE,3)]
    for i,(name,off,flags) in enumerate(expected,1):
        key, stype, sf, va, pos, size, _, _, align, _ = sections[i]
        require(names[key:].split(b'\0',1)[0].decode() == name, 'section names')
        require(va == BASE+off and pos == off and va%align == 0, 'section addresses')
        require((sf, stype) == (flags, 8 if name == '.stack' else 1), 'section flags')
        require(0 < size <= (expected[i][1] if i < 7 else 11*PAGE)-off, 'disjoint sections')
    require([s[5] for s in sections[5:8]] == [5*PAGE,PAGE,4*PAGE], 'physical extents')
    mb = sections[1][4]
    magic, isa, size, check = read('4I',mb)
    require(mb%8 == 0 and mb+size <= 32768, 'MB2 discovery window')
    require((magic,isa,size) == (0xe85250d6,0,40), 'MB2 header')
    require((magic + isa + size + check) % 2**32 == 0, 'MB2 checksum')
    require(read('HHIII',mb+16) == (3,0,12,entry,0), 'MB2 entry tag')
    require(read('HHI',mb+32) == (0,0,8), 'MB2 end tag')
    return {expected[i-1][0]: sections[i][3:6] for i in (2,3)}


def tables(data):
    # Walk every present entry, not just the addresses expected to translate.
    maps = {}
    visited = set()

    def walk(addr, level, prefix):
        require(addr not in visited and BASE+PAGE <= addr < BASE+6*PAGE, 'table ownership')
        visited.add(addr)
        for i, entry in enumerate(unpack_from('<512Q',data,addr-BASE)):
            if not entry:
                continue
            va = prefix | (i << (12+9*(level-1)))
            if level > 1:
                require(entry & (NX|4095) == 3, 'present supervisor table')
                walk(entry-3,level-1,va)
            else:
                require(entry & ~(NX|4095) == va, 'leaf identity mapping')
                maps[va] = entry & (NX|4095)

    walk(BASE+PAGE,4,0)
    require(len(visited) == 5, 'complete four-level traversal')
    expected = {BASE: 1, VGA: NX|27, **{BASE+i*PAGE: NX|3 for i in range(1,11)}}
    require(maps == expected, 'exact supervisor W^X and VGA page set')
    require(unpack_from('<HI',data,0x818) == (23,BASE+0x800), 'GDTR')
    require(unpack_from('<3Q',data,0x800) == (0,0x00af9b000000ffff,0x00cf93000000ffff),
            'GDT selectors and accessed bits')
    require(unpack_from('<HQ',data,0x820) == (4095,BASE+6*PAGE), 'IDTR')
    gates = [unpack_from('<HHHHII',data,6*PAGE+16*i) for i in range(256)]
    low, sel, attr, mid, high, reserved = gates[0]
    require(all(g == gates[0] for g in gates), 'uniform IDT gates')
    require((sel,attr,high,reserved) == (8,0x8e00,0,0), 'DPL0 interrupt gates')
    handler = (mid<<16)|low
    require(data[handler-BASE:handler-BASE+4] == b'\xfa\xf4\xeb\xfc', 'fail-stop stub')
    return handler


# Independent opcode contracts. PIO ranges are resolved from DX by simulation.
OPS = {bytes.fromhex(b): (name, mn) for b,name,mn in (
    ('fa','cli','cli'), ('fb','sti','sti'), ('f4','hlt','hlt'),
    ('0f20e0','read_cr4','mov'), ('0f22e0','write_cr4','mov'),
    ('0f22d8','write_cr3','mov'), ('0f20c0','read_cr0','mov'), ('0f22c0','write_cr0','mov'),
    ('0f32','rdmsr','rdmsr'), ('0f30','wrmsr','wrmsr'), ('ea000240000800','far64','jmp'),
    ('0f011518084000','lgdt','lgdt'), ('0f011d09060000','lidt','lidt'),
    ('8ed8','set_ds','mov'), ('8ec0','set_es','mov'), ('8ed0','set_ss','mov'),
    ('ee','outb','out'), ('ec','inb','in'), ('66c702420f','vga_write16','mov'),
    ('668b02','vga_read16','mov'))}
RESOURCE = {'rdmsr': ('msr',EFER,EFER+1), 'wrmsr': ('msr',EFER,EFER+1),
            'write_cr3': ('ram',BASE+PAGE,BASE+6*PAGE),
            'lgdt': ('ram',BASE+0x818,BASE+0x81e), 'lidt': ('ram',BASE+0x820,BASE+0x82a),
            'vga_write16': ('mmio',VGA,VGA+2), 'vga_read16': ('mmio',VGA,VGA+2)}


def audit(data, sections, manifest):
    records = [line.strip('()').split() for line in manifest.splitlines()]
    require(records[:4] == [['assume','multiboot2','flat32','0x400000','0x40b000'],
            ['assume','cpu','x86_64','pae','nx','msr','four_levels'],
            ['assume','uart','16550','0x3f8','0x400'],
            ['assume','vga','text_uc','0xb8000','0xb9000']], 'platform boundary')
    trust = {}
    for tag,name,mode,a,b,kind,x,y in records[4:]:
        pc = int(a,0)
        require(tag == 'axiom' and pc not in trust, 'unique axiom sites')
        trust[pc] = (name,int(mode),int(b,0),kind,int(x,0),int(y,0))
    code = {}
    effects = set()
    for section, mode, machine in [('.boot32',32,'i386'),('.text',64,'i386:x86-64')]:
        start,pos,size = sections[section]
        pc = start
        dis = tool('objdump','-d','-Mintel','-m'+machine,'-j',section,'--insn-width=15')
        for line in dis.splitlines():
            if ':\t' not in line:
                continue
            address, raw, op = line.strip().split('\t',2)
            ins = bytes.fromhex(raw)
            require(pc == int(address[:-1],16) and ins == data[pc-BASE:pc-BASE+len(ins)],
                    'objdump bytes match image')
            code[pc] = ins
            if ins in OPS:
                expected, mnemonic = OPS[ins]
                require(op.startswith(mnemonic), 'privileged instruction disassembly')
                require(pc in trust and trust[pc][:3] == (expected,mode,pc+len(ins)),
                        'effect span and mode')
                if expected not in ('inb','outb'):
                    require(trust[pc][3:] == RESOURCE.get(expected,('cpu',0,0)), 'resource interval')
                effects.add(pc)
            else:
                require(ins.startswith((b'\x81\xf8',b'\x0f\x85',b'\x83\xc8',b'\x81\xc8',
                    b'\xf6\xc0',b'\xff\xc9',b'\x66\x81\xf8')) or
                    ins[0] in (0xb8,0xb9,0xba,0xbc,0xb0,0x75,0xe9,0xeb), 'ordinary whitelist')
            pc += len(ins)
        require(pc == start + size, 'complete disassembly')
    require(effects == trust.keys(), 'no missing or extra effects')
    require(set(row[0] for row in trust.values()) == {x[0] for x in OPS.values()}, 'axiom kinds')
    return code,trust


def simulate(code, trust, magic=0x36d76289, stall=False, vga_fault=False):
    pc, eax, ecx, edx, esp = BASE+256, magic, 0, 0, 0
    cr0, cr3, cr4, efer = 1, 0, 0, 0
    gdt = idt = interrupts = long_mode = zero = False
    segments = set()
    writes, polls, vga = [], 0, 0
    for _ in range(500000):
        ins = code[pc]
        hw = OPS.get(ins,('',))[0]
        following = pc+len(ins)
        imm = int.from_bytes(ins[1:],'little')
        if hw:
            require(trust[pc][1] == (64 if long_mode else 32), 'CPU execution mode')
        if hw == 'cli': interrupts = False
        elif hw == 'sti':
            require(idt and esp == BASE+11*PAGE, 'interrupt readiness')
            interrupts = True
        elif hw == 'hlt': return pc,interrupts,writes,polls,vga
        elif hw == 'lgdt': gdt = True
        elif hw == 'read_cr4': eax = cr4
        elif hw == 'write_cr4': cr4 = eax
        elif hw == 'write_cr3': cr3 = eax
        elif hw == 'rdmsr':
            require(ecx == EFER, 'EFER read')
            eax,edx = efer,0
        elif hw == 'wrmsr':
            require(ecx == EFER and edx == 0, 'EFER write')
            efer = eax
        elif hw == 'read_cr0': eax = cr0
        elif hw == 'write_cr0':
            require(cr4 == 32 and cr3 == BASE+PAGE and efer == 0x900, 'paging prerequisites')
            cr0 = eax
        elif hw == 'far64':
            require(gdt and cr0 == 0x80010001, 'far jump after PG and WP')
            long_mode = True
            following = imm & 0xffffffff
        elif hw.startswith('set_'):
            require(eax == 16, 'data selector')
            segments.add(hw)
        elif hw == 'lidt':
            require(len(segments) == 3 and following+int.from_bytes(ins[3:],'little') == BASE+0x820,
                    'IDTR addressing')
            idt = True
        elif hw in ('inb','outb'):
            require(trust[pc][3:] == ('pio',edx,edx+1) and UART <= edx < UART+8, 'PIO range')
            if hw == 'inb':
                require(edx == UART+5, 'UART status register')
                polls += 1
                eax = 0 if stall or polls%2 else 32
            else:
                writes.append((edx-UART,eax & 255))
        elif hw.startswith('vga_'):
            require(edx == VGA, 'volatile MMIO address')
            if hw == 'vga_write16': vga = int.from_bytes(ins[-2:],'little')
            else: eax = vga ^ vga_fault
        elif ins[0] == 0xb8: eax = imm
        elif ins[0] == 0xb9: ecx = imm
        elif ins[0] == 0xba: edx = imm
        elif ins[0] == 0xbc: esp = imm
        elif ins[0] == 0xb0: eax = (eax & ~255) | imm
        elif ins.startswith((b'\x83\xc8',b'\x81\xc8')): eax |= imm>>8
        elif ins.startswith(b'\x81\xf8'): zero = eax == imm>>8
        elif ins.startswith(b'\x66\x81\xf8'): zero = eax & 65535 == imm>>16
        elif ins.startswith(b'\xf6\xc0'): zero = eax & ins[-1] == 0
        elif ins == b'\xff\xc9':
            ecx = (ecx-1) & 0xffffffff
            zero = ecx == 0
        elif ins[0] in (0x75,0xeb,0xe9) or ins[:2] == b'\x0f\x85':
            if ins[0] in (0xeb,0xe9) or not zero:
                following += int.from_bytes(ins[2 if ins[0] == 15 else 1:],'little',signed=True)
        else: raise ValueError(f'unmodeled opcode {ins.hex()}')
        pc = following
    raise ValueError('no bounded halt')


def main():
    data = ELF.read_bytes()
    manifest = TRUST.read_text()
    readelf = tool('readelf','-hlSW')
    require('ELF64' in readelf and '0x400100' in readelf, 'readelf header')
    require(readelf.count('LOAD ') == 2 and 'INTERP' not in readelf and 'DYNAMIC' not in readelf,
            'no OS loader')
    sections = headers(data)
    handler = tables(data)
    code, trust = audit(data, sections, manifest)
    pc, enabled, writes, polls, vga = simulate(code, trust)
    require(enabled and code[pc] == b'\xf4', 'idle with interrupts')
    require(writes[:8] == [(3,3),(1,0),(3,128),(0,1),(1,0),(3,3),(2,199),(4,11)], 'UART setup')
    require(writes[8:] == [(0,c) for c in b'Blade\r\n'] and polls == 14, 'serial output')
    require(vga == 0x0f42, 'VGA text cell')
    require(simulate(code,trust,magic=0)[1:] == (False,[],0,0), 'invalid boot magic halt')
    require(simulate(code,trust,stall=True)[:4] == (handler+1,False,writes[:8],65536), 'UART timeout')
    require(simulate(code,trust,vga_fault=True)[:2] == (handler+1,False), 'MMIO readback failure')
    for name, test in [('bad MB2 checksum',lambda: headers(flip(data,204))),
                       ('extra page',lambda: tables(flip(data,4*PAGE))),
                       ('missing axiom',lambda: audit(data,sections,manifest.rsplit('\n',2)[0])),
                       ('wrong port',lambda: simulate(*audit(data,sections,manifest.replace(
                           'pio 0x3fd 0x3fe','pio 0x3fc 0x3fd',1))))]:
        try:
            test()
        except ValueError:
            checks.add(name)
        else:
            raise AssertionError(name)
    print('hardware_axioms_count=%d checks_passed=%d' % (len({x[0] for x in trust.values()}),len(checks)))


def flip(data, n):
    raw = bytearray(data)
    raw[n] ^= 1
    return bytes(raw)


if __name__ == '__main__':
    main()
