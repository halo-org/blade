"""Generate a Blade-Core compiler for a fixed-width accumulator language.

Two mnemonic letters and two decimal digits encode each token. The first
letter's low three bits and the immediate index a perfect hash table. The
compiler verifies spelling, chooses the instruction, and emits a static
executable that returns the accumulator's low byte as its exit status.
"""
import re


# Ordered by perfect-hash bucket: ord(first) & 7. All x86 ops target eax.
OPS = [('XR', 0x83, 0xf0), ('AD', 0x83, 0xc0), ('RL', 0xc1, 0xc0),
       ('SB', 0x83, 0xe8), ('LS', 0xc1, 0xe0), ('ML', 0x6b, 0xc0),
       ('ND', 0x83, 0xe0), ('OR', 0x83, 0xc8)]


def tokens(count):
    return [f'{OPS[i//32][0]}{i%32:02}' for i in range(count)]


def execute(names):
    acc = 0
    for name in names:
        n = int(name[2:])
        acc = {'XR': acc ^ n, 'AD': acc + n, 'RL': acc << n | acc >> (32-n),
               'SB': acc - n, 'LS': acc << n, 'ML': acc * n,
               'ND': acc & n, 'OR': acc | n}[name[:2]] & 0xffffffff
    return acc & 255


def foundation(sample):
    # Reuse the T33 little-endian writer and ELF header. Make both segment
    # lengths parameters, and replace the fixed exit with mov eax,0.
    text = sample[sample.index('  (fn append'):sample.index('  (fn image')]
    header = sample[sample.index('      (set p (call append dst p 0x0001'):
                    sample.index('      (set p (call append dst p 0xb8')]
    return '''(module AccumulatorCompiler
  (struct Cursor (source bytes) (pos word))
  (struct Image (data bytes) (used word))
''' + text + '''  (fn header ((dst bytes) (total word)) word
    (locals (p word))
    (do
''' + header.replace(' 132 ', ' total ') + '''      (set p (call append dst p 184 1))
      (return (call append dst p 0 4))))
  (fn finish ((dst bytes) (p word)) word
    (locals)
    (do
      (set p (call append dst p 51081 2))
      (set p (call append dst p 184 1))
      (set p (call append dst p 60 4))
      (return (call append dst p 1295 2))))
  (fn lookup ((cursor (ref Cursor)) (symbols bytes)) word
    (locals (src bytes) (i word) (digit word) (key word) (slot word))
    (do
      (set src (window (field cursor source) (field cursor pos) 4))
      (set (field cursor pos) (+ (field cursor pos) 4))
      (set digit (- (at src 2) 48))
      (set key (+ (* digit 10) (- (at src 3) 48)))
      (if (>= key 32) (do (return 256)) (do))
      (set slot (+ (* (& (at src 0) 7) 32) key))
      (if (>= (* slot 4) (len symbols)) (do (return 256)) (do))
      (while 4 (< i 4)
        (do
          (if (!= (at src i) (at symbols (+ (* slot 4) i)))
            (do (return 256)) (do))
          (set i (+ i 1))))
      (return slot)))'''


def generate(sample, count):
    assert count in (32, 64, 128, 256)
    names = tokens(count)
    parts = [foundation(sample)]
    for i, name in enumerate(names):
        _, opcode, modrm = OPS[i//32]
        assert ord(name[0]) & 7 == i//32
        parts.append(f'''  (fn emit_{name} ((dst bytes) (pos word)) word
    (locals (p word))
    (spec
      (requires (<= (+ pos 3) (len dst)))
      (ensures (== result (+ pos 3))))
    (proof
      (unfold append)
      (normalize))
    (do
      (set p (call append dst pos {opcode} 1))
      (set p (call append dst p {modrm} 1))
      (return (call append dst p {i%32} 1))))''')
    for i in range(0, count, 32):
        group = names[i][:2]
        parts.append(f'''  (fn dispatch_{group} ((slot word) (dst bytes) (pos word)) word
    (locals)
    (do''')
        for j, name in enumerate(names[i:i+32], i):
            parts.append(f'''      (if (== slot {j})
        (do (return (call emit_{name} dst pos)))
        (do))''')
        parts.append('      (return 0)))')
    parts.append('''  (fn dispatch ((slot word) (dst bytes) (pos word)) word
    (locals)
    (do''')
    for i in range(0, count, 32):
        parts.append(f'''      (if (< slot {i+32})
        (do (return (call dispatch_{names[i][:2]} slot dst pos))) (do))''')
    parts.append('''      (return 0)))
  (fn install ((symbols bytes)) word
    (locals (p word))
    (do''')
    for name in names:
        code = int.from_bytes(name.encode(), 'little')
        parts.append(f'      (set p (call append symbols p {code} 4))')
    parts.append(f'''      (return p)))
  (fn main ((os linux)) word
    (locals (input (array 4096)) (output (array 4096)) (table (array {4*count}))
            (n word) (total word) (slot word) (cursor Cursor) (file Image))
    (do
      (set n (read os (view input)))
      (if (!= (& n 3) 0) (do (return 2)) (do))
      (if (!= (call install (view table)) {4*count}) (do (return 3)) (do))
      (set (field cursor source) (window (view input) 0 n))
      (set (field file data) (view output))
      (set total (+ 134 (* (>> n 2) 3)))
      (set (field file used) (call header (field file data) total))
      (while (>> n 2) (< (field cursor pos) n)
        (do
          (set slot (call lookup (ref cursor) (view table)))
          (if (>= slot {count}) (do (return 4)) (do))
          (set (field file used)
            (call dispatch slot (field file data) (field file used)))))
      (set n (call finish (field file data) (field file used)))
      (if (!= n total) (do (return 5)) (do))
      (if (!= n (write os (window (field file data) 0 n)))
        (do (return 6)) (do))
      (return 0))))''')
    source = re.sub(r'0x[0-9a-fA-F]+', lambda m: str(int(m[0], 16)), '\n'.join(parts))
    # Wrap long emitter calls, never pad with comments or blank lines.
    target = 5000 if count == 256 else len(source.splitlines()) + 2*count
    lines = []
    budget = target - len(source.splitlines())
    for line in source.splitlines():
        if budget and line.startswith('      (set p (call append'):
            line = line.replace(' (call', '\n        (call', 1)
            budget -= 1
        lines.append(line)
    assert budget == 0, budget
    return '\n'.join(lines) + '\n'
