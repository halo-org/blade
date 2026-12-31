"""Cross-check the native raw codecs against the system zlib."""

import json
from pathlib import Path
import statistics
import subprocess
import sys
import zlib


ENCODERS = ("deflate-stored", "deflate-fixed", "deflate", "deflate-fast")
DECODERS = ("inflate-reference", "inflate", "inflate-fast")
MIB = 1024 * 1024


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def run(binary, mode, data, status=0):
    child = subprocess.run([binary, mode], input=data, stdout=subprocess.PIPE, timeout=30)
    require(child.returncode == status and (not status or not child.stdout),
            f"{mode} on {len(data)} bytes ({data[:12].hex()}...) returned "
            f"{child.returncode} and {len(child.stdout)} bytes, expected status {status}")
    return child.stdout


def decode_all(binary, coded, expected):
    for decoder in DECODERS:
        require(run(binary, decoder, coded) == expected,
                f"{decoder} decoded {len(coded)} bytes incorrectly")


def round_trip(binary, raw):
    sizes = {}
    for encoder in ENCODERS:
        coded = run(binary, encoder, raw)
        obj = zlib.decompressobj(-15)
        require(obj.decompress(coded) == raw and obj.eof and not obj.unused_data,
                f"libz rejected or misdecoded {encoder} output on {len(raw)} bytes")
        decode_all(binary, coded, raw)
        sizes[encoder] = len(coded)
    limit = len(raw) + 5 * max(1, (len(raw) + 65534) // 65535)
    require(sizes["deflate-stored"] == limit, "incorrect stored block splitting")
    require(max(sizes["deflate"], sizes["deflate-fast"]) <= limit, "encoded limit exceeded")
    return sizes["deflate-fast"]


def bits(value, width):
    return [(value >> i) & 1 for i in range(width)]


def pack(stream):
    return sum(b << i for i, b in enumerate(stream)).to_bytes((len(stream) + 7) // 8, "little")


def malformed():
    # Fixed Huffman codes run most significant bit first, unlike integer fields.
    fixed = bits(3, 3)
    for symbol in (286, 287):
        yield pack(fixed + bits(symbol - 88, 8)[::-1])
    length_three = bits(1, 7)[::-1]
    yield pack(fixed + length_three + bits(0, 5) + bits(0, 7))
    for distance in (30, 31):
        yield pack(fixed + bits(48, 8)[::-1] + length_three + bits(distance, 5)[::-1])

    # The first four code lengths describe symbols 16, 17, 18 and 0.
    dynamic = bits(5, 3) + bits(0, 14)
    yield pack(bits(5, 3) + bits(31, 5) + bits(0, 24))
    yield pack(dynamic + bits(0, 12))
    yield pack(dynamic + bits(1, 3) * 4)
    yield pack(dynamic + bits(2, 3) * 2 + bits(0, 6))
    # Repeat a previous width when there is none.
    yield pack(dynamic + bits(1, 3) + bits(0, 6) + bits(1, 3) + [1, 0, 0])
    zeros = dynamic + bits(0, 6) + bits(1, 3) * 2
    # Two repeats overflow the 258 slots, or fill them with no end code.
    for count in (138, 120):
        yield pack(zeros + [1] + bits(127, 7) + [1] + bits(count - 11, 7))

    yield b""
    yield bytes.fromhex("07")
    yield bytes.fromhex("010100feff")
    yield bytes.fromhex("010000feff")
    good = bytes.fromhex("05c081080000000020b6fda50e0002")
    for size in range(1, len(good)):
        yield good[:size]


def edge_cases(binary):
    for coded in malformed():
        try:
            zlib.decompress(coded, -15)
        except zlib.error:
            pass
        else:
            raise SystemExit(f"bad negative fixture: {coded.hex()}")
        for decoder in DECODERS:
            run(binary, decoder, coded, 3)
    for decoder in DECODERS:
        # The showcase accepts one whole stream, not a valid prefix with a trailer.
        run(binary, decoder, bytes.fromhex("030000"), 3)
    for encoder in ENCODERS:
        run(binary, encoder, bytes(MIB + 1), 2)
    for n in (0, 1, 2, 3, 10, 11, 257, 258, 259, 65535, 65536, 131070):
        round_trip(binary, b"x" * n)
    round_trip(binary, bytes(range(256)) * 8)
    raw = (bytes(range(251)) + b"abracadabra" * 32) * 101
    for strategy in (zlib.Z_DEFAULT_STRATEGY, zlib.Z_FIXED, zlib.Z_HUFFMAN_ONLY, zlib.Z_RLE):
        obj = zlib.compressobj(6, zlib.DEFLATED, -15, 8, strategy)
        coded = obj.compress(raw[:32000]) + obj.flush(zlib.Z_SYNC_FLUSH)
        coded += obj.compress(raw[32000:]) + obj.flush()
        decode_all(binary, coded, raw)


def rate(binary, mode, data):
    samples = [int(t) for t in run(binary, mode, data).splitlines()]
    require(len(samples) == 5 and min(samples) > 0, f"invalid {mode} samples")
    return MIB * 1000 / statistics.median(samples)


def check_costs(path):
    costs = [line for line in path.read_text().splitlines() if line.startswith(
        ("(cost RawSpec.", "(cost SimpleCodec.", "(cost FastCodec.", "(cost RawApp.self-test "))]
    require(costs and all("(heap (bound 0) (charged 0) (inferred 0)" in row for row in costs),
            "expected a checked zero heap budget in every codec function and self-test")
    for row in costs:
        name = row.split()[1]
        if name.split(".")[1] in ("deflate-fast", "inflate-fast", "inflate-reference"):
            peak = row.split("(peak ")[1].split(")")[0]
            print(f"{name}: verified peak {peak} B, heap 0 B")


def main(tmp):
    binary = tmp / "raw"
    check_costs(tmp / "cost")
    edge_cases(binary)
    ref = json.loads((tmp / "reference.json").read_text())
    expected = {(kind, n) for kind in ("text", "json", "binary")
                for n in (65536, 262144, MIB)}
    require({(r["corpus"], r["bytes"]) for r in ref["rows"]} == expected, "missing libz corpus")
    print(f"Raw DEFLATE vs libz {ref['version']} level {ref['level']}; median MB/s, 5 x 1 MiB")
    print("                            coded B          deflate MB/s        inflate MB/s")
    print("corpus     raw B      Blade     libz       Blade     libz       Blade     libz")
    for row in ref["rows"]:
        kind, size = row["corpus"], row["bytes"]
        raw = (tmp / f"{kind}-{size}.raw").read_bytes()
        coded = (tmp / f"{kind}-{size}.deflate").read_bytes()
        require(len(raw) == size and len(coded) == row["compressed_bytes"] and
                f"{zlib.crc32(raw):08x}" == row["crc32"], "mismatched reference files")
        decode_all(binary, coded, raw)
        packed = round_trip(binary, raw)
        enc = rate(binary, "bench-deflate", raw)
        dec = rate(binary, "bench-inflate", coded)
        print(f"{kind:6} {size:9}   {packed:8} {len(coded):8}   "
              f"{enc:9.2f} {row['deflate_MB_s']:8.2f}   {dec:9.2f} {row['inflate_MB_s']:8.2f}")
    print("All nine corpora passed in both directions.")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
