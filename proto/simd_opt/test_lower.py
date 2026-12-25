import unittest
from unittest.mock import patch

import lower
from lower import Kernel, Slice, Vector


class ProofTests(unittest.TestCase):
    def test_ownership(self):
        dst = Slice('storage', 'rdi', True)
        src = Slice('storage', 'rsi')
        lower.authorize([src, src])
        with self.assertRaisesRegex(ValueError, 'aliasing'):
            Kernel('copy', 32, [dst, src], 'rdx')
        with self.assertRaisesRegex(ValueError, 'aliasing'):
            Kernel('copy', 16, [dst, dst], 'rdx')

    def test_slice(self):
        k = Kernel('dot', 32, [Slice('x', 'rdi')], 'rdx', 4)
        for n in (0, -1, 2**30):
            with self.assertRaisesRegex(ValueError, 'induction'):
                k.begin(n)
        k.begin(32)
        k.mem('x', 96, 32)
        for off in (97, -1):
            with self.assertRaisesRegex(ValueError, 'range'):
                k.mem('x', off, 32)
        with self.assertRaisesRegex(ValueError, 'shared'):
            k.mem('x', 96, 32, True)

    def test_shape(self):
        with self.assertRaisesRegex(ValueError, 'vector width'):
            Vector('u8', (0,) * 64)
        a = Vector('u32', (0,) * 4)
        for b in [Vector('f32', (0,) * 4), Vector('u32', (0,) * 8)]:
            with self.assertRaisesRegex(ValueError, 'lane mismatch'):
                a.binary(b, int.__add__)
        self.assertEqual(Vector('u32', tuple(range(8))).shuffle32(0x39).lanes,
                         (1, 2, 3, 0, 5, 6, 7, 4))

    def test_lane_mutations(self):
        # These mutations pass shape checking but must fail the term proofs.
        with patch.object(lower, 'shuffle', lambda lanes, control: lanes):
            for width in (16, 32):
                with self.assertRaisesRegex(ValueError, 'dot reduction'):
                    lower.dot_kernel(width)
                with self.assertRaisesRegex(ValueError, 'block lane'):
                    lower.ChaCha('chacha20', width, [Slice('s', 'rdi', True)], 'rsi', 64).generate()
        with patch.object(lower, 'byte_mask', lambda n: list(range(16))):
            with self.assertRaisesRegex(ValueError, 'shuffle rotation'):
                lower.generate()
        with patch.object(Kernel, 'broadcast', lambda k: [-1] * k.width):
            for op in ('scan', 'fill'):
                with self.assertRaisesRegex(ValueError, 'coverage|lane order'):
                    lower.byte_kernel(op, 32)

    def test_instruction_selection(self):
        text = lower.generate()
        self.assertEqual(text.count('.globl '), 10)
        self.assertNotIn('call ', text)
        for mnemonic in ('pcmpeqb', 'pmovmskb', 'vpcmpeqb', 'vpmovmskb',
                         'vfmadd231ps', 'mulps', 'vpshufb', 'paddd', 'vpaddd'):
            self.assertIn('    ' + mnemonic + ' ', text)


if __name__ == '__main__':
    unittest.main()
