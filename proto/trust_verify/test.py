"""Build ELF and proof fixtures, independently reconstruct every digest, and replay."""
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack_from, pack_into
import subprocess
import sys
import tempfile

TOOL = Path(sys.argv[1]).resolve()
BUILD = Path(sys.argv[2]).resolve()
HERE = Path(__file__).resolve().parent
SEED = HERE.parents[1]/'seed'
HEX = bytes.fromhex
BASE = 0x400000
MODEL = sha256((HERE/'model.h').read_bytes()+bytes(1)+(HERE/'model.c').read_bytes()).digest()


def run(*args, error=None):
    proc = subprocess.run([TOOL,*args], text=True, capture_output=True, timeout=10)
    assert not proc.stderr, proc.stderr
    assert proc.returncode == (0 if error is None else 1), (args,proc)
    if error is not None:
        assert proc.stdout.startswith('rejected '+error), (args, proc.stdout)
    return proc.stdout


def regions(elf):
    ph = unpack_from('<Q',elf,32)[0]
    for i in range(unpack_from('<H',elf,56)[0]):
        typ, flags, off, va, _, n = unpack_from('<II4Q',elf,ph+i*56)
        if typ == 1 and flags & 1:
            yield off, va, n


def op(kind, a=0, b=0, k=0):
    return pack('<BBBQ',kind,a,b,k)


def header(kind,name,va,n):
    return pack('<BBQI',kind,len(name),va,n)+name.encode('ascii')


def proof(ops,result,hints):
    return (bytes([len(ops),result])+b''.join(ops)+pack('<H',len(hints))+
            b''.join(bytes([length,reg]) for length,reg in hints))


def bundle(records):
    return b'BLPROOF1'+pack('<H',len(records))+b''.join(records)


def reconstruct(elf,records):
    layout = list(regions(elf))
    output = bytearray(b'BLTRUST1'+MODEL+sha256(elf).digest()+sha256(bundle(records)).digest())
    output.extend(elf[24:32]+pack('<HH',len(layout),len(records)))
    for off,va,n in layout:
        output.extend(pack('<QQQ',off,va,n)+sha256(elf[off:off+n]).digest())
    for record in records:
        kind, length, address, size = unpack_from('<BBQI',record)
        off,va,n = next(s for s in layout if s[1] <= address < s[1]+s[2])
        assert address+size <= va+n
        start = off+address-va
        code = sha256(elf[start:start+size]).digest()
        h = record[:14+length]
        output.extend(h+code)
        if kind == 0:
            cert = record[len(h):]
            mir = cert[:2+11*cert[0]]
            output.extend(sha256(mir).digest())
            output.extend(sha256(b'BLREPLAY1'+MODEL+h+code+cert).digest())
    return bytes(output)


def certify(tmp,elf,records,stem='example'):
    binary,side,tree = (tmp/(stem+suffix) for suffix in ('.elf','.tm','.proof'))
    side.unlink(missing_ok=True)
    binary.write_bytes(elf)
    tree.write_bytes(bundle(records))
    expected = reconstruct(elf,records)
    root = sha256(expected).hexdigest()
    report = run('make',binary,side,tree)
    assert side.read_bytes() == expected
    assert 'root_sha256='+root in report and 'isa_sha256='+MODEL.hex() in report
    assert run('check',binary,side,tree,root) == report.replace('trust=created','trust=pinned')
    assert run('check',binary,side,tree) == report.replace('trust=created','trust=sidecar')
    binary.chmod(0o700)
    return binary,side,tree,root,report


