"""Bootstrap, verify and time the unbuffered hex seed on Linux x86-64."""

from pathlib import Path
from statistics import median
import string
import subprocess
import sys
import tempfile
from time import perf_counter_ns


HERE = Path(__file__).resolve().parent
SOURCE = HERE.parent / "seed/hex0_a/hex0.hex"


def bootstrap(exe):
    source = SOURCE.read_bytes()
    image = subprocess.check_output(
        [sys.executable, HERE / "hex0_a_bootstrap.py"], input=source
    )
    # Every encoded line starts its comment with its actual file offset.
    offset = 0
    for line in source.splitlines():
        data, _, note = line.partition(b"#")
        if data.strip():
            if int(note.split()[0], 16) != offset:
                raise AssertionError(line)
            offset += len(bytes.fromhex(data.decode("ascii")))
    if offset != len(image) or len(image) > 250:
        raise AssertionError(f"size: {offset} annotated, {len(image)} actual")

    exe.write_bytes(image)
    exe.chmod(0o700)
    check(exe, source, image)
    print(f"binary_bytes={len(image)}")
    print(f"hex_source_lines={len(source.splitlines())}")
    print("self_host_exact_match=1")


def check(exe, source, expected, status=0):
    p = subprocess.run([exe], input=source, capture_output=True, timeout=10)
    if (p.returncode, p.stdout, p.stderr) != (status, expected, b""):
        raise AssertionError((source[:80], status, expected[:80], p))


def verify(exe):
    check(exe, b"", b"")
    check(exe, b"#ff\n;00", b"")
    check(exe, b"a #000\r;ff\r\n F0;\t\v\f\x00\xffaA\n1", b"\xaf\x01")
    check(exe, b"00ffA#B", b"\x00\xff", 1)
    check(exe, b"01z23", b"\x01", 1)
    for byte in range(256):
        token = bytes([byte])
        if token in string.hexdigits.encode():
            check(exe, b"a" + token, bytes([0xa0 + int(token, 16)]))
        elif token in b"#;":
            check(exe, b"a" + token + b"00zz\rF", b"\xaf")
        elif token in b" \t\r\n\v\f":
            check(exe, b"a" + token + b"F", b"\xaf")
        else:
            check(exe, b"a" + token + b"F", b"", 1)

    # Pass a write-only stdin and then a read-only stdout to force EBADF.
    with open("/dev/null", "wb") as sink, open("/dev/null", "rb") as src:
        if subprocess.run([exe], stdin=sink, timeout=5).returncode != 1:
            raise AssertionError("read error ignored")
        if subprocess.run([exe], input=b"00", stdout=src, timeout=5).returncode != 1:
            raise AssertionError("write error ignored")


def benchmark(exe):
    expected = bytes(range(256)) * 128
    source = exe.with_suffix(".input")
    output = exe.with_suffix(".output")
    source.write_bytes(expected.hex().encode("ascii"))
    times = []
    for _ in range(7):
        with source.open("rb") as inp, output.open("wb") as out:
            start = perf_counter_ns()
            subprocess.run([exe], stdin=inp, stdout=out, check=True)
            times.append(perf_counter_ns() - start)
        if output.read_bytes() != expected:
            raise AssertionError("bad conversion of 64 KiB dense hex")
    kib_s = source.stat().st_size / 1024 * 1e9 / median(times)
    print(f"throughput_kb_s={kib_s:.3f} (input KiB/s, median of 7)")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "hex0"
        bootstrap(exe)
        verify(exe)
        benchmark(exe)
