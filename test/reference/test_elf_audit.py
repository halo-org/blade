"""Native stack witnesses and an independent ELF and manifest reader."""
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from itertools import combinations, permutations, product
from pathlib import Path
import struct
import sys

from native_cli import ROOT, checked, header, read_exe, workspace
from test_hex0 import bootstrap, write_exe

POLICY = ('--secrets=rdi', '--memory=0x600000:8')
REGISTERS = 'rax rcx rdx rbx rsp rbp rsi rdi r8 r9 r10 r11 r12 r13 r14 r15'.split()
LABEL_BITS = [i for i, reg in enumerate(REGISTERS) if reg != 'rsp']


def audit(path, *args, error=None):
    status = int(error is not None)
    lines = checked(AUDIT, path, *args, status=status).stdout.decode().splitlines()
    if error is None:
        assert lines[0].startswith('accepted '), (path, args, lines)
    else:
        line, = lines
        *_, tag, reason = line.split()
        assert tag == 'rejected' and (not error or reason == error), (path, args, error, line)
    return lines


def fields(line, kind):
    assert line.startswith(kind + ' '), line
    _, *values = line.split()
    result = dict(token.split('=', 1) for token in values)
    assert len(result) == len(values), line
    return result


def peak(path, *args):
    return int(checked(BUILD / 'peak', path, *args).stdout)


def executable(data):
    ph, = struct.unpack_from('<Q', data, 32)
    count, = struct.unpack_from('<H', data, 56)
    for j in range(count):
        typ, flags, off, va, _, size = struct.unpack_from('<II4Q', data, ph+56*j)
        if typ == 1 and flags & 1:
            yield off, va, size, sha256(data[off:off+size]).digest()


def check_report(data, lines, peak, manifest=None, secrets=0, regions=()):
    rows = iter(lines)
    report = fields(next(rows), 'accepted')
    segments = list(executable(data))
    assert int(report['stack_bytes']) == peak
    assert int(report['rx_segments']) == len(segments)
    file_digest = sha256(data).digest()
    assert report['file_sha256'] == file_digest.hex()
    entry, = struct.unpack_from('<Q', data, 24)
    expected = bytearray(struct.pack('<8sQQ32sHHII', b'BLAUDIT1', len(data), entry,
                         file_digest, secrets, len(regions), peak, len(segments)))
    for lo, hi in regions:
        expected.extend(struct.pack('<QQ', lo, hi))
    totals = [0, 0, 0]
    for off, va, size, digest in segments:
        info = fields(next(rows), 'rx')
        assert (int(info['offset']), int(info['va']), int(info['size'])) == (off, va, size)
        assert info['sha256'] == digest.hex()
        expected.extend(struct.pack('<QQQ32s', off, va, size, digest))
        at, last = off, -1
        while at < off+size:
            run = fields(next(rows), 'range')
            end = int(run['end'])
            tag = ('axiom-data', 'verified', 'axiom-seed').index(run['kind'])
            assert tag != last and int(run['begin']) == at and at < end <= off+size
            expected.extend(struct.pack('<BI', tag, end-at))
            totals[tag] += end-at
            last, at = tag, end
    assert next(rows, None) is None
    assert totals[1] == int(report['verified_bytes'])
    assert totals[0]+totals[2] == int(report['axiom_bytes'])
    if manifest is not None:
        assert manifest.read_bytes() == expected
    return totals


def fixtures():
    safe = dict(FRAME=176, DEEP=2056, NESTED=96, PATHS=48, CLEAR=16, PUBLIC_MEM=8, PUBLIC_INDIRECT=16,
                SPILL_CLEAR=16, REGISTER_CLEAR=8, PUBLIC_DIV=8, DATA_FLOW=8, SELECT_SAFE=8, BENCH=24)
    leaks = dict(SECRET_MEM='branch', OVERLAP='branch', SPILL='branch', CROSS_CALL='branch',
                 SPILL_PARTIAL='branch', REGISTER_PARTIAL='branch', SET_BRANCH='branch',
                 TAKEN_BRANCH='branch', CMOV_ADDRESS='address', DIVIDEND_HIGH='div',
                 ADDRESS='address', BASE_ADDRESS='address', INDIRECT_CALL='indirect',
                 INDIRECT_JMP='indirect', DIVISOR='div', DIVIDEND='div', CARRY='branch',
                 BRANCH_FAR='branch', SELECT_BRANCH='branch')
    bad = dict(DYNAMIC='dynamic-stack', CYCLE='recursion', MUTUAL='recursion',
               INVALID_POP='unbalanced', UNBALANCED_PATH='unbalanced', RETURN_WRITE='store',
               LOOP='back-edge', UNMODELED='unsupported', INEXACT_PATH='inexact')
    caught = 0
    for name, reason in (*bad.items(), *leaks.items()):
        audit(BUILD / f'{name}.elf', *POLICY, error='secret-'+reason if name in leaks else reason)
        caught += name in leaks
    audit(BUILD/'PATHS.elf', '--secrets=rdi,rsi', error='secret-branch')
    caught += 1
    leak_peaks = {'SPILL': 24, 'SPILL_PARTIAL': 16, 'CROSS_CALL': 16}
    exact = 0
    for name in (*safe, *leaks):
        path = BUILD / f'{name}.elf'
        if name.startswith('INDIRECT_'):
            audit(path, error='unknown-target')
            continue
        expected = safe.get(name, leak_peaks.get(name, 8))
        actual = peak(path)
        assert actual == expected, (name, actual, expected)
        checked(path, status=actual & 255, timeout=2)
        policy = POLICY if name in safe else ()
        check_report(path.read_bytes(), audit(path, *policy), actual)
        exact += 1
    print('leaks_caught=%d structural_rejections=%d fixture_peaks=%d leaks_caught_pct=%.2f' %
          (caught, len(bad), exact, 100*caught/(len(leaks)+1)))
    assert exact == len(safe) + len(leaks) - 2
    return exact, len(safe) + len(leaks) - 2


def label_flows():
    # Compare every pair of entry labels against the operands actually
    # consumed by each fixture, including labels killed before use.
    cases = [('SPILL', 24, 'branch', {'rdi'}), ('CROSS_CALL', 16, 'branch', {'rdi'}),
             ('CARRY', 8, 'branch', {'rsi', 'rdi'}), ('TAKEN_BRANCH', 8, 'branch', {'rdi', 'rsi'}),
             ('SPILL_CLEAR', 16, 'branch', set()), ('REGISTER_CLEAR', 8, 'branch', set()),
             ('DIVIDEND_HIGH', 8, 'div', {'rdi'}), ('DIVISOR', 8, 'div', {'rdi'}),
             ('PUBLIC_DIV', 8, 'div', set()), ('ADDRESS', 8, 'address', {'rdi'}),
             ('CMOV_ADDRESS', 8, 'address', {'rdi'})]
    public = secret = 0
    for name, stack, kind, inputs in cases:
        path = BUILD/f'{name}.elf'
        image = path.read_bytes()
        for pair in combinations([REGISTERS[i] for i in LABEL_BITS], 2):
            labels = '--secrets='+','.join(pair)
            if inputs.intersection(pair):
                audit(path, labels, error='secret-'+kind)
                secret += 1
            else:
                check_report(image, audit(path, labels), stack)
                public += 1
    assert secret == 6*14 + 2*27 and public+secret == len(cases)*105
    print(f'pair_public={public} pair_secret={secret}')

    # Enumerate half-open regions straddling two neighbouring data words.
    # The unaligned dword in OVERLAP uses the last byte of the first word
    # and three bytes of the second. Compare byte sets, not interval math.
    public = secret = 0
    for name, start, width in [('SECRET_MEM', 0, 8), ('OVERLAP', 7, 4), ('PUBLIC_MEM', 8, 8)]:
        path = BUILD/f'{name}.elf'
        image = path.read_bytes()
        touched = set(range(start, start+width))
        for lo, hi in combinations(range(-1, 18), 2):
            policy = f'--memory={0x600000+lo:#x}:{hi-lo}'
            if touched.intersection(range(lo, hi)):
                audit(path, policy, error='secret-branch')
                secret += 1
            else:
                check_report(image, audit(path, policy), 8)
                public += 1
    assert public == 2*(1+45)+36+21 and public+secret == 3*171
    print(f'region_public={public} region_secret={secret}')


def flipped(data, index):
    altered = bytearray(data)
    altered[index] ^= 1
    return altered


