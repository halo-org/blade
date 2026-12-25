"""Native stack witnesses and an independent ELF and manifest reader."""
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

AUDIT = Path(sys.argv[1]).resolve()
BUILD = Path(sys.argv[2]).resolve()
ROOT = Path(__file__).resolve().parents[2]
POLICY = ('--secrets=rdi', '--memory=0x600000:8')


def audit(path, *args, error=None):
    proc = subprocess.run([AUDIT, path, *args], capture_output=True, text=True, timeout=8)
    assert not proc.stderr, proc.stderr
    if error is None:
        assert proc.returncode == 0 and proc.stdout.startswith('accepted '), (path, args, proc)
    else:
        assert proc.returncode == 1, (path, args, proc)
        assert 'rejected ' + error in proc.stdout, (error, proc.stdout)
    return proc.stdout.splitlines()


def fields(line):
    return dict(token.split('=', 1) for token in line.split()[1:])


def executable(data):
    ph, = struct.unpack_from('<Q', data, 32)
    count, = struct.unpack_from('<H', data, 56)
    for j in range(count):
        typ, flags, off, va, _, size = struct.unpack_from('<II4Q', data, ph+56*j)
        if typ == 1 and flags & 1:
            yield off, va, size, hashlib.sha256(data[off:off+size]).digest()


def check_report(data, lines, peak, manifest=None, secrets=0, regions=()):
    report = fields(lines[0])
    segments = list(executable(data))
    assert int(report['stack_bytes']) == peak
    assert int(report['rx_segments']) == len(segments)
    assert report['file_sha256'] == hashlib.sha256(data).hexdigest()
    entry, = struct.unpack_from('<Q', data, 24)
    expected = bytearray(struct.pack('<8sQQ32sHHII', b'BLAUDIT1', len(data), entry,
                         hashlib.sha256(data).digest(), secrets, len(regions), peak, len(segments)))
    for lo, hi in regions:
        expected.extend(struct.pack('<QQ', lo, hi))
    totals = [0, 0, 0]
    row = 1
    for off, va, size, digest in segments:
        assert lines[row].startswith('rx ')
        info = fields(lines[row])
        assert (int(info['offset']), int(info['va']), int(info['size'])) == (off, va, size)
        assert info['sha256'] == digest.hex()
        expected.extend(struct.pack('<QQQ32s', off, va, size, digest))
        row += 1
        at, last = off, -1
        while at < off+size:
            assert lines[row].startswith('range ')
            run = fields(lines[row])
            end = int(run['end'])
            tag = ('axiom-data', 'verified', 'axiom-seed').index(run['kind'])
            assert tag != last and int(run['begin']) == at and at < end <= off+size
            expected.extend(struct.pack('<BI', tag, end-at))
            totals[tag] += end-at
            row += 1
            last, at = tag, end
    assert row == len(lines)
    assert totals[1] == int(report['verified_bytes'])
    assert totals[0]+totals[2] == int(report['axiom_bytes'])
    if manifest is not None:
        assert manifest.read_bytes() == expected
    return totals


def fixtures():
    safe = dict(FRAME=176, DEEP=2056, NESTED=96, PATHS=48, CLEAR=16, PUBLIC_MEM=8, PUBLIC_INDIRECT=16,
                PUBLIC_DIV=8, DATA_FLOW=8, SELECT_SAFE=8, BENCH=24)
    leaks = dict(SECRET_MEM='branch', OVERLAP='branch', SPILL='branch', CROSS_CALL='branch',
                 ADDRESS='address', BASE_ADDRESS='address', INDIRECT_CALL='indirect',
                 INDIRECT_JMP='indirect', DIVISOR='div', DIVIDEND='div', CARRY='branch',
                 BRANCH_FAR='branch', SELECT_BRANCH='branch')
    bad = dict(DYNAMIC='dynamic-stack', CYCLE='recursion', MUTUAL='recursion',
               INVALID_POP='unbalanced', UNBALANCED_PATH='unbalanced', RETURN_WRITE='store',
               LOOP='back-edge', UNMODELED='unsupported', INEXACT_PATH='inexact')
    for name, reason in bad.items():
        audit(BUILD/(name+'.elf'), *POLICY, error=reason)
    caught = 0
    for name, reason in leaks.items():
        audit(BUILD/(name+'.elf'), *POLICY, error='secret-'+reason)
        caught += 1
    audit(BUILD/'PATHS.elf', '--secrets=rdi,rsi', error='secret-branch')
    caught += 1
    exact = 0
    for name in (*safe, *leaks):
        if name.startswith('INDIRECT_'):
            audit(BUILD/(name+'.elf'), error='unknown-target')
            continue
        path = BUILD/(name+'.elf')
        expected = safe.get(name, 24 if name == 'SPILL' else 16 if name == 'CROSS_CALL' else 8)
        actual = int(subprocess.check_output([BUILD/'peak', path], timeout=8))
        assert actual == expected, (name, actual, expected)
        assert subprocess.run([path], timeout=2).returncode == (actual & 255)
        policy = POLICY if name in safe else ()
        check_report(path.read_bytes(), audit(path, *policy), actual)
        exact += 1
    print('leaks_caught=%d structural_rejections=%d fixture_peaks=%d leaks_caught_pct=%.2f' %
          (caught, len(bad), exact, 100*caught/(len(leaks)+1)))
    return exact, len(safe) + len(leaks) - 2