def assembled(tmp):
    def seed(name):
        data = (SEED/(name+'.hex')).read_text().splitlines()
        return HEX(' '.join(line.partition('#')[0] for line in data))
    hex0,asm = tmp/'hex0',tmp/'asm0'
    hex0.write_bytes(seed('hex0'))
    hex0.chmod(0o700)
    asm.write_bytes(subprocess.check_output([hex0],input=(SEED/'asm0.hex').read_bytes()))
    assert asm.read_bytes() == seed('asm0')
    asm.chmod(0o700)
    program = b'''mov rdi 2
mov rsi 3
mov rdx 7
mov rcx 11
call work
mov rdi rax
mov rax 60
syscall
:work mov rax rsi
add rax rdi
imul rax rdx
xor rax rcx
ret
'''
    elf = subprocess.check_output([asm],input=program)
    assert elf[-14:] == HEX('4889f0 4801f8 480fafc2 4831c8 c3')
    cert = proof([op(1,0,1),op(3,4,2),op(6,5,3)],6,[(3,1),(3,4),(4,5),(3,6),(1,6)])
    records = [header(6,'elf64',BASE,120),header(1,'_start',BASE+120,25),
               header(2,'exit',BASE+145,10),header(0,'work',BASE+155,14)+cert]
    binary,side,tree,root,report = certify(tmp,elf,records)
    assert subprocess.run([binary],timeout=2).returncode == ((2+3)*7 ^ 11)
    assert 'axiom_count=3 axiom_bytes=155 verified_functions=1 verified_bytes=14' in report
    assert 'verified_pct=8.28' in report
    print('asm0_manifest_bytes=%d native_result=%d' % (side.stat().st_size,((2+3)*7 ^ 11)))
    run('make',binary,side,tree,error='create')
    run('check',binary,side,tree,'0'*64,error='root')
    run('check',binary,side,tree,'1',error='invalid-root')
    run('check',binary,side,tree,'!'*64,error='invalid-root')
    rejected = 0
    for path in (binary,tree,side):
        original = path.read_bytes()
        for i in range(len(original)):
            changed = bytearray(original)
            changed[i] ^= 1
            path.write_bytes(changed)
            run('check',binary,side,tree,error='')
            rejected += 1
        for changed in (original[:-1], original+b'x', b''):
            path.write_bytes(changed)
            run('check',binary,side,tree,error='')
            rejected += 1
        path.write_bytes(original)
    total = sum(p.stat().st_size+3 for p in (binary,tree,side))
    # The translation must fail even if no sidecar was previously pinned.
    altered = bytearray(elf)
    altered[-10] = 0x29  # substitute SUB for ADD
    binary.write_bytes(altered)
    run('make',binary,tmp/'bad.tm',tree,error='translation')
    # Grow both ELF and region to hide a trailing instruction behind RET.
    altered = bytearray(elf+b'P')
    pack_into('<QQ',altered,96,len(altered),len(altered))
    binary.write_bytes(altered)
    run('make',binary,tmp/'bad.tm',tree,error='incomplete-coverage')
    tree.write_bytes(bundle(records[:-1]+[header(0,'work',BASE+155,15)+cert]))
    run('make',binary,tmp/'bad.tm',tree,error='translation')
    binary.write_bytes(elf)
    # Remove the exit declaration or make its first byte overlap the entry.
    tree.write_bytes(bundle(records[:2]+records[3:]))
    run('make',binary,tmp/'bad.tm',tree,error='coverage')
    tree.write_bytes(bundle(records[:2]+[header(2,'exit',BASE+144,11)]+records[3:]))
    run('make',binary,tmp/'bad.tm',tree,error='coverage')
    tree.write_bytes(bundle(records))
    forged = bytearray(side.read_bytes())
    forged[-32] ^= 0x80  # direct proof-hash forgery
    side.write_bytes(forged)
    run('check',binary,side,tree,error='manifest')
    # Even a freshly consistent sidecar cannot replace the pinned trust root.
    escalated = records[:-1]+[header(4,'work',BASE+155,14)]
    other = tmp/'replacement.tm'
    tree.write_bytes(bundle(escalated))
    run('make',binary,other,tree)
    run('check',binary,other,tree,root,error='root')
    return rejected+7,total+7


def make_elf(code):
    # First executable segment calls the second, then exits with EAX.
    start = HEX('bf03000000 e8f60f0000 89c7 b83c000000 0f05')
    data = bytearray(8192)
    data[:7] = HEX('7f454c46020101')
    pack_into('<HHIQQQIHHHHHH',data,16,2,62,1,BASE+4096,64,0,0,64,56,2,0,0,0)
    for j,n in enumerate([len(start),len(code)]):
        off = 4096*(j+1)
        pack_into('<IIQQQQQQ',data,64+56*j,1,5,off,BASE+off,0,n,n,4096)
    data[4096:4096+len(start)] = start
    data.extend(code)
    return data


def entry():
    return [header(1,'_start',BASE+4096,10),header(2,'exit',BASE+4106,9)]