def seeds(tmp):
    rejected = 0

    decoder = write_exe(tmp / 'bootstrap', bootstrap())
    for name in ('hex0', 'asm0'):
        source = ROOT / 'seed' / (name + '.hex')
        data = checked(decoder, data=source.read_bytes()).stdout
        assert data == bootstrap(source)
        path = write_exe(tmp / name, data)
        decoder = tmp / 'hex0'
        actual = peak(path, 'seed')
        manifest = tmp/(name+'.bin')
        report = audit(path, '--emit='+str(manifest))
        totals = check_report(data, report, actual, manifest)
        assert totals[1] and totals[2]
        assert totals[0] == 120 + (169 if name == 'asm0' else 0)
        match = audit(path, '--manifest='+str(manifest))
        assert 'trust=matched' in match[0]
        assert report[1:] == match[1:]
        audit(path, '--secrets=rdi', error='unsupported')
        for kind in ('verified','axiom-seed','axiom-data'):
            span = next(row for row in report if row.endswith('kind='+kind))
            copy = tmp/'damaged-seed'
            copy.write_bytes(flipped(data, int(fields(span, 'range')['begin'])))
            audit(copy, '--manifest='+str(manifest), error='')
            rejected += 1
        print(f'{name}_peak={actual} {name}_data={totals[0]} '
              f'{name}_verified={totals[1]} {name}_seed_axioms={totals[2]}')

    # Exercise asm0 itself as the last stage. This output must pass the
    # general checker, not the public-only, digest-pinned seed contracts.
    source = b'call leaf mov rdi,0 mov rax,60 syscall :leaf sub rsp,512 add rsp,512 ret'
    image = checked(tmp / 'asm0', data=source).stdout
    path = write_exe(tmp / 'generated', image)
    actual = peak(path)
    assert actual == 520
    checked(path, timeout=2)
    totals = check_report(image, audit(path, '--secrets=rdi'), actual)
    assert totals == [120, len(image)-120, 0]
    print(f'asm0_output_peak={actual}')
    bootstrap_profiles(tmp)
    return rejected


def bootstrap_profiles(tmp):
    # Reassemble Lisp0 with the independently decoded asm0. Its seed ELF
    # has no BLADETV1 contract and must not be accepted as compiler output.
    directory = BUILD/'compiler'
    seed = directory/'lisp0'
    rebuilt = checked(tmp/'asm0', data=(ROOT/'lisp/lisp0.asm').read_bytes()).stdout
    assert read_exe(seed) == rebuilt and len(rebuilt) <= 6143
    audit(seed, '--native', error='native-structure')
    dev, rel = directory/'blade1', directory/'blade_rel'
    assert read_exe(dev) == read_exe(directory/'blade2')
    assert read_exe(rel) == read_exe(directory/'blade_rel0') == read_exe(directory/'blade_rel2')
    contracts = []
    peaks = []
    for path in dev, rel:
        refusal = checked(path, 'verify', seed, status=8, error=None)
        assert b'BLADETV1' in refusal.stderr
        data = read_exe(path)
        size, magic = struct.unpack_from('<Q8s', data, len(data)-16)
        assert magic == b'BLADETV1' and size > 1000
        table = len(data)-16*(size+1)
        rows = list(struct.iter_unpack('<IHHQ', data[table:-16]))
        # The entry shim ends in a relative jump. Derive the main row
        # from that target rather than assuming main is the largest frame.
        assert data[table-5] == 0xe9
        delta, = struct.unpack_from('<i', data, table-4)
        entry, = [i for i, row in enumerate(rows) if row[0] == table+delta]
        _, policy, drop, declared = rows[entry]
        assert policy == drop == 0 and declared <= 300168
        contracts.append((entry, [row[1:] for row in rows]))
        line, = audit(path, '--native')
        assert line.startswith('accepted native structural-only ')
        info = fields(line.removeprefix('accepted native '), 'structural-only')
        bound = int(info['stack_ceiling'])
        assert int(info['frames']) == size and 0 < bound <= min(declared, 266136)
        peaks.append(bound)
        exact = tmp/(path.name+'-exact')
        subject = bytearray(data)
        struct.pack_into('<Q', subject, table+16*entry+8, bound)
        exact.write_bytes(subject)
        assert audit(exact, '--native') == [line]
        for verifier in dev, rel:
            checked(verifier, 'verify', exact)
    # Native frame starts may differ, but these builds of the same full
    # compiler must agree on each function's declared ABI and budget.
    assert contracts[0] == contracts[1]
    print(f'lisp0_bytes={len(rebuilt)} compiler_rows={size} dev_peak={peaks[0]} release_peak={peaks[1]}')


def multi_rx():
    # CALL across two RX segments, in-segment unreachable padding, plus a
    # third wholly unreferenced executable segment. Only the three code
    # ranges below are in PT_LOAD; the full-file digest also covers gaps.
    pieces = [bytes.fromhex('e8fb0f0000 31ff b83c000000 0f05 90cc'),
              bytes.fromhex('535bc3cc'), b'opaque']
    data = bytearray(4096*(len(pieces)+1))
    data[:64] = header(0x401000, len(pieces))
    for i, block in enumerate(pieces):
        off = (i+1)*4096
        data[off:off+len(block)] = block
        struct.pack_into('<IIQQQQQQ', data, 64+56*i, 1,5,off,0x400000+off,0,
                         len(block),len(block),4096)
    return data


def segment_boundaries(tmp):
    # Add a non-executable data page and a stack declaration to the three
    # RX segments. Data changes alter the file witness but not any RX row.
    path, manifest = tmp/'pages', tmp/'pages.bin'
    data = multi_rx()
    page, limit = len(data), 1 << 47
    data += bytes(4096)
    struct.pack_into('<H', data, 56, 5)
    rw = 64 + 3*56
    stack = rw + 56
    struct.pack_into('<II6Q', data, rw, 1, 6, page, limit-4096, 0, 4096, 4096, 4096)
    struct.pack_into('<II', data, stack, 0x6474e551, 6)
    path.write_bytes(data)
    report = audit(path, '--emit='+str(manifest))
    check_report(data, report, 16, manifest)
    match = '--manifest='+str(manifest)
    for pos in (page, page+1, page+2048, len(data)-1):
        changed = flipped(data, pos)
        path.write_bytes(changed)
        rows = audit(path)
        check_report(changed, rows, 16)
        assert rows[1:] == report[1:]
        audit(path, match, error='manifest-mismatch')
    rejected = 0
    for off, fmt, value in [(24,'Q',limit-4096), (rw+4,'I',7), (rw+8,'Q',page+1),
                            (rw+16,'Q',0x403000), (rw+16,'Q',limit), (rw+32,'Q',4097),
                            (rw+40,'Q',4095), (rw+40,'Q',4097), (rw+48,'Q',4095),
                            (stack,'I',2), (stack,'I',3), (stack+4,'I',7)]:
        bad = data.copy()
        struct.pack_into('<'+fmt, bad, off, value)
        path.write_bytes(bad)
        audit(path, error='elf')
        rejected += 1
    # A load in unused bytes of the last RX page still aliases that page.
    for gap in (6, 7, 2048, 4095):
        bad = data.copy()
        struct.pack_into('<II6Q', bad, rw, 1, 6, page+gap, 0x403000+gap, 0, 1, 1, 4096)
        path.write_bytes(bad)
        audit(path, error='elf')
        rejected += 1
    path.write_bytes(data)
    audit(path, match)
    assert rejected == 16
    print(f'page_rejections={rejected} data_mismatches=4')


def load_pairs(tmp):
    # A fourth mapping can be disjoint in file offsets but overlap an
    # existing virtual page, or vice versa. Keep offset congruence valid
    # in both cases. Swap the table order to test both interval directions.
    path = tmp/'load-pairs'
    page = 4096
    accepted = rejected = 0

    def layout(first, flags, off, va, memory):
        data = multi_rx() + bytes(page)
        struct.pack_into('<H', data, 56, 4)
        header = struct.pack('<II6Q', 1, flags, off, va, 0, 1, memory, page)
        if first:
            data[64+56:64+4*56] = data[64:64+3*56]
        at = 64 if first else 64+3*56
        data[at:at+56] = header
        path.write_bytes(data)
        return data

    for first in (False, True):
        # A one-byte executable mapping immediately after the last RX
        # range is legal. Moving into any of its six bytes is not.
        data = layout(first, 5, 3*page+6, 0x405006, 1)
        check_report(data, audit(path), 16)
        accepted += 1
        for byte in range(6):
            layout(first, 5, 3*page+byte, 0x405000+byte, 1)
            audit(path, error='elf')
            rejected += 1
        for byte in (0, 1, 6, 127, 2048, 4094, 4095):
            off = 4*page+byte
            # Only the zero-fill tail would overlap the first RX page.
            data = layout(first, 6, off, 0x400000+byte, page-byte)
            check_report(data, audit(path), 16)
            accepted += 1
            layout(first, 6, off, 0x400000+byte, page-byte+1)
            audit(path, error='elf')
            rejected += 1
            # The active or unused portion of any RX page is reserved.
            for va in (0x401000, 0x402000, 0x403000):
                for flags in (4, 5, 6):
                    layout(first, flags, off, va+byte, 1)
                    audit(path, error='elf')
                    rejected += 1
    assert (accepted, rejected) == (16, 152)
    print(f'load_pair_controls={accepted} load_pair_rejections={rejected}')


