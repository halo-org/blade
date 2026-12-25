"""Backends specialize the fully verified finite function at its entry tuple."""
import struct

from protocol import Reject


TRUST = {
    'x86_64-linux': ['ffi.linux.exit', 'hw.x86_64.fetch', 'isa.x86_64.mov',
                     'isa.x86_64.syscall', 'ffi.linux.elf64_load'],
    'freestanding': ['hw.x86_64.fetch', 'hw.x86_64.stack', 'isa.x86_64.mov',
                     'isa.x86_64.ret', 'ffi.loader.elf64_call'],
    'wasm32': ['ffi.wasm.invoke', 'isa.wasm.i32_const'],
}


def elf(value, freestanding):
    # Linux: exit(value). Freestanding: loader calls entry, receives EAX.
    code = (b'\xb8' + struct.pack('<I', value) + b'\xc3' if freestanding else
            b'\xbf' + struct.pack('<I', value) + b'\xb8\x3c\0\0\0\x0f\x05')
    base = 0x400000
    size = 64 + 56 + len(code)
    hdr = struct.pack('<16sHHIQQQIHHHHHH', b'\x7fELF\x02\x01\x01', 2, 62, 1,
                      base + 120, 64, 0, 0, 64, 56, 1, 0, 0, 0)
    segment = struct.pack('<IIQQQQQQ', 1, 5, 0, base, base, size, size, 4096)
    return hdr + segment + code


def wasm(value):
    # Export main: () -> i32. Signed LEB128 for the entire u8 domain.
    imm = bytes([value]) if value < 64 else bytes([128 | (value & 127), value >> 7])
    body = b'\0\x41' + imm + b'\x0b'
    return (b'\0asm\x01\0\0\0'
            b'\x01\x05\x01\x60\0\x01\x7f'
            b'\x03\x02\x01\0'
            b'\x07\x08\x01\x04main\0\0'
            b'\x0a' + bytes([len(body)+2, 1, len(body)]) + body)


def binary(target, kind, m, rows):
    if (target == 'wasm32') != (kind == 'wasm'):
        raise Reject('format-target')
    entry = m.entry if m.entry is not None else ()
    for row in rows:
        if tuple(row[:-1]) == entry:
            return wasm(row[-1]) if kind == 'wasm' else elf(row[-1], target == 'freestanding')
    raise Reject('entry')
