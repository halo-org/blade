"""Run: python3 proto/nonfunc_verify/test_verify.py"""

import unittest
from itertools import permutations, product

import crash
import ct
from ct import Program, PUBLIC, SECRET
from examples import AES_XTIME, CHACHA_QR, MEMCMP, SAFE, SHA_CH, negative_cases


def run(program, **args):
    """Functional oracle for the sample IR subset; not a timing measurement."""
    pc, mask = 0, 0xffffffff

    def value(x):
        return args[x] if isinstance(x, str) else x

    for _ in range(10000):
        op, dest, *xs = program.code[pc]
        pc += 1
        if op == "ret":
            return value(dest), args
        if op == "jmp":
            pc = dest
            continue
        if op == "br":
            if value(dest):
                pc = xs[0]
            continue
        a, *rest = map(value, xs)
        if op == "mov":
            result = a
        else:
            b = rest[0]
            match op:
                case "add": result = a + b
                case "sub": result = a - b
                case "and": result = a & b
                case "xor": result = a ^ b
                case "eq": result = int(a == b)
                case "shl": result = a << b
                case "shr": result = a >> b
                case "rol": result = (a << b) | (a >> (32 - b))
                case "load": result = a[b]
                case "cmov": result = b if a else rest[1]
                case _: raise AssertionError(op)
        args[dest] = result & mask
    raise AssertionError("sample exceeded step bound")


class Timing(unittest.TestCase):
    def test_samples(self):
        for program in SAFE:
            self.assertIs(ct.verify(program), SECRET)
        for n in range(4):
            inputs = list(map(bytes, product((0, 1, 255), repeat=n)))
            for left, right in product(inputs, repeat=2):
                want = next((a-b for a, b in zip(left, right) if a != b), 0)
                actual, _ = run(MEMCMP, n=n, left=left, right=right)
                self.assertEqual(actual, want & 0xffffffff)
        for x in range(256):
            want = (x << 1) ^ (0x11b if x >= 128 else 0)
            self.assertEqual(run(AES_XTIME, x=x)[0], want)
        for x, y, z in product((0, 0xffcc3344, 0xffffffff), repeat=3):
            self.assertEqual(run(SHA_CH, x=x, y=y, z=z)[0], (x & y) ^ (~x & z))
        # RFC 8439 section 2.1.1
        _, regs = run(CHACHA_QR, a=0x11111111, b=0x01020304, c=0x9b8d6f43, d=0x01234567)
        self.assertEqual([regs[k] for k in "abcd"],
                         [0xea2a92f4, 0xcb1cf8ce, 0x4581472e, 0x5881c4bb])

    def test_reject_each_forbidden_use(self):
        cases = list(negative_cases())
        self.assertEqual(len(cases), 6 * len(SAFE))
        for program, pc, reason in cases:
            with self.subTest(reason=reason, pc=pc):
                with self.assertRaises(ct.Leak) as error:
                    ct.verify(program)
                self.assertEqual((error.exception.pc, error.exception.reason), (pc, reason))

    def test_legacy_and_fixed_latency(self):
        for op in ("shl", "shr", "rol", "ror"):
            code = (("and", "n", "x", 31), (op, "v", 1, "n"), ("ret", "v"))
            program = Program({"x": SECRET}, {}, code)
            with self.assertRaisesRegex(ct.Leak, "shift count"):
                ct.verify(program)
            self.assertIs(ct.verify(program, fixed_latency_shifts=True), SECRET)
            self.assertIs(ct.verify(Program({"x": PUBLIC}, {}, code)), PUBLIC)

    def test_memory_and_control_joins(self):
        # Only one predecessor writes a secret; clearing another cell cannot
        # make the loaded value public. The branch itself is public.
        program = Program({"c": PUBLIC, "x": SECRET}, {"a": PUBLIC}, (
            ("br", "c", 2), ("store", "a", 0, "x"), ("store", "a", 1, 1),
            ("load", "v", "a", 0), ("br", "v", 6), ("ret", 0), ("ret", 1),
        ))
        with self.assertRaisesRegex(ct.Leak, "instruction 4: secret branch"):
            ct.verify(program)
        # First visit has public i. The back edge changes the answer.
        loop = Program({"x": SECRET, "c": PUBLIC}, {"a": PUBLIC}, (
            ("mov", "i", 0), ("load", "v", "a", "i"), ("and", "i", "x", 1),
            ("br", "c", 1), ("ret", "v"),
        ))
        with self.assertRaisesRegex(ct.Leak, "instruction 1: secret load index"):
            ct.verify(loop)

    def test_select_and_overwrite(self):
        code = (("cmov", "v", "s", 2, 3), ("ret", "v"))
        self.assertIs(ct.verify(Program({"s": SECRET}, {}, code)), SECRET)
        code = (code[0], ("mov", "v", 1), ("div", "v", 2, "v"), ("ret", "v"))
        self.assertIs(ct.verify(Program({"s": SECRET}, {}, code)), PUBLIC)

    def test_reject_invalid_ir(self):
        for code in [(("ret", "unknown"),), (("jmp", -1),), (("jmp", 0),),
                     (("br", 0, 2), ("mov", "v", 1), ("ret", "v")),
                     (("load", "v", "bad_region", 1), ("ret", "v")),
                     (("xor", "v", "s", "unset"), ("ret", "v")),
                     (("asm", "v", "s"), ("ret", "v"))]:
            with self.assertRaises(ValueError):
                ct.verify(Program({"s": SECRET}, {}, code))


