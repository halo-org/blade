"""Run natively with Python 3. Add --bench to compare the T03 git branch."""
import os
from pathlib import Path
import re
import resource
import statistics
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
T03 = 'origin/exp/T03-asm0-labels:seed/asm0_a/asm0.hex'


def invoke(program, src, status=0):
    p = subprocess.run([program], input=src, stdout=subprocess.PIPE, timeout=10)
    assert p.returncode == status, (program, src[:100], p.returncode, status)
    assert not status or not p.stdout, (src[:100], p.stdout[:100])
    return p.stdout


def executable(path, image):
    path.write_bytes(image)
    path.chmod(0o700)
    return path


def symbolic(source):
    return re.sub(rb'[a-fA-F0-9]* *#=([^\s]+)', rb' \1', source)


def build(d):
    seed = (ROOT / 'seed/hex0.hex').read_bytes()
    image = subprocess.check_output([sys.executable, ROOT / 'test/test_hex0.py', '--bootstrap'])
    hex0 = executable(d / 'hex0', image)
    assert invoke(hex0, seed) == image
    source = (HERE / 'asm0.hex').read_bytes()
    # Independent offset and displacement check before running the seed product.
    labels, uses, offset = {}, [], 0
    for line in source.splitlines():
        if line.startswith(b'#=:'):
            labels[line[3:]] = offset
        raw = bytes.fromhex(line.partition(b'#')[0].decode('ascii'))
        if raw:
            assert int(line.rpartition(b'#')[2].split()[0], 16) == offset
            offset += len(raw)
            if use := re.search(rb'#=([<%])(\w+)', line):
                size = 1 if use[1] == b'<' else 4
                uses.append((use[2], offset + int.from_bytes(raw[-size:], 'little', signed=True)))
    for label, target in uses:
        assert labels[label] == target, (label, target)
    image = invoke(hex0, source)
    assert 120 < offset == len(image) < 550
    asm = executable(d / 'asm0', image)
    assert invoke(asm, symbolic(source)) == image
    hello = executable(d / 'hello', invoke(asm, (HERE / 'hello.asm').read_bytes()))
    assert invoke(hello, b'') == b'Hello, Blade!\n'
    print(f'asm0_binary_bytes={len(image)} asm0_source_lines={len(source.splitlines())} '
          f'self_host_exact_match=1 branches={len(uses)} hello_elf_bytes={hello.stat().st_size}')
    return hex0, asm


def cases(asm, d):
    assert invoke(asm, b'') == b''
    assert invoke(asm, b'0afF $11223344 @fEdCbA9876543210#end') == struct.pack(
        '<BBIQ', 10, 255, 0x11223344, 0xfedcba9876543210)
    assert invoke(asm, b'"#;\0" 22 "" ;comment') == b'#;\0"'
    assert invoke(asm, b':x %y 90 :y %x') == struct.pack('<iBi', 1, 0x90, -9)
    assert invoke(asm, b':aB 00 :ba <aB <ba <aB') == b'\0\xfe\xfe\xfc'
    assert invoke(asm, b':x 90 ^x &x') == struct.pack('<BQQ', 0x90, 0, 0x400000)
    assert invoke(asm, b'00 :ab#abc\n&ab;def\n^ab') == struct.pack('<BQQ', 0, 0x400001, 1)
    pad = b'"' + b'p'*127 + b'"'
    assert invoke(asm, b'<x ' + pad + b' :x') == b'\x7f' + b'p'*127
    assert invoke(asm, b':x ' + pad + b' <x') == b'p'*127 + b'\x80'
    for bad in (b'0', b'0g', b'"open', b'$', b'@', b'$fffffffff', b'@10000000000000000',
                b':', b'%', b'<', b'&', b'^', b'00\0ff', b';\0', b'!x', b'@\xff', b'!'):
        invoke(asm, b'ff ' + bad, 1)
    invoke(asm, b'00 %absent', 2)
    invoke(asm, b'00 :x :x', 3)
    invoke(asm, b'<x ' + pad + b'00 :x', 4)
    invoke(asm, b':x ' + pad + b'00 <x', 4)
    for op, width in ((b'$', 4), (b'@', 8)):
        for n in range(1, 2 * width + 1):
            digits = b'f' * n
            assert invoke(asm, op + digits) == int(digits, 16).to_bytes(width, 'little')
        invoke(asm, op + b'0' * (2*width + 1), 1)
    for i in range(256):
        if i in b'0123456789abcdefABCDEF':
            assert invoke(asm, b'0'+bytes([i])) == bytes([int(chr(i), 16)])
        else:
            invoke(asm, b'0'+bytes([i]), 1)
    with open('/dev/full', 'wb') as sink:
        assert subprocess.run([asm], input=b'ff', stdout=sink).returncode == 5
    fd = os.open(d, os.O_RDONLY)
    try:
        bad = subprocess.run([asm], stdin=fd, stdout=subprocess.PIPE)
        assert bad.returncode == 5 and not bad.stdout
    finally:
        os.close(fd)

    def constrain():
        resource.setrlimit(resource.RLIMIT_AS, (48 << 20, 48 << 20))

    bad = subprocess.run([asm], input=b'ff', stdout=subprocess.PIPE, preexec_fn=constrain)
    assert bad.returncode == 5 and not bad.stdout
    # Far more forward references than buckets. Pipes also exercise partial reads.
    many = ''.join(f':L{i} <L{i+1}\n' for i in range(100000)).encode() + b':L100000'
    assert invoke(asm, many) == bytes(100000)
    expansion = b'@0 ' * 1398101
    assert len(expansion) == 2**22 - 1
    assert invoke(asm, expansion) == bytes(8 * 1398101)
    invoke(asm, expansion + b' ', 1)


