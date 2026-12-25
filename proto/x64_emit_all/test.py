"""Black-box checks on ELF bytes from the freestanding and sanitized encoders."""
import hashlib
import struct
import subprocess as sp
import tempfile
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent


class Native(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.dir = Path(tmp.name)
        for generator in ('generate', 'san'):
            path = cls.dir / generator
            path.mkdir()
            sp.run([ROOT / (generator+'.bin')], check=True, cwd=path, timeout=10)

    def binary(self, name, ops):
        path = self.dir / 'generate' / (name+'.elf')
        image = path.read_bytes()
        self.assertEqual(image, (self.dir / 'san' / path.name).read_bytes())
        self.assertEqual(image[:7], b'\x7fELF\x02\x01\x01')
        start, ph, sh = struct.unpack_from('<3Q', image, 24)
        count = 2 if name in ('echo', 'file') else 1
        self.assertEqual((ph, sh), (64, 0))
        self.assertEqual(struct.unpack_from('<3H', image, 52), (64, 56, count))
        end = 0
        for idx in range(count):
            p, flags, off, addr, phys, size, mem, align = struct.unpack_from('<II6Q', image, ph+idx*56)
            self.assertEqual((p, flags, align, phys), (1, 6 if idx else 5, 4096, addr))
            self.assertEqual(off, end)
            self.assertEqual(off % align, addr % align)
            self.assertGreaterEqual(mem, size)
            end += size
            if idx == 0:
                rx = size
                self.assertEqual(start, addr+64+count*56)
                self.assertEqual(size, mem)
            else:
                self.assertGreaterEqual(addr, 0x400000 + ((rx+4095) & ~4095))
                if name == 'file':
                    self.assertGreaterEqual(mem-size, 65536+128+2048)
        self.assertEqual(end, len(image))
        listing = sp.check_output(['objdump', '-D', '-Mintel', '-b', 'binary', '-m', 'i386:x86-64',
                                   '--start-address='+str(start-0x400000),
                                   '--stop-address='+str(rx), path], text=True)
        for op in ['syscall', 'call', *ops]:
            self.assertIn(op, listing)
        return path

    def test_echo(self):
        path = self.binary('echo', ['call   QWORD PTR [rip', 'lea'])
        self.assertEqual(sp.check_output([path]), b'')
        words = ['alpha', '', 'beta gamma', 'λ', 'Z'*80000]
        self.assertEqual(sp.check_output([path]+words, timeout=5),
                         ('\n'.join(words)+'\n').encode())
        with open('/dev/full', 'wb') as full:
            self.assertNotEqual(sp.run([path, 'fail'], stdout=full).returncode, 0)

    def test_file(self):
        path = self.binary('file', ['bswap', 'ror', 'rep movs'])
        source = self.dir / 'bytes'
        self.assertNotEqual(sp.run([path, source]).returncode, 0)
        self.assertNotEqual(sp.run([path, self.dir]).returncode, 0)
        self.assertNotEqual(sp.run([path]).returncode, 0)
        data = bytes(range(256))*8193
        for n in (0, 1, 3, 55, 56, 63, 64, 65, 65535, 65536, 65537, 2097179):
            chunk = data[:n]
            source.write_bytes(chunk)
            counts = Counter(chunk)
            expected = hashlib.sha256(chunk).digest()+struct.pack('<256Q', *(counts[i] for i in range(256)))
            self.assertEqual(sp.check_output([path, source], timeout=5), expected)
            self.assertEqual(sp.check_output([path, '/dev/stdin'], input=chunk, timeout=5), expected)

    def test_fib(self):
        path = self.binary('fib', ['dec', 'add', 'ret'])
        self.assertEqual(sp.check_output([path], timeout=5), struct.pack('<I',317811))

    def test_dot(self):
        path = self.binary('dot', ['vmovdqu', 'vpmulld', 'vextracti128', 'vzeroupper', 'paddd', 'pshufd'])
        dot = sum((17*i-50)*(i*i-9) for i in range(8))
        self.assertEqual(sp.check_output([path], timeout=5), struct.pack('<i', dot))


if __name__ == '__main__':
    unittest.main()