class Crash(unittest.TestCase):
    def test_reordering_against_permutations(self):
        initial = (False, "a", "b")
        writes = ((1, "c"), (2, "d"), (1, "c"), (1, "e"), crash.MARK)
        for cut, images in crash.prefixes(initial, writes):
            brute = set()
            for size in range(cut + 1):
                for subset in permutations(writes[:cut], size):
                    image = list(initial)
                    for slot, data in subset:
                        image[slot] = data
                    brute.add(tuple(image))
            self.assertEqual(images, brute)
        flushed = list(crash.prefixes(initial, writes + (crash.SYNC,)))[-1]
        self.assertEqual(flushed[1], {(True, "e", "d")})

    def test_exhaustive_counts(self):
        for n in (1, 2, 4, 8):
            proof = crash.verify(n)
            # Two independent subset stages plus the clean final image.
            self.assertEqual(proof.distinct_images, 2**(n+1) + 1)
            self.assertEqual(proof.transaction_cuts, 4 * 2**n + 6)
            # At replay cut i, each of i rewritten sectors can be old, new
            # before recovery, or newly persisted (count by entry image).
            cuts = sum(3**i * 2**(n-i) for i in range(n + 1))
            self.assertEqual(proof.recovery_cuts, cuts + 5 * 2**n + 1)

    def test_every_wal_barrier_matters(self):
        for i, cmd in enumerate(crash.transaction((1, 2, 3))):
            if cmd == crash.SYNC:
                def broken(new):
                    tx = crash.transaction(new)
                    return tx[:i] + tx[i+1:]

                with self.subTest(missing=i), self.assertRaises(crash.Violation) as e:
                    crash.verify(3, commit=broken)
                self.assertEqual(e.exception.phase, "commit")

    def test_repeated_crash_closure(self):
        def broken(image):
            if image[0]:
                return crash.recover(image)
            # First recovery modifies stale redo only. A restart from that
            # new image incorrectly overwrites a home page.
            if image[-1] == image[1]:
                return ((1, image[2]), crash.SYNC)
            return ((len(image) - 1, image[1]), crash.SYNC)

        with self.assertRaises(crash.Violation) as e:
            crash.verify(2, replay=broken)
        self.assertEqual(e.exception.phase, "recovery")
        self.assertEqual(e.exception.start[-1], e.exception.start[1])

    def test_partial_recovery_rejected(self):
        for drop in (0, 3, 5):  # omit a page, install sync, or clear sync
            def broken(image):
                steps = crash.recover(image)
                return steps[:drop] + steps[drop+1:]

            with self.subTest(drop=drop), self.assertRaises(crash.Violation) as e:
                crash.verify(3, replay=broken)
            self.assertEqual(e.exception.phase, "recovery")


if __name__ == "__main__":
    unittest.main()
