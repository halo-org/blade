"""Build the buffered seed, run native checks, and time dense hex input."""

from contextlib import contextmanager
from pathlib import Path
import resource
import signal
from statistics import median
import struct
import subprocess
import sys
import tempfile
from time import perf_counter_ns


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "seed/hex0.hex"
BLOCK = 16384


@contextmanager
def workspace():
    with tempfile.TemporaryDirectory() as tmp:
        yield Path(tmp)


def bootstrap(source=SOURCE):
    lines = source.read_text("ascii").splitlines()
    return bytes.fromhex(" ".join(line.partition("#")[0] for line in lines))


def run(exe, data, status=0, error=b""):
    p = subprocess.run([exe], input=data, capture_output=True, timeout=5)
    if (p.returncode, p.stderr) != (status, error):
        raise AssertionError((exe, data[:80], p.returncode, p.stderr))
    return p.stdout


def write_exe(path, image):
    path.write_bytes(image)
    path.chmod(0o700)
    return path


def check_headers(image):
    # Keep code outside the standard headers even when minimizing the seed.
    base = 0x400000
    header = struct.unpack_from("<16sHHIQQQIHHHHHH", image)
    ident = b"ELF" + bytes(9)
    if header != (ident, 2, 62, 1, base + 120, 64, 0, 0, 64, 56, 1, 0, 0, 0):
        raise AssertionError(header)
    segment = struct.unpack_from("<IIQQQQQQ", image, 64)
    if segment != (1, 5, 0, base, base, len(image), len(image), 4096):
        raise AssertionError(segment)


def check_annotations(image):
    offset = 0
    labels = {}
    branches = []
    lines = SOURCE.read_text("ascii").splitlines()
    for line in lines:
        digits, _, note = line.partition("#")
        if not digits.strip():
            continue
        code = bytes.fromhex(digits)
        where, *words = note.split()
        if int(where, 16) != offset:
            raise AssertionError(line)
        if words[0].endswith(":"):
            labels[words.pop(0)[:-1]] = offset
        offset += len(code)
        if len(code) == 2 and (0x70 <= code[0] <= 0x7f or code[0] == 0xeb):
            branches.append((offset + int.from_bytes(code[1:], "little", signed=True), words[1]))
    for target, name in branches:
        if labels[name] != target:
            raise AssertionError((name, target, labels[name]))
    if offset != len(image) or len(image) > 380:
        raise AssertionError((offset, len(image)))
    print(f"binary_bytes={len(image)}")
    print(f"hex_source_lines={len(lines)}")


def check(exe, data, expected, status=0):
    output = run(exe, data, status)
    if output != expected:
        raise AssertionError((data[:40], expected[:40], output[:40]))


def build_hex0(directory):
    image = bootstrap()
    exe = write_exe(directory / "hex0", image)
    check(exe, SOURCE.read_bytes(), image)
    return exe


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
        elif ch in b"#;":
            check(exe, b"f" + ch + b"deadz\n0", b"\xf0")
        elif ch in b" \t\r\n\v\f":
            check(exe, b"f" + ch + b"0", b"\xf0")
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
            if subprocess.check_output([exe], stdin=inp, timeout=5) != b"\xda\xbc\x01":
                raise AssertionError(pad)
    check(exe, b"A0" * BLOCK + b"Z", b"\xa0" * BLOCK, 1)
    check(exe, b"ff" * BLOCK + b"#" * BLOCK, b"\xff" * BLOCK)
    with open("/dev/null", "wb") as sink, open("/dev/full", "wb") as full:
        if subprocess.run([exe], stdin=sink, timeout=5).returncode != 1:
            raise AssertionError("ignored read error")
        if subprocess.run([exe], input=b"ff", stdout=full, timeout=5).returncode != 1:
            raise AssertionError("ignored write error")

    # The kernel clips the first write, then returns EFBIG on the retry.
    def clip_write():
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE, (129, 129))

    path = exe.with_suffix(".partial")
    data = bytes(range(256))
    with path.open("wb") as out:
        p = subprocess.run(
            [exe], input=data.hex().encode(), stdout=out, preexec_fn=clip_write, timeout=5
        )
    if p.returncode != 1 or path.read_bytes() != data[:129]:
        raise AssertionError("lost prefix or failed to retry short write")


def benchmark(exe, baseline=None):
    expected = bytes(range(256)) * 512
    source = exe.with_suffix(".input")
    output = exe.with_suffix(".output")
    source.write_bytes(expected.hex().encode("ascii"))
    # Alternate launch order to share short-term load and frequency changes.
    runs = {exe: []}
    if baseline:
        image = bootstrap(baseline)
        check_headers(image)
        previous = write_exe(exe.with_name("baseline"), image)
        check(previous, baseline.read_bytes(), image)
        runs[previous] = []
        print(f"baseline_bytes={len(image)}")
    for trial in range(51):
        for program in (runs if trial % 2 == 0 else reversed(runs)):
            with source.open("rb") as inp, output.open("wb") as out:
                start = perf_counter_ns()
                subprocess.run([program], stdin=inp, stdout=out, check=True)
                runs[program].append(perf_counter_ns() - start)
            if output.read_bytes() != expected:
                raise AssertionError("bad conversion of 256 KiB dense hex")
    for program, times in runs.items():
        rate = source.stat().st_size / 1024 * 1e9 / median(times)
        prefix = "" if program == exe else "baseline_"
        print(f"{prefix}throughput_kb_s={rate:.3f} (input KiB/s, median of {len(times)})")


if __name__ == "__main__":
    if sys.argv[1:] == ["--bootstrap"]:
        sys.stdout.buffer.write(bootstrap())
    elif sys.argv[1:] and not (len(sys.argv) == 3 and sys.argv[1] == "--compare"):
        sys.exit("usage: python3 test/test_hex0.py [--bootstrap | --compare previous.hex]")
    else:
        with workspace() as tmp:
            exe = write_exe(tmp / "hex0", bootstrap())
            check_headers(exe.read_bytes())
            check_annotations(exe.read_bytes())
            verify(exe)
            benchmark(exe, Path(sys.argv[2]) if sys.argv[1:] else None)