def seeds(tmp):
    rejected = 0

    def read(name):
        lines = (ROOT/'seed'/(name+'.hex')).read_text().splitlines()
        return bytes.fromhex(' '.join(line.split('#')[0] for line in lines))
    decoder = tmp/'bootstrap'
    decoder.write_bytes(read('hex0'))
    decoder.chmod(0o700)
    for name in ('hex0', 'asm0'):
        source = ROOT/'seed'/(name+'.hex')
        data = subprocess.check_output([decoder], input=source.read_bytes(), timeout=8)
        assert data == read(name)
        path = tmp/name
        path.write_bytes(data)
        path.chmod(0o700)
        decoder = tmp/'hex0'
        peak = int(subprocess.check_output([BUILD/'peak', path, 'seed'], timeout=8))
        manifest = tmp/(name+'.bin')
        report = audit(path, '--emit='+str(manifest))
        totals = check_report(data, report, peak, manifest)
        assert totals[1] and totals[2]
        assert totals[0] == 120 + (169 if name == 'asm0' else 0)
        match = audit(path, '--manifest='+str(manifest))
        assert 'trust=matched' in match[0]
        assert report[1:] == match[1:]
        audit(path, '--secrets=rdi', error='unsupported')
        for kind in ('verified','axiom-seed','axiom-data'):
            span = next(row for row in report if row.endswith('kind='+kind))
            damaged = bytearray(data)
            damaged[int(fields(span)['begin'])] ^= 1
            copy = tmp/'damaged-seed'
            copy.write_bytes(damaged)
            audit(copy, '--manifest='+str(manifest), error='')
            rejected += 1
        print(f'{name}_peak={peak} {name}_data={totals[0]} '
              f'{name}_verified={totals[1]} {name}_seed_axioms={totals[2]}')

    # Exercise asm0 itself as the last stage. This output must pass the
    # general checker, not the public-only, digest-pinned seed contracts.
    source = b'call leaf mov rdi,0 mov rax,60 syscall :leaf sub rsp,512 add rsp,512 ret'
    image = subprocess.check_output([tmp/'asm0'], input=source, timeout=8)
    path = tmp/'generated'
    path.write_bytes(image)
    path.chmod(0o700)
    peak = int(subprocess.check_output([BUILD/'peak', path], timeout=8))
    assert peak == 520
    assert subprocess.run([path], timeout=2).returncode == 0
    totals = check_report(image, audit(path, '--secrets=rdi'), peak)
    assert totals == [120, len(image)-120, 0]
    print(f'asm0_output_peak={peak}')
    return rejected


def multi_rx():
    # CALL across two RX segments, in-segment unreachable padding, plus a
    # third wholly unreferenced executable segment. Only the three code
    # ranges below are in PT_LOAD; the full-file digest also covers gaps.
    pieces = [bytes.fromhex('e8fb0f0000 31ff b83c000000 0f05 90cc'),
              bytes.fromhex('535bc3cc'), b'opaque']
    data = bytearray(4096*(len(pieces)+1))
    data[:7] = bytes.fromhex('7f454c46020101')
    struct.pack_into('<HHIQQQIHHHHHH', data, 16, 2,62,1,0x401000,64,0,0,64,56,len(pieces),0,0,0)
    for i, block in enumerate(pieces):
        off = (i+1)*4096
        data[off:off+len(block)] = block
        struct.pack_into('<IIQQQQQQ', data, 64+56*i, 1,5,off,0x400000+off,0,
                         len(block),len(block),4096)
    return data


