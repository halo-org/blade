"""Audit the generated containers without executing privileged instructions."""
from pathlib import Path
from struct import pack, unpack_from
from subprocess import check_output, run
import re

BASE = 0x100000
PAGE = 4096
ROOT = BASE + 2*PAGE
STACK = BASE + 6*PAGE
VGA = 0xb8000


def container(path, entry, loads):
    data = Path(path).read_bytes()
    assert data[:7] == b'\x7fELF\2\1\1'
    assert unpack_from('<HHIQQ',data,16) == (2,62,1,entry,64)
    assert unpack_from('<HHH',data,52) == (64,56,len(loads))
    for i, (flags,off,va,n,mem) in enumerate(loads):
        assert unpack_from('<II6Q',data,64+56*i) == (1,flags,off,va,va,n,mem,PAGE)
        assert off % PAGE == va % PAGE and off+n <= len(data) and n <= mem
    report = check_output(['readelf','-hWlS',path], text=True)
    assert 'ELF64' in report and 'X86-64' in report and hex(entry) in report
    assert report.count(' LOAD ') == len(loads)
    assert 'INTERP' not in report and 'DYNAMIC' not in report and 'RWE' not in report
    return data


def layout(elf, flat):
    assert flat == elf[PAGE:] and len(flat) == 0x1200
    hdr = unpack_from('<16I',flat)
    assert hdr[:3] == (0xe85250d6,0,64) and sum(hdr[:4]) % (1<<32) == 0
    assert hdr[4:] == (2,24,BASE,BASE,BASE+len(flat),STACK+2*PAGE,
                       3,12,BASE+64,0,0,8)
    assert 0 <= elf.find(flat[:64]) < 32768 and elf.find(flat[:64]) % 8 == 0
    assert unpack_from('<3Q',flat,464) == (0,0xaf9b000000ffff,0xcf93000000ffff)
    assert unpack_from('<HIHQ',flat,488) == (23,BASE+464,4095,BASE+512)
    for i in range(256):
        lo,seg,ist,attr,mid,high,res = unpack_from('<HHBBHII',flat,512+16*i)
        assert (lo | mid<<16 | high<<32,seg,ist,attr,res) == (BASE+448,8,0,0x8e,0)
    sh, = unpack_from('<Q',elf,40)
    width,count,strings = unpack_from('<HHH',elf,58)
    assert width == 64 and count == 10 and strings == 9
    names, = unpack_from('<Q',elf,sh+width*strings+24)
    sections = {}
    for i in range(1,strings):
        start,typ,flags,addr,off,n = unpack_from('<II4Q',elf,sh+width*i)
        name = elf[names+start:].split(b'\0',1)[0].decode()
        assert typ == (8 if addr >= ROOT else 1)
        if typ == 1:
            assert off == PAGE+addr-BASE and off+n <= len(elf)
        sections[name] = (flags,addr,n)
    assert sections == {
        '.multiboot2': (2,BASE,64), '.boot32': (6,BASE+64,201),
        '.text': (6,BASE+384,58), '.fault': (6,BASE+448,3),
        '.descriptors': (2,BASE+464,48), '.idt': (2,BASE+512,PAGE),
        '.paging': (3,ROOT,4*PAGE), '.stack': (3,STACK,2*PAGE)}
    return sections


def decode(path,bits,start,end,section=None):
    args = ['objdump','-Mintel','--insn-width=16','-m','i386:x86-64' if bits == 64 else 'i386']
    if section:
        args += ['-d','-j',section]
    else:
        args += ['-D','-b','binary','--adjust-vma=4194304','--start-address='+str(start)]
    lines = check_output([*args,path],text=True).splitlines()
    pc = start
    for line in lines:
        m = re.match(r'\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)',line)
        if not m:
            continue
        address,encoded,disasm = m.groups()
        op = bytes.fromhex(encoded)
        assert int(address,16) == pc and '(bad)' not in disasm and op
        yield pc,op,disasm.split()[0]
        pc += len(op)
    assert pc == end


# Decode the effect from the actual instruction, independently of the emitter.
# No extra "asm" entry can authorize a new instruction or an extra I/O site.
PURE = set('31ed 488d742408 488d54fe08 e809000000 89c7 b8e7000000 89f8 4885c9 7405 '
           '01c8 c3 fc 3d8962d736 7403 ebfd bf00201000 31c0 b900100000 b820000000 '
           'b800201000 b9800000c0 0d00090000 0d00000180 66b81000 bb00800b00 '
           '660d0007 b042 66bafd03 a820 7407 66baf803'.split())
EFFECT = {
    '488b3c24': ('read-argc',0,8), '488b4e08': ('read-argv',8,16),
    '488b0a': ('read-envp',0,8), '0fb609': ('read-string',0,1),
    '0f05': ('exit-group',231,232), 'fa': ('interrupts-off',0,0), 'f4': ('halt',0,0),
    'f3ab': ('page-clear',ROOT,STACK), '0f0115e8011000': ('load-gdt',BASE+488,BASE+494),
    '0f22e0': ('set-cr4',4,5), '0f22d8': ('set-cr3',3,4),
    '0f32': ('read-efer',0xc0000080,0xc0000081), '0f30': ('write-efer',0xc0000080,0xc0000081),
    '0f20c0': ('read-cr0',0,1), '0f22c0': ('set-cr0',0,1),
    'ea800110000800': ('far-entry',BASE+384,BASE+385),
    '8ed8': ('set-ds',16,17), '8ec0': ('set-es',16,17), '8ed0': ('set-ss',16,17),
    'bc00801000': ('set-stack',STACK,STACK+8192), '0f011d58000000': ('load-idt',BASE+494,BASE+504),
    '668b03': ('mmio-read16',VGA,VGA+2), '668903': ('mmio-write16',VGA,VGA+2),
    'ec': ('inb',0x3fd,0x3fe), 'ee': ('outb',0x3f8,0x3f9),
}