def load_triples(tmp):
    # Bracket an unreachable RX mapping with two data segments. An
    # extra byte at either boundary collides with the next page, even
    # when the mapped bytes themselves are disjoint. Try all PH orders.
    page = 4096
    path = tmp/'load-triples'
    accepted = rejected = padding = truncated = 0
    for offset in (0, 1, 17, 2048, 4094, 4095):
        tail = page-offset
        for extra in range(4):
            # Flags, file offset, file length, in-memory length. At the
            # low boundary only zero fill can run into the next page.
            rx = 5*page+offset
            length = tail+(extra >> 1)
            loads = [(4, 4*page+offset, 1, tail+(extra & 1)),
                     (5, rx, length, length), (6, 7*page+offset, 1, 1)]
            headers, claimed = [], []
            for i, (flags, pos, size, memory) in enumerate(loads):
                va = 0x404000 + i*page + offset
                claimed.append({byte//page for byte in range(va, va+memory)})
                headers.append(struct.pack('<II6Q', 1, flags, pos, va, 0, size, memory, page))
            distinct = sum(map(len, claimed)) == len(set.union(*claimed))
            for order in permutations(headers):
                data = multi_rx() + bytes(4*page)
                struct.pack_into('<H', data, 56, 6)
                data[64+3*56:64+6*56] = b''.join(order)
                path.write_bytes(data)
                if not distinct:
                    audit(path, error='elf')
                    rejected += 1
                    continue
                report = audit(path)
                check_report(data, report, 16)
                accepted += 1
                # The last data byte may precede the executable load in
                # header order. EOF at the exact extent is legal. One
                # missing file-backed byte is not implicit zero fill.
                extent = max(pos+size for _, pos, size, _ in loads)
                path.write_bytes(data[:extent])
                check_report(data[:extent], audit(path), 16)
                for cut in (extent-1, rx+length-1, 4*page+offset):
                    path.write_bytes(data[:cut])
                    audit(path, error='elf')
                    truncated += 1
                path.write_bytes(data)
                if order != tuple(headers):
                    continue
                witness = tmp/f'triple-{offset}.bin'
                report = audit(path, '--emit='+str(witness))
                check_report(data, report, 16, witness)
                # Editing page padding or file-only gaps preserves every RX
                # row. An edit one byte inside RX changes its row. Both must
                # invalidate the old witness, never the structural analysis.
                for pos in sorted({rx-1, rx, rx+length-1, rx+length, 7*page-1}):
                    changed = flipped(data, pos)
                    path.write_bytes(changed)
                    rows = audit(path)
                    check_report(changed, rows, 16)
                    assert (rows[1:] != report[1:]) == (rx <= pos < rx+length)
                    audit(path, '--manifest='+str(witness), error='manifest-mismatch')
                    padding += 1
                path.write_bytes(data)
                audit(path, '--manifest='+str(witness))
    assert (accepted, rejected, padding) == (36, 108, 29)
    assert truncated == 108
    print(f'triple_truncations={truncated}')
    print(f'load_triples={accepted} triple_rejections={rejected} padding_mismatches={padding}')


def translation_pair(tmp):
    # Separate BTV1 witnesses carry an exact ELF copy, not the native
    # BLADETV1 footer understood by the independent structural verifier.
    compiler = BUILD/'compiler'/'blade_rel'
    source = ROOT/'test/blade/nonfunc/entry.blade'
    elf, cert = tmp/'subset.elf', tmp/'subset.btv'
    checked(compiler, 'build', '--certificate='+str(cert), source, '-o', elf)
    witness, image = cert.read_bytes(), elf.read_bytes()
    assert witness[:4] == b'BTV1' and witness[16:16+len(image)] == image
    audit(cert, '--native', error='elf')
    audit(elf, '--native', error='native-structure')
    checked(compiler, 'build', source, '-o', elf)
    audit(elf, '--native')


def streamed_images(tmp):
    # A pipe has no file length to consult. Read the compiler images
    # through it as well as from disk, then stop at header, page and
    # frame-table boundaries. None of the inputs are executed here.
    dev, rel = BUILD/'compiler'/'blade1', BUILD/'compiler'/'blade_rel'
    tuned = tmp/'copy-edges.elf'
    checked(rel, '--internal-release', ROOT/'test/blade/codegen/copy_edges.blade', '-o', tuned)
    incomplete = 0
    for path in dev, rel, tuned:
        for verifier in dev, rel:
            checked(verifier, 'verify', path)
        image = path.read_bytes()
        frames, magic = struct.unpack_from('<Q8s', image, len(image)-16)
        assert magic == b'BLADETV1' and frames > 1
        table = len(image)-16*(frames+1)
        assert table > 4097
        line, = audit(path, '--native')
        assert line.startswith(f'accepted native structural-only frames={frames} ')
        cuts = [0, 1, 63, 64, 119, 120, 121, 4095, 4096, 4097,
                table-1, table, table+1, len(image)-16, len(image)-1]
        for n in cuts:
            partial = checked(AUDIT, '/dev/stdin', '--native', data=image[:n], status=1)
            assert partial.stdout == b'rejected elf\n', (path, n, partial.stdout)
            incomplete += 1
        full = checked(AUDIT, '/dev/stdin', '--native', data=image)
        assert full.stdout == (line+'\n').encode()
    assert incomplete == 45
    print(f'streamed_images=3 stream_prefixes_rejected={incomplete}')


def compact_indices(tmp):
    # The original source includes a half-word immediate store outside
    # the structural subset. Check the native footer and guard geometry
    # independently and run only unmodified, verified compiler output.
    dev, rel = BUILD/'compiler'/'blade1', BUILD/'compiler'/'blade_rel'
    source = ROOT/'test/blade/codegen/compact_indices.blade'
    guards = runs = 0
    for compiler, tier in ((dev, '--internal-dev'), (rel, 'build'), (rel, '--internal-release')):
        path = tmp/('indices-' + tier)
        checked(compiler, tier, '--nonfunc', source, '-o', path)
        for verifier in dev, rel:
            checked(verifier, 'verify', path)
        assert checked(path).stdout == b'storestore'
        runs += 1
        for argc in range(2, 8):
            assert not checked(path, *['x']*(argc-1), status=255).stdout
            runs += 1
        if compiler == dev:
            continue
        image = path.read_bytes()
        count, magic = struct.unpack_from('<Q8s', image, len(image)-16)
        assert magic == b'BLADETV1' and count >= 4
        table = len(image)-16*(count+1)
        start, = struct.unpack_from('<I', image, table)
        assert 141 < start < table-28
        assert image[141:153] == bytes.fromhex('bfff000000 b8e7000000 0f05')
        # JAE must reach the exit stub; fall-through must compute or load
        # the correct half-word. Slices dereference the descriptor first.
        for cmp, base, accesses in [('483b4808', '488b00', 'WL'),
                                    ('4883f97f', '', 'LLWL'),
                                    ('4881f980000000', '', 'WLWL')]:
            prefix = bytes.fromhex(cmp + '0f83')
            offset = start
            for access in accesses:
                branch = image.index(prefix, offset, table-28) + len(prefix)
                offset = branch+4
                delta, = struct.unpack_from('<i', image, branch)
                assert offset + delta == 141
                op = '488d0448' if access == 'W' else '0fb70448'
                assert image.startswith(bytes.fromhex(base + op), offset)
                guards += 1
            assert image.find(prefix, offset, table-28) < 0
    assert (guards, runs) == (20, 21)
    print(f'compact_guards={guards} index_runs={runs}')


def region_manifest(tmp):
    # Exercise the full sixteen-region policy. Intervals are half-open,
    # not (base, size) pairs on the wire. Order matters even when ranges
    # are disjoint and the underlying image and stack bound stay fixed.
    data = multi_rx()
    path, witness = tmp/'regions', tmp/'regions.bin'
    path.write_bytes(data)
    end = 2**64 - 1
    regions = [(0, 8)] + [(2**k-8, 2**k+8) for k in range(8, 64, 4)] + [(end-8, end)]
    assert len(regions) == 16

    def flags(entries):
        return [f'--memory={lo:#x}:{hi-lo}' for lo, hi in entries]

    policy = flags(regions)
    report = audit(path, *policy, '--emit='+str(witness))
    check_report(data, report, 16, witness, regions=regions)
    match = '--manifest='+str(witness)
    trusted = witness.read_bytes()
    # Decimal and hexadecimal input must serialize identically, including
    # an exclusive endpoint equal to UINT64_MAX.
    decimal = [f'--memory={lo}:{hi-lo:#x}' for lo, hi in regions]
    assert 'trust=matched' in audit(path, *decimal, match)[0]
    audit(path, *policy, '--memory=9:1', error='memory')
    audit(path, *policy[:-1], f'--memory={end-8}:9', error='memory')

    changed = 0
    for i, (lo, hi) in enumerate(regions):
        variants = [[], [(lo+1, hi)], [(lo, hi-1)]]
        for replacement in variants:
            alternative = flags(regions[:i] + replacement + regions[i+1:])
            check_report(data, audit(path, *alternative), 16)
            audit(path, *alternative, match, error='manifest-mismatch')
            changed += 1
        if i:
            alternative = policy.copy()
            alternative[i-1], alternative[i] = alternative[i], alternative[i-1]
            check_report(data, audit(path, *alternative), 16)
            audit(path, *alternative, match, error='manifest-mismatch')
            changed += 1
    assert changed == 63 and witness.read_bytes() == trusted

    first = struct.calcsize('<8sQQ32sHHII')
    payload = b''.join(struct.pack('<QQ', *row) for row in regions)
    assert trusted[first:first+len(payload)] == payload
    for offset in range(first, first+len(payload)):
        witness.write_bytes(flipped(trusted, offset))
        audit(path, *policy, match, error='manifest-mismatch')
    witness.write_bytes(trusted)
    assert 'trust=matched' in audit(path, *policy, match)[0]
    print(f'region_mismatches={changed} region_byte_rejections={len(payload)}')
    return changed + len(payload)


def register_manifest(tmp):
    # This image has no data-dependent branches or memory addresses. Every
    # label set is admissible, but it must match the exact mask on disk.
    data = multi_rx()
    path = tmp/'labels'
    path.write_bytes(data)
    mismatches = 0
    for size in (1, 2, 3):
        for group in combinations(LABEL_BITS, size):
            mask = sum(1 << i for i in group)
            witness = tmp/f'labels-{mask}.bin'
            names = [REGISTERS[i] for i in group]
            report = audit(path, '--secrets='+','.join(names), '--emit='+str(witness))
            check_report(data, report, 16, witness, mask)
            match = '--manifest='+str(witness)
            reordered = ['--secrets='+name for name in reversed(names)]
            assert 'trust=matched' in audit(path, *reordered, match)[0]
            # Each label must participate in matching the saved policy,
            # regardless of its position or how the flags were grouped.
            for i in range(size):
                subset = reordered[:i] + reordered[i+1:]
                audit(path, *subset, match, error='manifest-mismatch')
                mismatches += 1
    assert mismatches == 1590
    print(f'register_policy_mismatches={mismatches}')
    return mismatches


def dense_labels(tmp):
    # Omit two of the 15 labelable registers. Replace one omission at
    # a time: the register count, memory policy and image stay identical.
    path = tmp/'dense-labels'
    data = multi_rx()
    path.write_bytes(data)
    witnesses = {}
    for omitted in combinations(LABEL_BITS, 2):
        selected = [i for i in LABEL_BITS if i not in omitted]
        mask = sum(1 << i for i in selected)
        witness = tmp/f'dense-{mask}.bin'
        labels = [REGISTERS[i] for i in selected]
        flags = ('--secrets='+','.join(labels), '--memory=0x600000:8')
        report = audit(path, *flags, '--emit='+str(witness))
        check_report(data, report, 16, witness, mask, [(0x600000, 0x600008)])
        match = '--manifest='+str(witness)
        # Reordering and splitting labels is not a policy change.
        split = ['--secrets='+name for name in reversed(labels)]
        assert 'trust=matched' in audit(path, *split, flags[1], match)[0]
        witnesses[omitted] = flags, match
    mismatches = 0
    for omitted, (flags, _) in witnesses.items():
        for other, (_, manifest) in witnesses.items():
            if len(set(omitted).intersection(other)) == 1:
                audit(path, *flags, manifest, error='manifest-mismatch')
                mismatches += 1
    assert len(witnesses) == 105 and mismatches == 2730
    print(f'dense_label_mismatches={mismatches}')
    return mismatches


def rotating_labels(tmp):
    # Hold the complete image, memory regions and number of secret
    # registers fixed. Slide a window around the register file (excluding
    # RSP) so every nontrivial population crosses the low/high byte split.
    path = tmp/'rotations'
    data = multi_rx()
    path.write_bytes(data)
    n = len(LABEL_BITS)
    regions = [(2**k-1, 2**k+1) for k in range(4, 64, 4)]
    memory = [f'--memory={lo}:2' for lo, _ in regions]
    changed = 0
    for size in range(1, n):
        policies = {}
        for start in range(n):
            group = (LABEL_BITS*2)[start:start+size]
            mask = sum(1 << bit for bit in group)
            names = [REGISTERS[bit] for bit in group]
            witness = tmp/f'rotated-{mask}.bin'
            report = audit(path, '--secrets='+','.join(names), *memory, '--emit='+str(witness))
            check_report(data, report, 16, witness, mask, regions)
            flags = ['--secrets='+name for name in reversed(names)]
            policies[mask] = flags, '--manifest='+str(witness)
        assert len(policies) == n
        for mask, (flags, _) in policies.items():
            for other, (_, match) in policies.items():
                if mask == other:
                    assert 'trust=matched' in audit(path, *flags, *memory, match)[0]
                else:
                    audit(path, *flags, *memory, match, error='manifest-mismatch')
                    changed += 1
    assert changed == 2940
    print(f'rotated_label_mismatches={changed}')
    return changed


def striped_policies(tmp):
    # Skip four registers at a fixed stride, wrapping around the stack
    # pointer hole. Compare every label set under two region partitions.
    # Both partitions cover exactly the same bytes but move one boundary.
    path = tmp/'striped'
    data = multi_rx()
    path.write_bytes(data)
    n = len(LABEL_BITS)
    policies = {}
    for stride, start, shift in product((2, 4, 7), range(n), range(2)):
        omitted = {LABEL_BITS[(start+stride*i) % n] for i in range(4)}
        bits = [i for i in LABEL_BITS if i not in omitted]
        mask = sum(1 << i for i in bits)
        names = [REGISTERS[i] for i in bits]
        boundary = 2**32 + shift
        regions = [(2**32-8, boundary), (boundary, 2**32+8)]
        memory = [f'--memory={lo}:{hi-lo}' for lo, hi in regions]
        witness = tmp/f'striped-{mask}-{shift}.bin'
        report = audit(path, '--secrets='+','.join(names), *memory, '--emit='+str(witness))
        check_report(data, report, 16, witness, mask, regions)
        flags = ['--secrets='+name for name in reversed(names)] + memory
        policies[mask, shift] = flags, '--manifest='+str(witness)
    assert len(policies) == 90
    failures = 0
    for key, (flags, _) in policies.items():
        for other, (_, manifest) in policies.items():
            if key == other:
                assert 'trust=matched' in audit(path, *flags, manifest)[0]
            else:
                audit(path, *flags, manifest, error='manifest-mismatch')
                failures += 1
    assert failures == 90*89
    print(f'striped_policy_mismatches={failures}')
    return failures


def range_manifest(tmp):
    # Keep both digests correct while changing the reported extent of a
    # wholly unreachable RX segment. Neither the segment length nor its
    # sole coverage run may be borrowed from a different valid layout.
    path, witness = tmp/'extent', tmp/'extent.bin'
    lengths = (1, 6, 127, 128, 255, 256, 257, 4095, 4096)
    mismatches = 0
    for size in lengths:
        data = multi_rx()
        struct.pack_into('<QQ', data, 64+2*56+32, size, size)
        path.write_bytes(data)
        trusted = tmp/f'extent-{size}.bin'
        report = audit(path, '--emit='+str(trusted))
        assert check_report(data, report, 16, trusted) == [size+3, 17, 0]
        original = trusted.read_bytes()
        off, va, count, digest = list(executable(data))[-1]
        tail = struct.pack('<QQQ32sBI', off, va, count, digest, 0, size)
        assert count == size and original.endswith(tail)
        match = '--manifest='+str(witness)
        for other in lengths:
            if other == size:
                continue
            for segment, run in ((size, other), (other, size)):
                changed = struct.pack('<QQQ32sBI', off, va, segment, digest, 0, run)
                witness.write_bytes(original[:-len(tail)] + changed)
                audit(path, match, error='manifest-mismatch')
                mismatches += 1
        witness.write_bytes(original)
        assert 'trust=matched' in audit(path, match)[0]
    assert mismatches == 144
    print(f'range_mismatches={mismatches}')
    return mismatches


def coverage_manifest(tmp):
    # Shift the boundary between verified and assumed bytes in opposite
    # directions in two segments. All digests, segment sizes, run tags and
    # even the global verified and assumed byte counts remain correct.
    path, witness = tmp/'coverage', tmp/'coverage.bin'
    match = '--manifest='+str(witness)
    sizes = (17, 55, 56, 255, 256, 4096)
    row = struct.calcsize('<QQQ32s')
    runs = struct.calcsize('<BIBI')
    first = struct.calcsize('<8sQQ32sHHII') + row
    second = first + runs + row
    mismatches = 0
    for left, right in product(sizes, repeat=2):
        data = multi_rx()
        for i, size in enumerate((left, right)):
            struct.pack_into('<QQ', data, 64+56*i+32, size, size)
        path.write_bytes(data)
        trusted = tmp/f'coverage-{left}-{right}.bin'
        report = audit(path, '--emit='+str(trusted))
        assert check_report(data, report, 16, trusted) == [left+right+6-17, 17, 0]
        original = trusted.read_bytes()
        assert struct.unpack_from('<BIBI', original, first) == (1, 14, 0, left-14)
        assert struct.unpack_from('<BIBI', original, second) == (1, 3, 0, right-3)
        for checked_left in range(1, 17):
            if checked_left == 14:
                continue
            checked_right = 17-checked_left
            changed = bytearray(original)
            struct.pack_into('<BIBI', changed, first, 1, checked_left, 0, left-checked_left)
            struct.pack_into('<BIBI', changed, second, 1, checked_right, 0, right-checked_right)
            witness.write_bytes(changed)
            audit(path, match, error='manifest-mismatch')
            mismatches += 1
        witness.write_bytes(original)
        assert 'trust=matched' in audit(path, match)[0]
    assert mismatches == 540
    print(f'coverage_mismatches={mismatches}')
    return mismatches


def partition_manifest(tmp):
    # The same set of bytes can be covered by different adjacent regions.
    # Keep the payload, endpoints, lengths in aggregate and register policy
    # fixed. Each partition must match its own manifest and only its own.
    path, trusted, candidate = tmp/'partition', tmp/'partition.bin', tmp/'split.bin'
    data = multi_rx()
    path.write_bytes(data)
    span = 48
    starts = [0] + [2**n-span//2 for n in (8, 16, 24, 32, 48, 63)] + [2**64-1-span]
    header_bytes = struct.calcsize('<8sQQ32sHHII')
    baseline, replay = '--manifest='+str(trusted), '--manifest='+str(candidate)
    mismatches = 0
    for lo in starts:
        hi = lo + span

        def flags(offset):
            return ('--secrets=rdi,rsi', f'--memory={lo:#x}:{offset}',
                    f'--memory={lo+offset}:{span-offset:#x}')

        mid = lo + span//2
        policy = flags(span//2)
        lines = audit(path, *policy, '--emit='+str(trusted))
        check_report(data, lines, 16, trusted, 192, [(lo, mid), (mid, hi)])
        original = trusted.read_bytes()
        for offset in range(1, span):
            if lo+offset == mid:
                continue
            split = flags(offset)
            changed = bytearray(original)
            struct.pack_into('<QQ', changed, header_bytes+8, lo+offset, lo+offset)
            candidate.write_bytes(changed)
            assert 'trust=matched' in audit(path, *split, replay)[0]
            audit(path, *split, baseline, error='manifest-mismatch')
            audit(path, *policy, replay, error='manifest-mismatch')
            mismatches += 2
        assert trusted.read_bytes() == original
        assert 'trust=matched' in audit(path, *policy, baseline)[0]
        trusted.unlink()
    assert mismatches == 736
    print(f'partition_mismatches={mismatches}')
    return mismatches


def shuffled_manifest(tmp):
    # Swapping widths preserves the number and multiset of region sizes,
    # both outer endpoints and the union. Swaps of non-neighbours also
    # shift all intervening regions. Test each direction independently.
    path = tmp/'shuffled'
    data = multi_rx()
    path.write_bytes(data)
    widths = (1, 3, 9, 17)
    span = sum(widths)
    starts = [0] + [2**n-span//2 for n in (8, 16, 24, 32, 48, 63)] + [2**64-1-span]
    mismatches = 0
    for base in starts:
        policies = {}
        for order in permutations(widths):
            lo = base
            flags = ['--secrets=rdi,rsi']
            regions = []
            for width in order:
                flags.append(f'--memory={lo:#x}:{width}')
                regions.append((lo, lo+width))
                lo += width
            assert lo == base+span
            witness = tmp/f'shuffled-{base}-{len(policies)}.bin'
            report = audit(path, *flags, '--emit='+str(witness))
            check_report(data, report, 16, witness, 192, regions)
            own = '--manifest='+str(witness)
            assert 'trust=matched' in audit(path, *flags, own)[0]
            policies[order] = flags, own
        assert len(policies) == 24
        for order, (flags, _) in policies.items():
            for i, j in combinations(range(4), 2):
                swapped = list(order)
                swapped[i], swapped[j] = swapped[j], swapped[i]
                other = policies[tuple(swapped)][1]
                audit(path, *flags, other, error='manifest-mismatch')
                mismatches += 1
    assert mismatches == 1152
    print(f'shuffled_mismatches={mismatches}')
    return mismatches


def paired_policies(tmp):
    # Cross the low/high register mask boundary and slide one memory
    # interval by one byte. Neither the label count nor the length changes.
    # Every combination must authorize only its own complete witness.
    path = tmp/'paired'
    data = multi_rx()
    path.write_bytes(data)
    regs = 'rax rcx rdx rbx rsp rbp rsi rdi'.split()
    starts = [0] + [2**n-4 for n in (8, 12, 16, 32, 48, 63)] + [2**64-10]
    mismatches = 0
    for bit, reg in enumerate(regs):
        if reg == 'rsp':
            continue
        for base in starts:
            policies = []
            for bank, delta in product(range(2), repeat=2):
                name = f'r{bit+8}' if bank else reg
                lo = base+delta
                flags = ('--secrets='+name, f'--memory={lo:#x}:8')
                witness = tmp/f'paired-{name}-{lo}.bin'
                report = audit(path, *flags, '--emit='+str(witness))
                check_report(data, report, 16, witness, 1 << (bit+8*bank), [(lo, lo+8)])
                policies.append((flags, '--manifest='+str(witness)))
            for flags, own in policies:
                assert 'trust=matched' in audit(path, *flags, own)[0]
                for _, other in policies:
                    if own != other:
                        audit(path, *flags, other, error='manifest-mismatch')
                        mismatches += 1
    assert mismatches == 672
    print(f'paired_policy_mismatches={mismatches}')
    return mismatches


def streamed_manifest(tmp):
    # Check EOF at every byte of a full-policy witness independently of
    # the image length. Each proper prefix and each single-byte deletion
    # must fail, even inside repeated zero bytes and the last coverage run.
    path, witness = tmp/'stream-image', tmp/'stream.bin'
    data = multi_rx()
    path.write_bytes(data)
    regions = [(i*4096, i*4096+i+1) for i in range(16)]
    flags = ['--secrets='+','.join(REGISTERS[i] for i in LABEL_BITS)]
    flags.extend(f'--memory={lo}:{hi-lo}' for lo, hi in regions)
    report = audit(path, *flags, '--emit='+str(witness))
    check_report(data, report, 16, witness, sum(1 << i for i in LABEL_BITS), regions)
    trusted = witness.read_bytes()
    # Header, policy, three segment descriptors and five coverage runs.
    assert len(trusted) == 68+16*16+3*56+5*5
    match = '--manifest=/dev/stdin'
    mismatches = 0
    for i in range(len(trusted)):
        for altered in (trusted[:i], trusted[:i]+trusted[i+1:], trusted[:i]+trusted[i:i+1]+trusted[i:]):
            refusal = checked(AUDIT, path, *flags, match, data=altered, status=1)
            assert refusal.stdout == b'rejected manifest-mismatch\n'
            mismatches += 1
    accepted = checked(AUDIT, path, *flags, match, data=trusted).stdout.decode().splitlines()
    assert 'trust=matched' in accepted[0] and accepted[1:] == report[1:]
    print(f'manifest_stream_mismatches={mismatches}')
    return mismatches


def native_fixture(tmp, sources, compiler, mode):
    path = tmp/'subject'
    checked(compiler, mode, *sources, '-o', path)
    original = read_exe(path)
    frames, magic = struct.unpack_from('<Q8s', original, len(original)-16)
    table = len(original)-16*(frames+1)
    assert frames and magic == b'BLADETV1' and table-28 >= 152
    for verifier in ('blade1', 'blade_rel'):
        checked(BUILD/'compiler'/verifier, 'verify', path)
    line, = audit(path, '--native')
    assert line.startswith(f'accepted native structural-only frames={frames} ')
    assert checked(AUDIT, '/dev/stdin', '--native', data=original).stdout == (line+'\n').encode()
    return path, original, table, frames, line


def frame_aliases(tmp, sources, compiler, mode):
    # Cover all ordered pairs, including the first and last entries. Only
    # the start offset changes; policy, cleanup and stack remain intact.
    path, original, table, frames, line = native_fixture(tmp, sources, compiler, mode)
    image = bytearray(original)
    rows = range(table, len(original)-16, 16)
    starts = [struct.unpack_from('<I', original, row)[0] for row in rows]
    assert len(starts) == frames and starts == sorted(set(starts))
    rejected = 0
    for dst, src in permutations(rows, 2):
        image[dst:dst+4] = original[src:src+4]
        refusal = checked(AUDIT, '/dev/stdin', '--native', data=image, status=1)
        assert refusal.stdout == b'offset=0 rejected native-structure\n'
        image[dst:dst+4] = original[dst:dst+4]
        rejected += 1
    assert image == original and audit(path, '--native') == [line]
    return frames*(frames-1), rejected


def layout_boundaries(tmp, sources, compiler, mode):
    # Check distinct origins for the entry CALL, the stub JMP and frame
    # offsets. A canonical native file has no ELF section table.
    path, original, table, _, line = native_fixture(tmp, sources, compiler, mode)
    end, stub = len(original), table-28
    image = bytearray(original)
    assert 132 + struct.unpack_from('<i', image, 128)[0] == stub
    assert struct.unpack_from('<Q', image, 40)[0] == 0
    assert struct.unpack_from('<HHH', image, 58) == (0, 0, 0)
    rejected = 0

    def refuse(data, reason=b'offset=0 rejected native-structure\n'):
        nonlocal rejected
        result = checked(AUDIT, '/dev/stdin', '--native', data=data, status=1)
        assert result.stdout == reason, (sources, mode, result.stdout)
        rejected += 1

    for region in (range(168), range(stub, table+16), range(end-16, end+1)):
        for target in region:
            for offset, origin in ((128, 132), (table-4, table), (table, 0)):
                if offset == 128 and target == stub:
                    continue
                struct.pack_into('<i', image, offset, target-origin)
                refuse(image)
                image[offset:offset+4] = original[offset:offset+4]
            # Section header zero followed by a second header. The
            # native ABI rejects these fields regardless of file extent.
            struct.pack_into('<Q', image, 40, target)
            struct.pack_into('<HHH', image, 58, 64, 2, 0)
            refuse(image)
            image[40:48], image[58:64] = original[40:48], original[58:64]

    # An extra section table outside PT_LOAD must not turn bytes of the
    # headers, code or frame directory into an ELF64 symbol table. Keep
    # the entire original load extent, including its footer, in place.
    sections = (end+7) & ~7
    extended = image + bytearray(sections-end + 3*64)
    struct.pack_into('<Q', extended, 40, sections)
    struct.pack_into('<HHH', extended, 58, 64, 3, 0)
    struct.pack_into('<IIQQQQIIQQ', extended, sections+64, 0, 3, 0, 0, 0, 1, 0, 0, 1, 0)
    for offset in (0, 64, 120, stub, table, end-24):
        struct.pack_into('<IIQQQQIIQQ', extended, sections+128,
                         0, 2, 0, 0, offset, 24, 1, 1, 8, 24)
        refuse(extended)

    for shift in range(3):
        alignment = 4096 << shift
        address = 0x400000 + alignment
        struct.pack_into('<Q', image, 24, address+120)
        struct.pack_into('<QQ', image, 80, address, address)
        struct.pack_into('<Q', image, 112, alignment)
        refuse(image)
        struct.pack_into('<Q', image, 112, alignment+1)
        refuse(image, b'rejected elf\n')
        image[:120] = original[:120]
    for cut in (63, 64, 119, 120, 127, 128, 131, 132, stub-1, stub,
                table-4, table-1, table, table+7, table+15, end-9, end-8, end-1):
        refuse(original[:cut], b'rejected elf\n')
    assert image == original and audit(path, '--native') == [line]
    return rejected


def load_windows(tmp, sources, compiler, mode):
    # An ELF load may omit header bytes while retaining the original
    # entry and every instruction address. The native format may not.
    path, original, table, _, line = native_fixture(tmp, sources, compiler, mode)
    image = bytearray(original)
    n = len(image)
    rejected = 0

    def refuse(reason):
        nonlocal rejected
        result = checked(AUDIT, '/dev/stdin', '--native', data=image, status=1)
        assert result.stdout == reason, (sources, mode, result.stdout)
        rejected += 1

    native = b'offset=0 rejected native-structure\n'
    elf = b'rejected elf\n'
    entry, = struct.unpack_from('<Q', image, 24)
    for start in range(1, 121):
        address = entry - 120 + start
        struct.pack_into('<5Q', image, 72, start, address, address, n-start, n-start)
        refuse(native)
        struct.pack_into('<Q', image, 72, start-1)
        refuse(elf)
        struct.pack_into('<Q', image, 72, start)
        struct.pack_into('<Q', image, 104, n)
        refuse(elf)
        struct.pack_into('<Q', image, 96, n)
        refuse(elf)
    image[:120] = original[:120]

    # Set the load bias to an odd number of alignment units.
    # Cross the entry offset and the edges of the header fields. The
    # unmodified permissions and alignment pass generic ELF, not native.
    cuts = (0, 1, 23, 24, 31, 32, 63, 64, 111, 112, 119, 120)
    for bit, start in product(range(12, 23), cuts):
        align = 1 << bit
        base = 0x800000 + align
        addr = base + start
        struct.pack_into('<Q', image, 24, base+120)
        struct.pack_into('<6Q', image, 72, start, addr, addr, n-start, n-start, align)
        assert addr % align == start and addr % (2*align) != start
        refuse(native)
        struct.pack_into('<Q', image, 112, 2*align)
        refuse(elf)
        struct.pack_into('<Q', image, 112, align)
        for flags in (4, 7):  # NX entry, writable executable load
            struct.pack_into('<I', image, 68, flags)
            refuse(elf)
        image[:120] = original[:120]

    # Move the program header table past EOF of the original load.
    # Cut between two RX mappings at each file/memory size, alignment
    # and startup byte. The segment owning entry switches at cut 121.
    ph = (n+7) & ~7
    image.extend(bytes(ph-n + 2*56))
    struct.pack_into('<Q', image, 32, ph)
    struct.pack_into('<H', image, 56, 2)
    for cut, order in product(range(96, 152), permutations((ph, ph+56))):
        lo, hi = order
        owner = hi if cut <= 120 else lo
        struct.pack_into('<Q', image, 24, 0xa00078 if cut <= 120 else entry)
        struct.pack_into('<II6Q', image, lo, 1, 5, 0, 0x400000, 0x400000, cut, cut, 1 << 21)
        addr = 0xa00000 + cut
        struct.pack_into('<II6Q', image, hi, 1, 5, cut, addr, addr, n-cut, n-cut, 1 << 21)
        refuse(native)
        for flags in (4, 7):
            struct.pack_into('<I', image, owner+4, flags)
            refuse(elf)
        struct.pack_into('<I', image, owner+4, 5)
        struct.pack_into('<Q', image, hi+48, 1 << 22)
        refuse(elf)
        struct.pack_into('<Q', image, hi+48, 1 << 21)
        struct.pack_into('<Q', image, lo+40, cut+1)  # executable zero fill
        refuse(elf)
        struct.pack_into('<Q', image, lo+32, cut+1)  # shared file byte
        refuse(elf)
        struct.pack_into('<QQ', image, lo+32, cut, cut)
        struct.pack_into('<Q', image, 24, entry)
        struct.pack_into('<QQ', image, hi+16, 0x400000+cut, 0x400000+cut)
        refuse(elf)  # disjoint virtual bytes, shared page
    del image[n:]
    image[:64] = original[:64]

    # Relocate code by one page, leaving data to fill its old page. Cut
    # at every program header byte, through the first entry byte.
    image.extend(bytes(ph-n + 112))
    moved = entry+4096
    struct.pack_into('<QQ', image, 24, moved, ph)
    struct.pack_into('<H', image, 56, 2)
    for cut, (data, code) in product(range(64, 121), permutations((ph, ph+56))):
        addr = moved-120+cut
        struct.pack_into('<II6Q', image, data, 1, 6, 0, entry-120, entry-120, cut, 4096, 1 << 21)
        struct.pack_into('<II6Q', image, code, 1, 5, cut, addr, addr, n-cut, n-cut, 4096)
        assert moved-addr+cut == 120 and addr % 8192 != cut
        refuse(native)
        tail = image.pop()
        refuse(elf)  # one missing byte in the second program header
        image.append(tail)
        for pc in (entry, addr-1):  # non-executable mapping, then gap
            struct.pack_into('<Q', image, 24, pc)
            refuse(elf)
        struct.pack_into('<Q', image, 24, moved)
        for flags in (4, 7):
            struct.pack_into('<I', image, code+4, flags)
            refuse(elf)
        struct.pack_into('<I', image, code+4, 5)
        struct.pack_into('<Q', image, code+48, 8192)
        refuse(elf)
        struct.pack_into('<Q', image, code+48, 4096)
        struct.pack_into('<I', image, data+4, 5)
        refuse(elf)  # zero fill on executable load
        struct.pack_into('<I', image, data+4, 6)
        for extent in (4097, 4096+cut, 4097+cut):
            # Sharing only a page, touching the first RX byte, covering it.
            struct.pack_into('<Q', image, data+40, extent)
            refuse(elf)
    del image[n:]
    image[:64] = original[:64]

    # Give a copy of the ELF header its own mapping in the last user
    # page. Try every file suffix in both header orders. The added load
    # may end exactly at the user limit, but only by zero-filling data.
    last = (1 << 47)-4096
    page = (ph+112+8191) & ~8191
    image.extend(bytes(page-n))
    image.extend(original[:64])
    struct.pack_into('<Q', image, 32, ph)
    struct.pack_into('<H', image, 56, 2)
    for cut, (code, data) in product(range(64), permutations((ph, ph+56))):
        image[code:code+56] = original[64:120]
        addr = last+cut
        struct.pack_into('<II6Q', image, data, 1, 6, page+cut, addr, addr, 64-cut, 64-cut, 4096)
        refuse(native)
        struct.pack_into('<Q', image, 24, addr)
        refuse(elf)
        struct.pack_into('<Q', image, 24, entry)
        struct.pack_into('<I', image, data+4, 7)
        refuse(elf)
        struct.pack_into('<I', image, data+4, 5)
        refuse(native)
        struct.pack_into('<Q', image, data+40, 4096-cut)
        refuse(elf)  # executable zero fill
        struct.pack_into('<I', image, data+4, 6)
        refuse(native)
        tail = image.pop()
        refuse(elf)
        image.append(tail)
        struct.pack_into('<Q', image, data+40, 4097-cut)
        refuse(elf)
        struct.pack_into('<QQ', image, data+40, 4096-cut, 8192)
        refuse(elf)
    del image[n:]
    image[:64] = original[:64]

    # BSS has an empty file range exactly at EOF, even at a nonzero
    # offset within its page. Its virtual extent still occupies a page.
    base, = struct.unpack_from('<Q', image, 80)
    size, = struct.unpack_from('<Q', image, 104)
    after = (base+size+4095) & ~4095
    assert base >= 4096 and base % 4096 == 0
    page = (ph+3*56+4096) & ~4095
    for cut in (0, 1, 7, 8, 63, 64, 119, 120, 2047, 2048, 4094, 4095):
        image.extend(bytes(page+cut-n))
        struct.pack_into('<Q', image, 32, ph)
        struct.pack_into('<H', image, 56, 3)
        for code, low, high in permutations((ph, ph+56, ph+112)):
            image[code:code+56] = original[64:120]
            regions = [(low, base-4096+cut), (high, after+cut)]
            for header, addr in regions:
                struct.pack_into('<II6Q', image, header, 1, 6, len(image), addr, addr,
                                 0, 4096-cut, 4096)
            refuse(native)
            tail = image.pop()
            refuse(elf)
            image.append(tail)
            for header, addr in regions:
                for pos, fmt, value in ((24, '<Q', addr), (header+4, '<I', 5),
                                        (header+40, '<Q', 0), (header+32, '<Q', 1)):
                    saved, = struct.unpack_from(fmt, image, pos)
                    struct.pack_into(fmt, image, pos, value)
                    refuse(elf)
                    struct.pack_into(fmt, image, pos, saved)
            struct.pack_into('<Q', image, low+40, 4097-cut)
            refuse(elf)
            struct.pack_into('<Q', image, low+40, 4096-cut)
            for addr in (after-4096+cut, base-4096+cut):
                struct.pack_into('<Q', image, high+16, addr)
                refuse(elf)
        del image[n:]
    image[:64] = original[:64]

    # Isolate one file byte in a third RX mapping. PC must be exactly
    # that address. A shared file endpoint is valid, but overlapping
    # the byte or a virtual page with either neighbor is not.
    image.extend(bytes(ph-n + 3*56))
    struct.pack_into('<Q', image, 32, ph)
    struct.pack_into('<H', image, 56, 3)

    def executable(header, start, stop, bias):
        addr = bias + start
        struct.pack_into('<II6Q', image, header, 1, 5, start, addr, addr,
                         stop-start, stop-start, 1 << 21)

    for cut, (lo, mid, hi) in product(range(112, 128), permutations((ph, ph+56, ph+112))):
        pc = 0x800000 + cut
        struct.pack_into('<Q', image, 24, pc)
        executable(lo, 0, cut, 0x400000)
        executable(mid, cut, cut+1, 0x800000)
        executable(hi, cut+1, n, 0xc00000)
        refuse(native)
        for addr in (pc-1, pc+1):
            struct.pack_into('<Q', image, 24, addr)
            refuse(elf)
        struct.pack_into('<Q', image, 24, pc)
        for flags in (4, 7):
            struct.pack_into('<I', image, mid+4, flags)
            refuse(elf)
        for bias in (0x400000, 0xc00000):
            executable(mid, cut, cut+1, bias)
            struct.pack_into('<Q', image, 24, bias+cut)
            refuse(elf)
        struct.pack_into('<Q', image, 24, pc)
        executable(mid, cut, cut+1, 0x800000)
        struct.pack_into('<Q', image, mid+40, 2)
        refuse(elf)
        for size in (2, 0):
            executable(mid, cut, cut+size, 0x800000)
            refuse(elf)
        executable(mid, cut, cut+1, 0x800000)
        executable(lo, 0, cut+1, 0x400000)
        refuse(elf)
        executable(lo, 0, cut, 0x400000)
        executable(hi, cut, n, 0xc00000)
        refuse(elf)
    del image[n:]
    image[:64] = original[:64]

    # Use all 64 program headers for single-byte RX loads. Move the PC
    # through every slot in the ELF header, then through the startup
    # window. Header order and address order differ by an odd stride.
    for start in (0, 88):
        image.extend(bytes(ph-n + 64*56))
        struct.pack_into('<Q', image, 32, ph)
        struct.pack_into('<H', image, 56, 64)
        headers = [ph+56*(17*i % 64) for i in range(64)]
        for i, h in enumerate(headers):
            executable(h, start+i, start+i+1, (2+i) << 21)
        for i, h in enumerate(headers):
            off, bias = start+i, (2+i) << 21
            pc = bias+off
            struct.pack_into('<Q', image, 24, pc)
            refuse(native)
            end = image.pop()
            refuse(elf)
            image.append(end)
            image.extend(bytes(56))  # the extra PT_NULL fits, but exceeds the limit
            struct.pack_into('<H', image, 56, 65)
            refuse(elf)
            struct.pack_into('<H', image, 56, 64)
            del image[-56:]
            for addr in (pc-1, pc+1):
                struct.pack_into('<Q', image, 24, addr)
                refuse(elf)
            struct.pack_into('<Q', image, 24, pc)
            for kind, flags in ((1, 4), (1, 7), (0, 5)):
                struct.pack_into('<II', image, h, kind, flags)
                refuse(elf)
            struct.pack_into('<II', image, h, 1, 5)
            j = i ^ 32
            peer, other = start+j, (2+j) << 21
            executable(headers[j], off, off+1, other)
            refuse(elf)
            executable(headers[j], peer, peer+1, bias)
            for flags in (4, 5, 6):
                struct.pack_into('<I', image, headers[j]+4, flags)
                refuse(elf)
            executable(headers[j], peer, peer+1, other)
        del image[n:]
        image[:64] = original[:64]

    # Alternate two-byte code and empty file ranges. The last data
    # page ends exactly at the address ceiling. Exercise both ends of
    # each mapping in increasing and decreasing program header order.
    for reverse in (False, True):
        image.extend(bytes(ph-n + 64*56))
        struct.pack_into('<Q', image, 32, ph)
        struct.pack_into('<H', image, 56, 64)
        rows = list(range(ph, ph+64*56, 56))
        if reverse:
            rows.reverse()
        pages = [(1 << 47) - (64-i)*4096 for i in range(64)]
        for i, (h, page) in enumerate(zip(rows, pages, strict=True)):
            off, size, mem, flags = (0, 0, 4096, 6) if i%2 else (i, 2, 2, 5)
            struct.pack_into('<II6Q', image, h, 1, flags, off, page+off, page+off,
                             size, mem, 4096)
        for i, edge in product(range(0, 64, 2), (0, 1)):
            rx, bss = rows[i:i+2]
            page, data = pages[i:i+2]
            start = page+i
            struct.pack_into('<Q', image, 24, start+edge)
            refuse(native)
            for h, key, size, bad in ((0, 24, 8, start+2 if edge else start-1),
                                      (0, 24, 8, data+4095 if edge else data),
                                      (bss, 40, 8, 4097), (bss, 40, 8, 0),
                                      (bss, 4, 4, 5), (bss, 16, 8, page),
                                      (rx, 32, 8, 3), (rx, 40, 8, 3), (rx, 4, 4, 4)):
                field = slice(h+key, h+key+size)
                saved = image[field]
                image[field] = bad.to_bytes(size, 'little')
                refuse(elf)
                image[field] = saved
        del image[n:]
        image[:64] = original[:64]

    # The entry is the first byte in the second RX page. A data page
    # immediately precedes the first RX page. Leave room in the file for
    # a page-congruent but misaligned alternative executable offset.
    cross_ph = max(8192+64, ph)
    image.extend(bytes(cross_ph+112-n))
    struct.pack_into('<Q', image, 32, cross_ph)
    struct.pack_into('<H', image, 56, 2)
    cuts = (1, 2, 3, 4, 7, 8, 9, 15, 16, 17, 23, 31, 32, 33, 47, 63)
    for cut, shift, (rx, data) in product(cuts, (13, 21, 32), permutations((cross_ph, cross_ph+56))):
        align = 1 << shift
        bias = (1 << 47) - align
        off = 4096-cut
        start = bias+off
        struct.pack_into('<Q', image, 24, bias+4096)
        struct.pack_into('<II6Q', image, rx, 1, 5, off, start, start, 64, 64, align)
        struct.pack_into('<II6Q', image, data, 1, 6, 0, bias-4096, bias-4096, 1, 4096, 4096)
        refuse(native)
        for key, width, value in ((24, 8, start-1), (24, 8, start+64),
                                  (data+16, 8, bias), (data+16, 8, bias+4096),
                                  (data+40, 8, 4097), (data+48, 8, 8192), (data+4, 4, 5),
                                  (rx+8, 8, off+4096), (rx+40, 8, 63), (rx+40, 8, 65),
                                  (rx+4, 4, 6), (rx+48, 8, 2*align), (rx+48, 8, align+4096)):
            field = slice(key, key+width)
            saved = image[field]
            image[field] = value.to_bytes(width, 'little')
            refuse(elf)
            image[field] = saved
    del image[n:]
    image[:64] = original[:64]

    # Preserve the sum of the two signed displacements, moving the call
    # and jump targets in opposite directions by up to one stub length.
    call, = struct.unpack_from('<i', image, 128)
    jump, = struct.unpack_from('<i', image, table-4)
    assert 132+call == table-28 and 152 <= table+jump < table-28
    for size, sign in product(range(1, 29), (-1, 1)):
        struct.pack_into('<i', image, 128, call+size*sign)
        struct.pack_into('<i', image, table-4, jump-size*sign)
        refuse(native)
    struct.pack_into('<i', image, 128, call)
    struct.pack_into('<i', image, table-4, jump)

    # Place section zero across the footer, from the full header down to
    # an empty range. None of these edits changes the mapped extent.
    struct.pack_into('<HHH', image, 58, 64, 1, 0)
    for offset in range(n-64, n+1):
        struct.pack_into('<Q', image, 40, offset)
        refuse(native)
    image[:120] = original[:120]

    # Check the individual initializers, not just their total. Enumerate
    # unordered pairs and both signs. The top bit is its own inverse.
    stub = table-28
    offsets = [stub+1, stub+7, stub+13, stub+19]
    words = [struct.unpack_from('<I', image, at)[0] for at in offsets]
    assert words == [257, 2, 257, 257]
    seen = set()
    for i, j in combinations(range(4), 2):
        for bit, direction in product(range(31), (-1, 1)):
            delta = direction << bit
            changed = words.copy()
            changed[i] = (words[i] + delta) % 2**32
            changed[j] = (words[j] - delta) % 2**32
            assert sum(changed) % 2**32 == sum(words)
            seen.add(tuple(changed))
            for at, value in zip(offsets, changed):
                struct.pack_into('<I', image, at, value)
            refuse(native)
    assert len(seen) == 12*31
    image[stub:table] = original[stub:table]
    assert image == original and audit(path, '--native') == [line]
    return rejected


def native_pairs(tmp, sources, compiler, mode):
    # The canonical single segment, bootstrap entry and frame directory
    # are checked independently of the code. Toggle neighbouring bits in
    # every byte, including the high/low pair across the byte boundary.
    path, original, table, _, line = native_fixture(tmp, ['--nonfunc', *sources], compiler, mode)
    image = bytearray(original)
    rejected = 0
    for block in (range(152), range(table-28, table), range(len(image)-16, len(image))):
        for offset in block:
            for shift in range(8):
                mask = (1 << shift) | (1 << ((shift+1) % 8))
                image[offset] ^= mask
                refusal = checked(AUDIT, '/dev/stdin', '--native', data=image, status=1)
                if offset < 120:
                    assert refusal.stdout in (b'rejected elf\n', b'offset=0 rejected native-structure\n')
                else:
                    assert refusal.stdout == b'offset=0 rejected native-structure\n'
                rejected += 1
                image[offset] ^= mask
    assert image == original and audit(path, '--native') == [line]
    return rejected


def independent_controls(tmp):
    # Keep subprocess-heavy cases independent, especially when every
    # CLI invocation starts the sanitizer runtime. A private directory
    # per family prevents simultaneous manifest writers from colliding.
    cases = [(striped_policies, 90*89), (dense_labels, 105*2*13),
             (rotating_labels, 14*15*14), (register_manifest, 15+15*14+15*14*13//2),
             (streamed_manifest, 3*517), (shuffled_manifest, 8*24*6),
             (paired_policies, 7*8*4*3), (region_manifest, 16*3+15+16*16),
             (partition_manifest, 8*46*2), (range_manifest, 9*8*2),
             (coverage_manifest, 6*6*15)]
    codegen = ROOT/'test/blade/codegen'
    samples = [sorted((ROOT/'examples/meter').glob('*.blade')),
               [ROOT/'test/runner/fixtures/specialize.blade'],
               [codegen/'index_guards.blade'], [codegen/'counted_loops.blade']]
    profiles = [('blade1', '--internal-dev'), ('blade_rel', 'build')]
    products = list(product(samples, profiles))
    # The stack-fuel helper selects the wide ABI. Use a local copy so
    # this check need not wait for the concurrent native image build.
    wide = tmp/'wide.blade'
    wide.write_text('(module Wide (export) (import) (fn unused () u64 (stack-fuel 1) '
                    '(bounds (stack 32) (steps 8)) (return 0)))\n')
    json = ['--nonfunc', '--std', '--std-dir', ROOT/'src/std', ROOT/'test/blade/stdlib/std_json.blade']
    directories = [[codegen/'register_homes.blade'], json, [*json, wide]]
    with ThreadPoolExecutor(max_workers=10) as pool:
        checks = []
        for run, expected in cases:
            directory = tmp/run.__name__
            directory.mkdir()
            checks.append((pool.submit(run, directory), expected))
        for i, (sources, (compiler, mode)) in enumerate(products):
            directory = tmp/f'native-pairs-{i}'
            directory.mkdir()
            result = pool.submit(native_pairs, directory, sources, BUILD/'compiler'/compiler, mode)
            checks.append((result, (152+28+16)*8))
        subjects = samples + directories + [[codegen/'constants.blade'], [codegen/'copy_edges.blade']]
        layouts = list(product(subjects, profiles))
        per_layout = 4*(168+44+17)-1 + 6 + 6 + 18
        for i, (sources, (compiler, mode)) in enumerate(layouts):
            directory = tmp/f'layout-{i}'
            directory.mkdir()
            result = pool.submit(layout_boundaries, directory, sources, BUILD/'compiler'/compiler, mode)
            checks.append((result, per_layout))
        windows = list(product(subjects, profiles + [('blade_rel', '--internal-release')]))
        per_window = 120*4 + 11*12*4 + 56*2*7 + 57*2*11 + 64*2*9 + 12*6*13 + 16*6*12
        per_window += 2*64*12 + 2*64*10 + 16*3*2*14 + 28*2 + 65 + 12*31
        for i, (sources, (compiler, mode)) in enumerate(windows):
            directory = tmp/f'windows-{i}'
            directory.mkdir()
            result = pool.submit(load_windows, directory, sources, BUILD/'compiler'/compiler, mode)
            checks.append((result, per_window))
        aliases = []
        for i, (sources, (compiler, mode)) in enumerate(product(directories, profiles)):
            directory = tmp/f'frame-aliases-{i}'
            directory.mkdir()
            aliases.append(pool.submit(frame_aliases, directory, sources, BUILD/'compiler'/compiler, mode))
        attempts = rejected = 0
        for result, expected in checks:
            attempts += expected
            rejected += result.result()
            assert attempts == rejected
        changes = 0
        for future in aliases:
            expected, count = future.result()
            assert expected == count
            attempts += expected
            rejected += count
            changes += count
    print(f'window_images={len(windows)} window_rejected={len(windows)*per_window}')
    print(f'layout_images={len(layouts)} layout_rejected={len(layouts)*per_layout}')
    print(f'frame_alias_images={len(aliases)} frame_start_aliases={changes}')
    print(f'native_pair_images={len(products)} pair_rejections={len(products)*196*8}')
    return attempts, rejected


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
    matched = audit(path, *policy, match)
    assert 'trust=matched' in matched[0] and matched[1:] == report[1:]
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

    rejected = seed_rejections

    def tamper(target, altered, error='manifest-mismatch'):
        nonlocal rejected
        target.write_bytes(altered)
        audit(path, *policy, match, error=error)
        rejected += 1

    # Valid alternatives must pass on their own and fail against the original
    # manifest for that reason alone. Changing the entry skips the CALL.
    variants = [(24, struct.pack('<Q', 0x401005), 0),
                (8192, bytes.fromhex('5159'), 16),  # push/pop a different register
                (8192, bytes.fromhex('9090'), 8)]   # remove the leaf spill
    for offset, replacement, stack in variants:
        altered = bytearray(data)
        altered[offset:offset+len(replacement)] = replacement
        tamper(path, altered)
        check_report(altered, audit(path, *policy), stack)
    path.write_bytes(data)
    policies = [('--secrets=rdi,rdx', policy[1]), (policy[0], '--memory=0x600001:8'),
                (policy[0], '--memory=0x600000:7')]
    for changed in policies:
        check_report(data, audit(path, *changed), 16)
        audit(path, *changed, match, error='manifest-mismatch')
        rejected += 1
    assert manifest.read_bytes() == trusted

    # A second valid, same-size witness differs in exactly the file and
    # second RX digests. Neither a stale pair nor a partial swap matches.
    other = tmp/'other.bin'
    alternate = data.copy()
    alternate[8192:8194] = bytes.fromhex('5159')
    path.write_bytes(alternate)
    report = audit(path, *policy, '--emit='+str(other))
    check_report(alternate, report, 16, other, 192, [(0x600000, 0x600008)])
    audit(path, *policy, '--manifest='+str(other))
    path.write_bytes(data)
    stale = other.read_bytes()
    assert len(stale) == len(trusted)
    tamper(manifest, stale)
    file_digest = trusted[24:56]
    rx_digest = list(executable(data))[1][3]
    assert file_digest != rx_digest and trusted.count(rx_digest) == 1
    rx = trusted.index(rx_digest)
    swapped = bytearray(trusted)
    swapped[24:56], swapped[rx:rx+32] = rx_digest, file_digest
    tamper(manifest, swapped)
    for offset in (24, rx):
        partial = bytearray(trusted)
        partial[offset:offset+32] = stale[offset:offset+32]
        tamper(manifest, partial)
    manifest.write_bytes(trusted)
    audit(path, *policy, match)

    # A code change can fail structural validation before manifest matching.
    for off, _, size, _ in executable(data):
        for i in range(off, off+size):
            tamper(path, flipped(data, i), error='')
    for i in (8, 63, 250, 4095, len(data)-1):
        tamper(path, flipped(data, i))
    for altered in (data+b'x', data[:-1]):
        tamper(path, altered)
    path.write_bytes(data)
    for i in range(len(trusted)):
        tamper(manifest, flipped(trusted, i))
    for altered in (b'', trusted[:-1], trusted+b'x'):
        tamper(manifest, altered)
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
    attempts = sum(size for _, _, size, _ in executable(data)) + 7 + len(trusted) + 3 + 6
    attempts += len(variants) + len(policies) + 4
    assert attempts == rejected
    total, changed = independent_controls(tmp)
    attempts += total
    rejected += changed
    assert attempts == rejected and rejected >= 355000
    print('tamper_caught=%d tamper_caught_pct=%.2f' % (rejected,100*rejected/attempts))


if __name__ == '__main__':
    if len(sys.argv) == 1:
        BUILD = ROOT / 'build/elf_audit'
        AUDIT = BUILD / 'gcc'
        if not AUDIT.exists():
            raise SystemExit('Run make -C test/elf_audit check to build the tools and fixtures')
    elif len(sys.argv) == 3:
        AUDIT, BUILD = (Path(arg).resolve() for arg in sys.argv[1:])
    else:
        raise SystemExit('usage: test_elf_audit.py [AUDITOR BUILD]')
    with workspace(BUILD) as tmp:
        exact, expected = fixtures()
        label_flows()
        translation_pair(tmp)
        streamed_images(tmp)
        segment_boundaries(tmp)
        load_pairs(tmp)
        load_triples(tmp)
        compact_indices(tmp)
        integrity(tmp, seeds(tmp))
        print(f'native_peaks={exact + 3} stack_exact_pct={100*(exact+3)/(expected+3):.2f}')
