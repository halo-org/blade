"""Build the buffered seed, run native checks, and time dense hex input."""

from pathlib import Path
import re
import resource
from select import select
import signal
from statistics import median
from subprocess import PIPE, Popen
import sys
from time import perf_counter_ns

from native_cli import ROOT, checked, elf, read_exe, workspace

SOURCE = ROOT / "bootstrap/hex/hex0.hex"
BLOCK = 16384


def bootstrap(source=SOURCE):
    lines = source.read_text("ascii").splitlines()
    return bytes.fromhex(" ".join(line.partition("#")[0] for line in lines))


def run(exe, data, status=0, error=b""):
    return checked(exe, data=data, status=status, error=error, timeout=5).stdout


def write_exe(path, image):
    path.write_bytes(image)
    path.chmod(0o700)
    return path


def annotations(lines):
    """Decode offsets and labels, retaining the end PC for relative targets."""
    image, labels, entries = bytearray(), {}, []
    for line in lines:
        digits, _, note = line.partition('#')
        if not digits.strip():
            continue
        offset, *words = note.split()
        assert int(offset, 16) == len(image), line
        if words[0].endswith(':'):
            name = words.pop(0)[:-1]
            assert name not in labels, line
            labels[name] = len(image)
        op = bytes.fromhex(digits)
        image.extend(op)
        entries.append((op, words, len(image)))
    return bytes(image), labels, entries


def check_annotations(image):
    lines = SOURCE.read_text('ascii').splitlines()
    decoded, labels, entries = annotations(lines)
    assert decoded == image and len(image) <= 380
    for op, words, pc in entries:
        if len(op) == 2 and (0x70 <= op[0] <= 0x7f or op[0] == 0xeb):
            assert labels[words[1]] == pc + int.from_bytes(op[1:], 'little', signed=True), words
    print(f"binary_bytes={len(image)}")
    print(f"hex_source_lines={len(lines)}")


def io_errors(exe, data):
    with open('/dev/null', 'wb') as sink, open('/dev/full', 'wb') as full:
        checked(exe, stdin=sink, status=1, timeout=5)
        checked(exe, data=data, stdout=full, status=1, timeout=5)


def check(exe, data, expected, status=0):
    output = run(exe, data, status)
    assert output == expected, (data[:40], expected[:40], output[:40])


def build_hex0(directory):
    image = bootstrap()
    exe = write_exe(directory / "hex0", image)
    check(exe, SOURCE.read_bytes(), image)
    return exe


def decode_prefix(data):
    """Whole-input oracle: ignore comments before pairing the nibbles."""
    clean = re.sub(rb'[#;][^\r\n]*', b'', data).translate(None, b' \t\r\n\v\f')
    digits = re.match(rb'[0-9a-fA-F]*', clean)[0]
    paired = len(digits) // 2 * 2
    return bytes.fromhex(digits[:paired].decode('ascii')), int(paired != len(clean))