def integrity(tmp, seed_rejections):
    data = multi_rx()
    path, manifest = tmp/'multi', tmp/'trusted.bin'
    path.write_bytes(data)
    policy = ('--secrets=rdi,rsi', '--memory=0x600000:8')
    emit = '--emit='+str(manifest)
    match = '--manifest='+str(manifest)
    report = audit(path,*policy,emit)
    totals = check_report(data,report,16,manifest,192,[(0x600000,0x600008)])
    assert totals == [9,17,0]
    audit(path,*policy,match)
    audit(path,*policy,emit,error='manifest-create')
    audit(path,*policy,emit,match,error='options')
    for option in ('--secrets=rsp','--secrets=rdi,rdi','--secrets=rax,','--secrets=','--secrets=bogus'):
        audit(path,option,error='registers')
    for option in ('0:0','0xffffffffffffffff:1','a:2','1:','0x:1','1:1:1'):
        audit(path,'--memory='+option,error='memory')
    audit(path,'--secrets=rdi',match,error='manifest-mismatch')
    audit(path,*policy,'--manifest='+str(tmp/'missing'),error='manifest-mismatch')
    trusted = manifest.read_bytes()
    # Exercise partial and exact SHA-256 blocks on an unreachable RX
    # segment. The full-file digest is checked independently as well.
    for size in (1, 55, 56, 63, 64, 65, 119, 120, 127, 128, 129):
        altered = bytearray(data)
        struct.pack_into('<QQ', altered, 64+2*56+32, size, size)
        path.write_bytes(altered)
        check_report(altered, audit(path, *policy), 16)
    rejected = 0
    for off, _, size, _ in executable(data):
        for i in range(off,off+size):
            altered = bytearray(data)
            altered[i] ^= 1
            path.write_bytes(altered)
            audit(path,*policy,match,error='')
            rejected += 1
    for i in [8, 63, 250, 4095, len(data)-1]:
        altered = bytearray(data)
        altered[i] ^= 1
        path.write_bytes(altered)
        audit(path,*policy,match,error='manifest-mismatch')
        rejected += 1
    for altered in (data+b'x', data[:-1]):
        path.write_bytes(altered)
        audit(path,*policy,match,error='manifest-mismatch')
        rejected += 1
    path.write_bytes(data)
    for i in range(len(trusted)):
        altered = bytearray(trusted)
        altered[i] ^= 1
        manifest.write_bytes(altered)
        audit(path,*policy,match,error='manifest-mismatch')
        rejected += 1
    for altered in (b'',trusted[:-1],trusted+b'x'):
        manifest.write_bytes(altered)
        audit(path,*policy,match,error='manifest-mismatch')
        rejected += 1
    for off, fmt, value in [(4,'B',1),(18,'H',1),(24,'Q',0),(32,'Q',2**64-1),
                            (56,'H',65535),(64,'I',3),(68,'I',7),(72,'Q',2**64-1),
                            (80,'Q',2**64-1),(96,'Q',2**64-1),(104,'Q',17),
                            (112,'Q',3),(136,'Q',0x401000),(128,'Q',4096)]:
        altered = bytearray(data)
        struct.pack_into('<'+fmt,altered,off,value)
        path.write_bytes(altered)
        audit(path,error='elf')
    for n in (0,1,63,64,120,4096,8192,12288):
        path.write_bytes(data[:n])
        audit(path,error='elf')
    attempts = sum(size for _, _, size, _ in executable(data)) + 7 + len(trusted) + 3
    attempts += 6
    rejected += seed_rejections
    assert attempts == rejected
    print('tamper_caught=%d tamper_caught_pct=%.2f' % (rejected,100*rejected/attempts))


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('test assertions must be enabled')
    with tempfile.TemporaryDirectory(dir=BUILD) as temp:
        exact, expected = fixtures()
        seed_rejections = seeds(Path(temp))
        integrity(Path(temp), seed_rejections)
        print('native_peaks=%d stack_exact_pct=%.2f' % (exact+3,100*(exact+3)/(expected+3)))