def corpus():
    # A runnable threaded symbol walk. Each block calls strlen, checks EAX,
    # adds it to EBX and tail-jumps over a symbol record with three fixups.
    text = bytearray(b'''7f "ELF" 02010100 @0 0200 3e00 $1 &start ^phdr @0 $0
4000 3800 0100 0000 0000 0000
:phdr $1 $5 @0 @400000 @0 ^end ^end @1000
:start 31db e9 %fn.0
:strlen 31c0
:scan 803c0700 74 <done ffc0 eb <scan
:done c3
:error 6a01 5f 6a3c 58 0f05
''')
    size, i, total = 200*1024, 0, 0
    while True:
        symbol = f'lambda.{i}'
        block = f''':fn.{i}
488d3d %sym.{i} e8 %strlen
3d ${len(symbol):x} 75 <bad.{i}
01c3 e9 %fn.{i+1}
:bad.{i} e9 %error
:sym.{i} "{symbol}" 00 &fn.{i} ^sym.{i} @{i:x}
'''.encode()
        tail = f':fn.{i} 31ff 81fb ${total:x} 400f95c7 6a3c 58 0f05\n:end\n'.encode()
        if len(text) + len(block) + 80 > size:
            text.extend(tail)
            assert len(text) <= size
            print(f'corpus_blocks={i}')
            return bytes(text).ljust(size)
        total += len(symbol)
        text.extend(block)
        i += 1


def paired(d, hex0, asm, source):
    old_source = subprocess.check_output(['git', 'show', T03], cwd=ROOT)
    old = executable(d / 'asm0_a', invoke(hex0, old_source))
    assert old.stat().st_size == 682
    for program in (asm, old):
        for target, src in ((asm, (HERE / 'asm0.hex').read_bytes()), (old, old_source)):
            assert invoke(program, symbolic(src)) == target.read_bytes()
    assert invoke(old, source) == (d / 'walk').read_bytes()
    path = d / 'walk.asm'
    path.write_bytes(source)
    timings = {old: [], asm: []}
    with path.open('rb') as src, open('/dev/null', 'wb') as out:
        for round_id in range(101):
            for program in ((old, asm) if round_id % 2 else (asm, old)):
                src.seek(0)
                start = perf_counter_ns()
                subprocess.run([program], stdin=src, stdout=out, check=True)
                timings[program].append((perf_counter_ns() - start) / 1e6)
    for path, times in timings.items():
        print(f'{path.name} assemble_200k_ms={statistics.median(times):.6f} '
              f'p90_ms={sorted(times)[90]:.6f}')
    print(f'bytes_saved_vs_682={old.stat().st_size - asm.stat().st_size}')
    assert statistics.median(timings[asm]) < 5


if __name__ == '__main__':
    with TemporaryDirectory() as directory:
        d = Path(directory)
        hex0, asm = build(d)
        cases(asm, d)
        source = corpus()
        assert len(source) == 204800
        walk = executable(d / 'walk', invoke(asm, source))
        assert invoke(walk, b'') == b''
        print(f'corpus_bytes={len(source)} walk_elf_bytes={walk.stat().st_size}')
        if sys.argv[1:] == ['--bench']:
            paired(d, hex0, asm, source)
        elif sys.argv[1:]:
            raise SystemExit("usage: test.py [--bench]")
