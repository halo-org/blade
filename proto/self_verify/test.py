#!/usr/bin/env python3
"""Verify the finite slice, mutate certificates, and run the actual ELF."""

import random
import statistics
import struct
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

import kernel
import producer
from manifest import manifest
from theorem import check


def flip(blob, offset, mask):
    return blob[:offset]+bytes([blob[offset] ^ mask])+blob[offset+1:]


class Verify(unittest.TestCase):
    sample = producer.compile_ast(producer.SAMPLE)

    def test_kernel_transition_invariant(self):
        # Independently enumerate every admissible intermediate state, not
        # just the few reached by the compiler's canonical three-step proof.
        rules = kernel.verify(self.sample[5])
        truths = kernel.partitions()
        self.assertEqual(len(truths), 5)
        for truth in truths:
            for state in range(512):
                if state & ~truth:
                    continue
                for facts in (0, kernel.SM, kernel.MX, kernel.SM | kernel.MX):
                    if facts & ~truth:
                        continue
                    for ext, prior, add in rules:
                        if facts & ext == ext and state & prior == prior:
                            self.assertEqual((state | add) & ~truth, 0)

    def test_bad_kernel_or_derivation(self):
        program, proof = self.sample[-2:]
        for facts in (0, kernel.SM, kernel.MX):
            with self.assertRaises(ValueError):
                kernel.judge(program, proof, facts)
        # An unconditional S=X rule, or one assuming only S=M, is unsound
        # even if unused in this proof and the actual compilation is correct.
        for rule in ((0, 0, kernel.SX), (kernel.SM, 0, kernel.SX), (0, 0, 512)):
            with self.assertRaises(ValueError):
                kernel.verify(program + struct.pack('<HHH', *rule))
        for invalid in (b'', b'\xff', proof[::-1], proof[:-1], proof*100):
            with self.assertRaises(ValueError):
                check(*self.sample[:-1], invalid)

    def test_witness_binding(self):
        for i in range(5):
            for j in range(len(self.sample[i])):
                for bit in range(8):
                    parts = list(self.sample)
                    parts[i] = flip(parts[i], j, 1 << bit)
                    with self.assertRaises(ValueError, msg=(i, j, bit)):
                        check(*parts)
        for i, payload in enumerate(self.sample):
            parts = list(self.sample)
            parts[i] = bytearray(payload)
            with self.assertRaises(ValueError):
                check(*parts)
        # The unselected branch does not change the root. Still reject a
        # substituted AST because the certificate covers every source node.
        parts = list(producer.compile_ast(b'?<#\0#\1x#\2'))
        parts[0] = b'?<#\0#\1x#\3'
        with self.assertRaises(ValueError):
            check(*parts)

    def test_complete_native_trace(self):
        # An equivalent implementation is accepted: two loads of x at the
        # same cut, with updated ELF lengths. The certificate is not a rebuild.
        parts = list(producer.compile_ast(b'x'))
        image = bytearray(parts[2])
        image[126:126] = b'\x89\xd0'
        struct.pack_into('<QQ', image, 96, len(image), len(image))
        parts[2], parts[4] = bytes(image), b'\x05\x00'
        self.assertEqual(check(*parts).exits, bytes(range(256)))
        for replacement in (b'\x58\x50', b'\x0f\x05'):
            image[126:128] = replacement
            parts[2] = bytes(image)
            with self.assertRaises(ValueError):
                check(*parts)

    def test_malformed_and_types(self):
        for ast in (b'', b'xx', b'+x', b'#', b'?'*128, b'?xxx', b'<xx', b'+<xxx'):
            with self.assertRaises(ValueError):
                check(ast, *self.sample[1:])
        for code in (b'', b'\0', b'\0'*6, b'\xff\0\0', b'\x04\0\0', b'\x02\0\0'):
            with self.assertRaises(ValueError):
                check(self.sample[0], code, *self.sample[2:])

    def test_generated_trees(self):
        rng = random.Random(22)

        def generate(depth):
            if not depth or rng.randrange(4) == 0:
                if rng.randrange(2):
                    return b'x', lambda x: x
                k = rng.randrange(256)
                return bytes([35, k]), lambda x: k
            left, a = generate(depth-1)
            right, b = generate(depth-1)
            op = rng.choice([b'+', b'^', b'?'])
            if op == b'+':
                return op+left+right, lambda x: (a(x)+b(x)) % 256
            if op == b'^':
                return op+left+right, lambda x: a(x) ^ b(x)
            bound = rng.randrange(256)
            return b'?<x#'+bytes([bound])+left+right, lambda x: a(x) if x < bound else b(x)

        for _ in range(80):
            ast, spec = generate(4)
            result = check(*producer.compile_ast(ast))
            self.assertEqual(result.exits, bytes(spec(x) for x in range(256)))

    def test_all_native_inputs(self):
        theorem = check(*self.sample)
        self.assertEqual(theorem.stack_bytes, 32)
        report = manifest(theorem)
        self.assertEqual(bytes.fromhex(report['ast_hex']), self.sample[0])
        self.assertEqual(bytes.fromhex(report['image_hex']), self.sample[2])
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'verified'
            exe.write_bytes(theorem.image)
            exe.chmod(0o500)
            for x, y in enumerate(theorem.exits):
                self.assertEqual(y, ((x+200) % 256) if x < 128 else x ^ 42)
                self.assertEqual(subprocess.run([exe]+['x']*x, timeout=2).returncode, y)

    def test_benchmark(self):
        times = []
        for _ in range(101):
            start = time.perf_counter_ns()
            result = check(*self.sample)
            times.append(time.perf_counter_ns()-start)
        report = manifest(result)
        print('prototype_tcb_loc', sum(report['trusted_physical_lines'].values()))
        print('verified_stages_count', len(report['checked']))
        print('end_to_end_check_ms', statistics.median(times)/1e6)
        print('trusted_axioms_count', len(report['axioms']))


if __name__ == '__main__':
    unittest.main()
