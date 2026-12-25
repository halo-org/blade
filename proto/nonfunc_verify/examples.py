"""Typed IR programs. All memory regions are indexed by public byte offsets."""

from ct import Program, PUBLIC, SECRET

# Lexicographic byte comparison. Latch the first difference, keep reading.
MEMCMP = Program({"n": PUBLIC}, {"left": SECRET, "right": SECRET}, (
    ("mov", "i", 0),
    ("mov", "diff", 0),
    ("eq", "done", "i", "n"),
    ("br", "done", 11),
    ("load", "a", "left", "i"),
    ("load", "b", "right", "i"),
    ("sub", "delta", "a", "b"),
    ("eq", "first", "diff", 0),
    ("cmov", "diff", "first", "delta", "diff"),
    ("add", "i", "i", 1),
    ("jmp", 2),
    ("ret", "diff"),
))

# FIPS 197-upd1, section 4.2. XTIMES on one byte, using a full-word mask.
AES_XTIME = Program({"x": SECRET}, {}, (
    ("shr", "carry", "x", 7),
    ("sub", "mask", 0, "carry"),
    ("and", "adjust", "mask", 0x1b),
    ("shl", "twice", "x", 1),
    ("and", "byte", "twice", 0xff),
    ("xor", "result", "byte", "adjust"),
    ("ret", "result"),
))

# RFC 8439, section 2.1.
CHACHA_QR = Program(dict.fromkeys("abcd", SECRET), {}, (
    ("add", "a", "a", "b"), ("xor", "d", "d", "a"), ("rol", "d", "d", 16),
    ("add", "c", "c", "d"), ("xor", "b", "b", "c"), ("rol", "b", "b", 12),
    ("add", "a", "a", "b"), ("xor", "d", "d", "a"), ("rol", "d", "d", 8),
    ("add", "c", "c", "d"), ("xor", "b", "b", "c"), ("rol", "b", "b", 7),
    ("ret", "a"),
))

# FIPS 180-4, section 4.1.2. SHA-256 choose.
SHA_CH = Program(dict.fromkeys("xyz", SECRET), {}, (
    ("xor", "delta", "y", "z"),
    ("and", "masked", "delta", "x"),
    ("xor", "result", "z", "masked"),
    ("ret", "result"),
))

SAFE = (MEMCMP, AES_XTIME, CHACHA_QR, SHA_CH)


def negative_cases():
    # Replace the return with distinct timing-type errors. Keep shift counts,
    # divisors and indices in range (buf has 32 elements).
    for program in SAFE:
        word = program.code[-1][1]
        regions = {**program.regions, "buf": PUBLIC}
        prefix = program.code[:-1]
        bounded = ("and", "i", word, 31)
        nonzero = ("or", "d", word, 1)
        cases = (
            ("branch", (("br", word, len(prefix) + 2), ("ret", 0), ("ret", 1))),
            ("load index", (bounded, ("load", "v", "buf", "i"), ("ret", "v"))),
            ("store index", (bounded, ("store", "buf", "i", 1), ("ret", 0))),
            ("shift count", (bounded, ("shr", "v", 1, "i"), ("ret", "v"))),
            ("div", (("div", "v", word, 3), ("ret", "v"))),
            ("mod", (nonzero, ("mod", "v", 1, "d"), ("ret", "v"))),
        )
        for reason, suffix in cases:
            pc = len(prefix) + int(suffix[0] in (bounded, nonzero))
            yield Program(program.args, regions, prefix + suffix), pc, reason