def model_cases(tmp):
    tested = 0
    for machine,kind,result in [('4c01d0',1,8),('492bc2',2,-2),('490fafc2',3,15),
                                ('4c21d0',4,1),('490bc2',5,7),('4c31d0',6,6)]:
        encoded = HEX(machine)
        code = HEX('4889f8 49ba')+pack('<Q',5)+encoded+bytes([195])
        cert = proof([op(0,k=5),op(kind,0,4)],5,[(3,0),(10,4),(len(encoded),5),(1,5)])
        rec = header(0,'binary',BASE+8192,len(code))+cert
        exe = certify(tmp,make_elf(code),entry()+[rec])[0]
        assert subprocess.run([exe],timeout=2).returncode == result%256
        tested += 1
    for machine,spec,result in [('48c1e043',op(7,k=3),24),('48d1e8',op(8,k=1),1),
                                ('48f7d0',op(9),~3),('48f7d8',op(10),-3),
                                ('48c7c0ffffffff',op(0,k=2**64-1),-1),
                                ('b8ffffffef',op(0,k=0xefffffff),-1)]:
        encoded = HEX(machine)
        code = HEX('488bc7')+encoded+bytes([195])
        cert = proof([spec],4,[(3,0),(len(encoded),4),(1,4)])
        rec = header(0,'unary',BASE+8192,len(code))+cert
        exe = certify(tmp,make_elf(code),entry()+[rec])[0]
        assert subprocess.run([exe],timeout=2).returncode == result%256
        tested += 1
    bad = [
        ('4889fb',[],0,0),                 # Clobber a callee-saved register.
        ('4889e0',[],0,0),                 # Undeclared input RSP.
        ('488b07',[],0,0),                 # Memory instead of a register.
        ('eb0190',[],0,0),                 # Unmodeled control transfer.
        ('4889f8',[op(1,4,0)],4,4),      # Cyclic SSA use.
        ('4889f8',[op(1,0,1)],4,0),      # Unproved result.
        ('4889f8',[],1,0),                 # ABI return mismatch.
        ('4889f8',[],0,255),               # Unknown hint ID.
    ]
    for machine,ops,ret,hint in bad:
        code = HEX(machine+' c3')
        cert = proof(ops,ret,[(len(code)-1,hint),(1,ret)])
        rec = header(0,'invalid',BASE+8192,len(code))+cert
        path,tree = tmp/'wrong.elf',tmp/'wrong.proof'
        path.write_bytes(make_elf(code))
        tree.write_bytes(bundle(entry()+[rec]))
        run('make',path,tmp/'bad.tm',tree,error='translation')
    print('native_model_cases=%d invalid_model_cases_rejected=%d' % (tested,len(bad)))


def bulk(tmp):
    # 1024 live, 1024-byte arithmetic chains. The proof binds every new
    # register value, not merely a checksum or a function boundary.
    data = bytearray()
    records = entry()
    result = 3
    for i in range(1024):
        ops, hints = [], [(3,0)]
        function = bytearray(HEX('4889f8'))
        last = 0
        for j in range(4):
            k = (i+1)*0x100000001 + 2*j
            function.extend(HEX('49ba')+pack('<Q',k))
            val = 4+len(ops)
            ops.append(op(0,k=k))
            hints.append((10,val))
            for _ in range(61+(j==0)):
                function.extend(HEX('490fafc2'))
                ops.append(op(3,last,val))
                last = 3+len(ops)
                hints.append((4,last))
                if not i:
                    result = (result*k) & 255
        function.append(195)
        hints.append((1,last))
        assert len(function) == 1024
        records.append(header(0,'chain%d'%i,BASE+8192+len(data),len(function))+proof(ops,last,hints))
        data.extend(function)
    binary,side,tree,root,report = certify(tmp,make_elf(data),records,'bulk')
    assert 'verified_functions=1024 verified_bytes=1048576' in report
    assert subprocess.run([binary],timeout=2).returncode == result
    print('bulk_native_result=%d proof_bytes=%d manifest_bytes=%d'%(result,tree.stat().st_size,side.stat().st_size))


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('assertions are required')
    with tempfile.TemporaryDirectory(dir=BUILD) as temp:
        model_cases(Path(temp))
        rejected,total = assembled(Path(temp))
        assert rejected == total
        print('tamper_attempts=%d tamper_attacks_caught_pct=%.2f' % (total,100*rejected/total))
    bulk(BUILD)