def stream_boundaries(exe):
    # Run identical input through a pipe and a file. Only the latter pins
    # the split precisely to the seed's 16 KiB read boundary.
    path = exe.with_suffix('.stream')
    cases = 0

    def compare(data):
        nonlocal cases
        expected, status = decode_prefix(data)
        check(exe, data, expected, status)
        path.write_bytes(data)
        with path.open('rb') as inp:
            got = checked(exe, stdin=inp, status=status).stdout
        assert got == expected, (cases, len(expected), len(got))
        cases += 1

    # Every byte value with whitespace or comments between its nibbles.
    for separator in (b' ', b'\t\r\n', b'\v\f', b'#A0\xff;Z\r', b';#\x00ab\n'):
        stream = b''.join(f'{n >> 4:X}'.encode() + separator + f'{n & 15:x}'.encode()
                          for n in range(256))
        assert decode_prefix(stream) == (bytes(range(256)), 0)
        compare(stream)
    dense = b'aF' * BLOCK
    for marker in (b'#', b';'):
        for end in (b'\r', b'\n', b'\r\n'):
            for shift in range(-2, 3):
                # A pending nibble spans a whole block of ignored bytes.
                prefix = dense[:BLOCK-2] + b'B'
                junk = (b'\xff#;?ab\x00' * BLOCK)[:BLOCK + shift]
                data = prefix + marker + junk + end + b'4'
                compare(data)
                compare(data + b'0!ff')
                compare(data + b'a' + marker + b'0')
    # No invalid input may lose a previously decoded byte, or decode
    # any trailing digits after the first bad character.
    for cut in (BLOCK, 2*BLOCK, 3*BLOCK):
        for shift in (-2, -1, 0, 1, 2):
            prefix = (dense * 2)[:cut + shift]
            for bad in (b'!', b'\x00', b'\x80', b'\xff'):
                compare(prefix + bad + b'0000')
            compare(prefix)
    # Hold the lexical state fixed just before a file read, then exercise
    # every possible first byte of the next block in each of three states.
    # After the comment, CR and LF must restart pairing independently.
    for byte in range(256):
        tail = bytes([byte]) + b'F0;9\r4A\n1D'
        compare(dense[:BLOCK] + tail)
        compare(b' ' + dense[:BLOCK - 1] + tail)
        compare(b'B#' + b'f' * (BLOCK - 2) + tail)
    # Also cross an output block with the two digits of a single byte in
    # different reads. Check success, a dangling high nibble and bad text.
    for count in (BLOCK - 1, BLOCK, BLOCK + 1, 2 * BLOCK - 1, 2 * BLOCK):
        for marker in (b'#', b';'):
            prefix = b'A5' * count + b'C' + marker
            padding = b'0' * ((-len(prefix) - 1) % BLOCK)
            for tail in (b'\r7', b'\n', b'\n7\x00AF'):
                compare(prefix + padding + tail)
    assert cases == 968
    # The last byte before a read can change which bytes from the next
    # block are significant. Test all 256 values with and without a
    # pending nibble, both in ordinary text and inside a comment.
    prefixes = (b' ', b'9', b'#', b'D;')
    for prefix in prefixes:
        pad = b' ' * (BLOCK - 1 - len(prefix)) + prefix
        for value in range(256):
            compare(pad + bytes([value]) + b'1;ignored\rF2#ignored\nC4')
    # Exercise ordered transitions including two terminators, a second
    # comment opener, or an error immediately after a comment ends.
    alphabet = b'09aF#; \t\r\n\v\f!\x00\x80\xff'
    for phase in (b'e3', b'e3A'):
        for first in alphabet:
            for second in alphabet:
                compare(phase + bytes([first, second]) + b'B7\nCd;0\r5e')
    assert cases == 2504
    # Put each ordered pair of lexical classes across a file read, with
    # a complete or partial byte carried into a comment or ordinary text.
    # The suffix distinguishes a reset from a continued comment.
    for state in (b'e3', b'e3A', b'e3#', b'e3A;'):
        pad = b' ' * (BLOCK - 1 - len(state)) + state
        for first in alphabet:
            for second in alphabet:
                compare(pad + bytes([first, second]) + b'7#x\rA6;0\n4c')
    assert cases == 3528
    # EOF immediately after each possible byte. Unlike the paired cases
    # above, there is no suffix to finish a nibble or terminate a comment.
    # An entire intervening read must preserve both kinds of state even
    # when it produces zero output.
    for state in (b'', b'C', b';', b'C#'):
        first = (b'e3' * (BLOCK // 2 - 1)) + state.rjust(2)
        ignored = b'09;#\xff\x00\v\f' if state.endswith((b'#', b';')) else b' \t\v\f'
        prefix = first + ignored * (BLOCK // len(ignored))
        assert len(prefix) == 2 * BLOCK
        for last in range(256):
            compare(prefix + bytes([last]))
    assert cases == 4552
    print(f'hex_stream_pairs={cases}')


def stopped_reads(exe):
    # A bad byte must flush the valid prefix and stop, not read another
    # block. Use regular files so both inherited offsets are observable.
    # Start inside the files to distinguish read boundaries from pages.
    source, dest = exe.with_suffix('.in'), exe.with_suffix('.out')
    cases = 0
    for start in (1, 127, 4095):
        for offset in (BLOCK - 1, BLOCK, BLOCK + 1, 2 * BLOCK - 1, 2 * BLOCK, 2 * BLOCK + 1):
            for suffix in (b'', b'a', b'B;ignored\r3', b'#\xff\0!\nE'):
                digits = b'5c' * ((offset - len(suffix)) // 2)
                prefix = (digits + suffix).rjust(offset)
                want, _ = decode_prefix(prefix)
                source.write_bytes(b'!' * start + prefix + b'!' + b'00' * BLOCK)
                guard = b'\xaa' * (start + BLOCK + 17)
                dest.write_bytes(guard)
                with source.open('rb') as inp, dest.open('r+b') as out:
                    inp.seek(start)
                    out.seek(start)
                    checked(exe, stdin=inp, stdout=out, status=1)
                    assert inp.tell() == start + (offset // BLOCK + 1) * BLOCK
                    assert out.tell() == start + len(want)
                assert dest.read_bytes() == guard[:start] + want + guard[start + len(want):]
                cases += 1
    assert cases == 72
    print(f'hex_stopped_reads={cases}')


def interactive_stream(exe):
    # Unlike subprocess.run with one input buffer, a round trip forces
    # the seed to flush on a short read before it can see the next byte.
    # Each chunk ends inside a comment with a pending high nibble.
    endings = [(b'\rD', b'\x0d', 0), (b'', b'', 1),
               (b'\nD2#tail', b'\x0d', 1), (b'\nDFf!00', b'\x0d\xff', 1)]
    ignored = b'\xff\0#;!' * 512
    for tail, output, status in endings:
        with Popen([exe], stdin=PIPE, stdout=PIPE, stderr=PIPE, bufsize=0) as proc:
            def exchange(data, expected):
                assert proc.stdin.write(data) == len(data)
                assert select([proc.stdout], [], [], 5)[0], 'no output before next read'
                assert proc.stdout.read(1) == expected

            try:
                exchange(b'a50#', b'\xa5')
                for byte in range(256):
                    junk = ignored[:(1 << (byte % 12)) - 1]
                    end = (b'\n', b'\r', b'\r\n')[byte % 3]
                    digits = f'{byte & 15:x}{((byte + 1) & 255) >> 4:X}'.encode()
                    marker = b';' if byte % 2 else b'#'
                    exchange(junk + end + digits + marker, bytes([byte]))
                assert proc.communicate(tail, timeout=5) == (output, b'')
                assert proc.returncode == status
            finally:
                proc.kill()
    print(f'hex_stream_roundtrips={len(endings) * 257}')


def flush_frontiers(exe):
    # Give the decoder no more input until this entire decoded run is
    # available. Each atomic pipe write closes one comment and ends with
    # another, leaving the high nibble of the next output byte pending.
    sizes = [n + delta for n in (8, 16, 64, 128, 256, 512, 1024) for delta in (-1, 0, 1)]
    sizes.extend((2047, 1, 2046))
    data = bytes(range(256)) * (1 + sum(sizes) // 256)
    for tail, status in ((b'', 1), (b'\r!', 1), (b'\n', 0)):
        with Popen([exe], stdin=PIPE, stdout=PIPE, stderr=PIPE, bufsize=0) as proc:
            try:
                pos = 0
                for i, size in enumerate(sizes):
                    end = pos + size
                    digits = data[pos:end+1].hex().encode()
                    start = (b'\r', b'\n', b'\r\n')[i % 3]
                    chunk = (start + digits[1:-1] if i else digits[:-1]) + b'#'
                    assert len(chunk) <= 4096
                    assert proc.stdin.write(chunk) == len(chunk)
                    while pos < end:
                        assert select([proc.stdout], [], [], 5)[0], (i, pos)
                        got = proc.stdout.read(end - pos)
                        assert got and got == data[pos:pos+len(got)], (i, pos)
                        pos += len(got)
                last = data[pos:pos+1] if not status else b''
                rest = tail + last.hex()[1:].encode()
                assert proc.communicate(rest, timeout=5) == (last, b'')
                assert proc.returncode == status
            finally:
                proc.kill()
    print(f'hex_flush_runs={3 * len(sizes)}')


def verify(exe):
    check(exe, SOURCE.read_bytes(), exe.read_bytes())
    print("self_host_exact_match=1")
    check(exe, b"", b"")
    check(exe, b"?", b"", 1)
    check(exe, b"f?", b"", 1)
    check(exe, b"0f#ignored\n 0", b"\x0f", 1)
    check(exe, b"# dead\n;beef", b"")
    check(exe, b"00abF# no last digit", b"\x00\xab", 1)
    check(exe, b"1 ;\xff\x00\r\n2#Z\r3\v\f4", b"\x12\x34")
    for value in range(256):
        ch = bytes([value])
        if ch in b"0123456789abcdefABCDEF":
            check(exe, ch + ch, bytes([17 * int(ch, 16)]))
        elif ch in b"#; \t\r\n\v\f":
            tail = b"deadz\n0" if ch in b"#;" else b"0"
            check(exe, b"f" + ch + tail, b"\xf0")
        else:
            check(exe, b"12" + ch + b"34", b"\x12", 1)
            check(exe, b"12a" + ch + b"4", b"\x12", 1)

    # Align each token in turn with a full read, including the comment end.
    pattern = b"d#" + b"x" * (2 * BLOCK) + b"\ra ;99\nB\tC01"
    for pad in range(-12, 3):
        data = b" " * (BLOCK + pad) + pattern
        path = exe.with_suffix(".boundary")
        path.write_bytes(data)
        with path.open("rb") as inp:
            assert checked(exe, stdin=inp, timeout=5).stdout == b"\xda\xbc\x01", pad
    check(exe, b"A0" * BLOCK + b"Z", b"\xa0" * BLOCK, 1)
    check(exe, b"ff" * BLOCK + b"#" * BLOCK, b"\xff" * BLOCK)
    stream_boundaries(exe)
    stopped_reads(exe)
    interactive_stream(exe)
    flush_frontiers(exe)
    io_errors(exe, b'ff')

    # At a partial write the kernel clips the output and the retry fails.
    def clip_write():
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE, (limit, limit))

    path = exe.with_suffix(".partial")
    # Include the original 256-byte sample and cuts on either side of
    # 8192 decoded bytes, the most a single 16 KiB read can produce.
    for count in (256, BLOCK + 1):
        data = (bytes(range(256)) * (count // 256 + 1))[:count]
        for limit in (0, 1, 129, BLOCK // 2 - 1, BLOCK // 2, BLOCK // 2 + 1, count - 1, count):
            if limit > count:
                continue
            with path.open('wb') as out:
                checked(exe, data=data.hex().encode(), stdout=out, preexec_fn=clip_write,
                        timeout=5, status=int(limit < count))
            assert path.read_bytes() == data[:limit], (count, limit)

    # Start inside an existing file. A short write may change exactly the
    # allowed prefix, never the bytes before it or beyond the clipped end.
    # Carry the middle byte across two reads in a comment.
    count = BLOCK + 1
    data = bytes(range(256)) * (BLOCK // 256) + b'\x97'
    digits = data.hex().encode()
    text = digits[:BLOCK-1] + b';' + b'Z' * (BLOCK - 1) + b'\r' + digits[BLOCK-1:]
    cases = 0
    for origin in (1, 127, 4095):
        sentinel = b'\xcc' * (origin + count + 17)
        for allowed in (0, 1, BLOCK // 2 - 1, BLOCK // 2, BLOCK // 2 + 1, BLOCK, count):
            limit = origin + allowed
            path.write_bytes(sentinel)
            with path.open('r+b') as out:
                out.seek(origin)
                checked(exe, data=text, stdout=out, preexec_fn=clip_write,
                        timeout=5, status=int(allowed < count))
                assert out.tell() == limit
            assert path.read_bytes() == sentinel[:origin] + data[:allowed] + sentinel[limit:]
            cases += 1
    print(f'hex_clipped_overwrites={cases}')


def benchmark(exe, baseline=None):
    expected = bytes(range(256)) * 512
    source = exe.with_suffix(".input")
    output = exe.with_suffix(".output")
    source.write_bytes(expected.hex().encode("ascii"))
    # Alternate launch order to share short-term load and frequency changes.
    runs = {exe: []}
    if baseline:
        image = bootstrap(baseline)
        assert image == elf(image[120:])
        previous = write_exe(exe.with_name("baseline"), image)
        check(previous, baseline.read_bytes(), image)
        runs[previous] = []
        print(f"baseline_bytes={len(image)}")
    for trial in range(51):
        for program in (runs if trial % 2 == 0 else reversed(runs)):
            with source.open("rb") as inp, output.open("wb") as out:
                start = perf_counter_ns()
                checked(program, stdin=inp, stdout=out, timeout=5)
                runs[program].append(perf_counter_ns() - start)
            assert output.read_bytes() == expected, 'bad conversion of 256 KiB dense hex'
    for program, times in runs.items():
        rate = source.stat().st_size / 1024 * 1e9 / median(times)
        prefix = "" if program == exe else "baseline_"
        print(f"{prefix}throughput_kb_s={rate:.3f} (input KiB/s, median of {len(times)})")


if __name__ == "__main__":
    if sys.argv[1:] == ["--bootstrap"]:
        sys.stdout.buffer.write(bootstrap())
    elif sys.argv[1:] and not (len(sys.argv) == 3 and sys.argv[1] == "--compare"):
        sys.exit(f"usage: python3 {sys.argv[0]} [--bootstrap | --compare previous.hex]")
    else:
        with workspace() as tmp:
            exe = write_exe(tmp / "hex0", bootstrap())
            check_annotations(read_exe(exe))
            verify(exe)
            benchmark(exe, Path(sys.argv[2]) if sys.argv[1:] else None)