def audit(linux,flat,sections,kernel="kernel.elf"):
    rows = []
    tables = bytearray(4*PAGE)
    regions = [('linux',64,0x400078,len(linux)-120,None)]
    for name,(flags,start,size) in sections.items():
        if flags & 4:
            regions.append(('kernel',32 if name == '.boot32' else 64,start,size,name))
    for target,bits,start,n,section in regions:
        path = kernel if section else 'startup.elf'
        regs = {}
        raw = flat if section else linux
        base = BASE if section else 0x400000
        for pc,op,mnemonic in decode(path,bits,start,start+n,section):
            assert raw[pc-base:pc-base+len(op)] == op
            code = op.hex()
            if code.startswith('c705'):
                assert bits == 32 and mnemonic == 'mov'
                addr,value = unpack_from('<II',op,2)
                assert ROOT <= addr <= STACK-4 and addr % 4 == 0
                tables[addr-ROOT:addr-ROOT+4] = pack('<I',value)
                kind,lo,hi = 'page-write',addr,addr+4
            elif code in EFFECT:
                kind,lo,hi = EFFECT[code]
            else:
                assert code in PURE, (hex(pc),code,mnemonic)
                kind,lo,hi = 'asm',0,0
            assert mnemonic != 'syscall' or target == 'linux'
            if len(op)==5 and 0xb8 <= op[0] <= 0xbf:
                regs[op[0]-0xb8] = int.from_bytes(op[1:],'little')
            if op.startswith(b'\x66\xba'):
                regs[2] = int.from_bytes(op[2:],'little')
            if kind in ('inb','outb'):
                assert mnemonic == kind[:-1] and regs[2] == lo
            if kind.startswith('mmio-'):
                assert regs[3] == lo
            if kind in ('read-efer','write-efer'):
                assert regs[1] == lo
            if kind == 'set-cr4':
                assert regs[0] == 0x20
            if kind == 'set-cr3':
                assert regs[0] == ROOT
            if kind == 'page-clear':
                assert regs[7] == ROOT and regs[1]*4 == STACK-ROOT
            rows.append(f'{target}\t{bits}\t{pc:x}\t{pc+len(op):x}\t{kind}\t{lo:x}\t{hi:x}\t{code}')
    # Check actual four-level tables, including every absent page and NX.
    expected = bytearray(len(tables))
    for j in range(3):
        expected[j*PAGE:j*PAGE+8] = pack('<Q',ROOT+(j+1)*PAGE+3)
    for va,flags in ((BASE,1),(BASE+PAGE,1),(VGA,27),(STACK,3),(STACK+PAGE,3)):
        p = 3*PAGE+8*(va//PAGE)
        expected[p:p+8] = pack('<Q',va|flags|((va != BASE)<<63))
    assert tables == expected
    return rows


def reject(operation,*args):
    try:
        operation(*args)
    except AssertionError:
        return
    raise AssertionError('accepted mutation')


def check_manifest(expected,actual):
    assert actual == expected


def main():
    linux = container('startup.elf',0x400078,[(5,0,0x400000,180,180)])
    elf = container('kernel.elf',BASE+64,[(5,PAGE,BASE,4608,4608),(6,0,ROOT,0,6*PAGE)])
    flat = Path('kernel.flat').read_bytes()
    sections = layout(elf,flat)
    expected = audit(linux,flat,sections)
    manifest = Path('trust.tsv').read_text().splitlines()
    check_manifest(expected,manifest)
    for i in range(len(expected)):
        reject(check_manifest,expected,manifest[:i]+manifest[i+1:])
    reject(check_manifest,expected,[x.replace('3fd\t3fe','3fc\t3fd') for x in manifest])
    for off in (0,12,36,48,488,494,512+5,4607):
        alt = bytearray(flat)
        alt[off] ^= 1
        reject(layout,elf[:PAGE]+alt,alt)
    # Swap known-good port immediates: checking only an opcode whitelist
    # would miss this. Also test a changed PTE and an undeclared instruction.
    for needle,replacement in [('66bafd03','66baf803'),('66baf803','66bafd03'),
                               ('03301000','02301000'),('668903','909090')]:
        alt = flat.replace(bytes.fromhex(needle),bytes.fromhex(replacement),1)
        assert alt != flat
        candidate = Path('mutant.elf')
        candidate.write_bytes(elf[:PAGE]+alt)
        reject(audit,linux,alt,sections,str(candidate))
        candidate.unlink()
    for argv in ([],[''],['A'],['!','more','args']):
        for env in ({},{'BLADE':'yes'},{'Z':'','A':'x'}):
            ret = run(['./startup.elf',*argv],env=env,capture_output=True,timeout=3)
            arg = ord(argv[0][0]) if argv and argv[0] else 0
            first = ord(next(iter(env))[0]) if env else 0
            assert ret.returncode == (len(argv)+1+arg+first)%256 and not ret.stdout and not ret.stderr
    print(f'linux_nostdlib_elf_bytes={len(linux)} baremetal_kernel_elf_bytes={len(elf)} flat_bytes={len(flat)}')
    print(f'axiom_isolation_pass=1 sites={len(manifest)} mutations={len(manifest)+13} native_cases=12')


if __name__ == '__main__':
    main()
