"""Run the program suite with python3 test_core.py [--bench]."""

from itertools import combinations_with_replacement, product
from pathlib import Path
from statistics import median
import sys
import timeit
import unittest

import core


def program(body, declarations=''):
    return '\n'.join(('module Test', declarations, 'fn test unit 100',
                      body.replace('; ', '\n'), 'ret'))


VAULT = '''module Vault
struct Secret 4 4 raw:u32@0
pub struct Key 8 4 code:u8:0..7@0 _:3@1 secret:Secret@4
fn hidden unit 1
ret
pub fn code u8:0..9 3
arg k Key
field n k code
prove n u8:0..7
ret n
module Caller
'''
PAIR = 'struct Pair 8 4 a:u8@0 _:3@1 b:u32@4'
BITS = 'union Bits 4 4 signed:i32@0 unsigned:u32@0'
HEAP = 'arg heap Alloc; arg n u64; alloc opt heap u32 n; '
BORROW = 'arg x i32; &mut m x; '
ARRAY = 'arg a [8]u32; const i u64 2; const n u64 6; '


GOOD = {
    'signed_division': program('const x i64 -9223372036854775807; const y i64 3; div z x y; '
                               'prove z i64:-3074457345618258602..-3074457345618258602'),
    'interval': program('arg x i16:-5..7; arg y i16:-2..-1; mul z x y; prove z i16:-14..10; '
                        'rem r x y; prove r i16:-1..1; lt t x y; prove t bool'),
    'shift': program('const x u64 1; const y u64 63; shl z x y; shr w z y; prove w u64:1..1'),
    'bool': program('const b bool 0; const c bool 1; xor d b c; prove d bool'),
    'vectors': program('arg x v128; arg y v256; xor a x x; xor b y y; prove a v128; prove b v256',
                       'struct V 64 32 x:v128@0 _:16@16 y:v256@32'),
    'record': program('arg p Pair; field x p a; field y p b; prove x u8; prove y u32', PAIR),
    'enum': program('case e Color green; move f e', 'enum Color u8 green=1 blue=2'),
    'active': program('const x i32 -9; pack u Bits signed x; move v u; field y v signed', BITS),
    'affine': program('arg a [2]u64; move b a; drop b'),
    'shared': program('arg x u32; & a x; & b x; deref y a; deref z b; copy w x'),
    'exclusive': program('arg x u16; const y u16 5; scope; &mut a x; set a y; end; set x y'),
    'reborrow': program(BORROW + 'scope; & a m; & b m; deref z b; end; scope; &mut c m; '
                        'deref y c; set c y; end; deref w m'),
    'slice': program(ARRAY + 'scope; slice s a i n; at x s i; len k s; prove k u64:6..6; '
                     'end; &mut m a; at x m i; put m n x'),
    'slice_param': program('arg s []u16; arg i u64; if_lt i s; at x s i; end'),
    'empty_slice': program('arg a [0]u32; const i u64 0; slice s a i i; len n s; prove n u64:0..0'),
    'refined': program('arg i u16:1..511; arg a [512]u8; at x a i; put a i x'),
    'linear': program(HEAP + 'match opt buf; const i u64 0; if_lt i buf; const v u32 1; '
                      'put buf i v; at y buf i; end; free heap buf; oom; const failed bool 1; end'),
    'borrowed_heap': program(HEAP + 'match opt buf; scope; & a buf; len k a; end; '
                             'free heap buf; oom; end'),
    'opaque': VAULT + 'fn use u8:0..9 5\narg k Vault.Key\ncall c Vault.code k\nret c',
    'pass_slice': '''module View
pub fn size u64 2
arg s []u8
len n s
ret n
module Caller
fn use u64 6
arg a [3]u8
const i u64 0
slice s a i i
call n View.size s
ret n''',
}
for name, ty in core.INTS.items():
    GOOD['extremes_' + name] = program(f'const x {name} {ty.lo}; const y {name} {ty.hi}; lt b x y')


BAD = {
    'allocation_overflow': ('allocation-overflow', program('arg heap Alloc; const n u64 18446744073709551615; alloc opt heap u32 n')),
    'bounds_call': ('type-mismatch', 'module M\nfn f unit 1\narg i u8:0..3\nret\nfn g unit 3\narg i u8\ncall _ f i\nret'),
    'slice_move_call': ('borrowed', 'module M\nfn f unit 1\narg a [1]u8\nret\nfn g unit 5\narg a [1]u8\nconst i u64 0\nslice s a i i\ncall _ f a\nret'),
    'overflow': ('overflow', program('arg x u32; const i u32 1; add y x i')),
    'underflow': ('overflow', program('const x u64 0; const i u64 1; sub y x i')),
    'mul_overflow': ('overflow', program('arg x i16:-400..10; const i i16 100; mul y x i')),
    'signed_div': ('overflow', program('arg x i64; const i i64 -1; div y x i')),
    'signed_rem': ('overflow', program('arg x i8; const i i8 -1; rem y x i')),
    'zero': ('division-by-zero', program('arg a i8; arg b i8:-1..1; div y a b')),
    'mod_zero': ('division-by-zero', program('arg a u64; const b u64 0; rem y a b')),
    'shift_width': ('shift-width', program('arg a u8; const b u8 8; shr y a b')),
    'negative_shift': ('shift-width', program('arg a i8; const b i8 -1; shr y a b')),
    'shift_overflow': ('overflow', program('arg a u8; const b u8 7; shl y a b')),
    'bool_range': ('range', program('const b bool 2')),
    'bool_add': ('integer', program('arg b bool; add c b b')),
    'negative_uint': ('range', program('const x u64 -1')),
    'mixed_width': ('operand-type', program('arg x i32; arg y u32; add z x y')),
    'mixed_vectors': ('operand-type', program('arg v v128; arg w v256; xor x v w')),
    'invalid_range': ('range', program('arg v u8:99..98')),
    'gap': ('gap-or-overlap', program('', 'struct S 8 4 x:u8@0 y:u32@4')),
    'tail': ('layout-coverage', program('', 'struct S 8 4 x:u32@0')),
    'overlap': ('gap-or-overlap', program('', 'struct S 4 4 x:u32@0 y:u8@1')),
    'field_align': ('field-alignment', program('', 'struct S 8 4 x:u8@0 y:u32@1 _:3@5')),
    'vector_align': ('field-alignment', program('', 'struct S 32 16 x:v256@0')),
    'bad_align': ('layout-alignment', program('', 'struct S 6 3 x:u8@0 _:5@1')),
    'padding_read': ('field', program('arg p Pair; field x p _', PAIR)),
    'duplicate_tag': ('duplicate-case', program('', 'enum E u8 A=0 B=0')),
    'tag_overflow': ('range', program('', 'enum E i8 A=128')),
    'bad_case': ('enum-case', program('case x E B', 'enum E i8 A=1')),
    'bad_union': ('union-coverage', program('', 'union U 8 8 a:u64@0 b:u32@0')),
    'inactive_union': ('inactive-member', program('arg x i32; pack u Bits signed x; field y u unsigned', BITS)),
    'unknown_member': ('inactive-member', program('arg u Bits; field y u unsigned', BITS)),
    'array_size': ('layout-overflow', program('arg a [18446744073709551615]v256')),
    'oob': ('bounds', program('arg a [1]u8; const i u8 1; at x a i')),
    'negative_index': ('index', program('arg a [2]u8; const i i32 -1; at x a i')),
    'unknown_length': ('bounds', program('arg a []u8; const i u8 0; at x a i')),
    'wrong_guard': ('bounds', program('arg a []u8; arg b []u8; arg i u64; if_lt i a; at x b i; end')),
    'expired_guard': ('bounds', program('arg a []u8; arg i u64; if_lt i a; end; at x a i')),
    'change_guard': ('guarded-index', program('arg a []u8; arg i u64; if_lt i a; &mut m i; end')),
    'slice_end': ('slice-bounds', program(ARRAY + 'slice s a n n')),
    'slice_overflow': ('slice-bounds', program(ARRAY + 'const m u64 18446744073709551615; slice s a m i')),
    'slice_oob': ('bounds', program(ARRAY + 'slice s a i n; at x s n')),
    'slice_write': ('read-only', program(ARRAY + 'slice s a i n; at x s i; put s i x')),
    'slice_alias': ('borrowed', program(ARRAY + 'slice s a i n; &mut m a')),
    'slice_struct': ('stored-borrow', program('', 'struct Bad 16 8 s:[]u32@0')),
    'slice_escape': ('escape', 'module M\nfn f []u32 1\narg s []u32\nret s'),
    'return_loan': ('not-value', 'module M\nfn f u32 2\narg x u32\n& a x\nret a'),
    'moved': ('use-after-move', program('arg a [4]u32; move b a; len n a')),
    'move_twice': ('use-after-move', program('arg x u8; move a x; move b x')),
    'copy_array': ('affine-copy', program('arg a [4]u32; copy b a')),
    'copy_ref': ('not-value', program(BORROW + 'copy r m')),
    'conditional': ('conditional-move', program(ARRAY + 'if_lt i a; drop a; end')),
    'loan_drop': ('borrowed', program('arg x u32; & r x; drop x')),
    'loan_move': ('borrowed', program('arg x u8; & a x; move y x')),
    'loan_expired': ('out-of-scope', program('arg x u8; scope; & a x; end; deref y a')),
    'escape_nested': ('out-of-scope', program(BORROW + 'scope; & a m; end; deref y a')),
    'shared_exclusive': ('borrowed', program('arg x u8; & a x; &mut b x')),
    'exclusive_shared': ('exclusive', program(BORROW + '& b x')),
    'exclusive_read': ('exclusive', program(BORROW + 'copy y x')),
    'two_writers': ('borrowed', program(BORROW + '&mut b x')),
    'alias_write': ('borrowed', program('arg x i32; & a x; const v i32 3; set x v')),
    'bad_refinement': ('type-mismatch', program('arg i u8:0..3; &mut m i; const x u8 8; set m x')),
    'mutate_shared': ('read-only', program('arg x u8; & a x; &mut b a')),
    'reborrow_read': ('exclusive', program(BORROW + '&mut n m; deref y m')),
    'reborrow_write': ('borrowed', program(BORROW + '& n m; const v i32 2; set m v')),
    'null': ('null-deref', program('null p u32; deref y p')),
    'null_array': ('not-sequence', program('null p [4]u8; const i u8 0; at x p i')),
    'no_cap': ('allocator', program('arg n u64; alloc r n u8 n')),
    'forge_cap': ('unknown-type', program('const cap Alloc 0')),
    'ambient': ('out-of-scope', program('arg n u64; alloc r heap u8 n')),
    'bad_init': ('zero-init', program('arg heap Alloc; arg n u64; alloc r heap u8:1..3 n')),
    'unchecked': ('unchecked-oom', program(HEAP)),
    'read_option': ('not-sequence', program(HEAP + 'len n2 opt')),
    'leak': ('leak', program(HEAP + 'match opt b; oom; end')),
    'double_free': ('use-after-move', program(HEAP + 'match opt b; free heap b; free heap b; oom; end')),
    'dangling': ('borrowed', program(HEAP + 'match opt b; & r b; free heap b; oom; end')),
    'oom_live': ('out-of-scope', program(HEAP + 'match opt b; free heap b; oom; len l b; end')),
    'missing_oom': ('missing-arm-or-ret', program(HEAP + 'match opt b; free heap b; end')),
    'wrong_allocator': ('wrong-allocator', program('arg other Alloc; ' + HEAP + 'match opt b; free other b; oom; end')),
    'twice': ('use-after-move', program(HEAP + 'match opt b; free heap b; oom; end; match opt b')),
    'private_type': ('unknown-type', VAULT + 'fn f unit 1\narg k Vault.Secret\nret'),
    'private_field': ('opaque', VAULT + 'fn f unit 2\narg k Vault.Key\nfield x k code\nret'),
    'private_fn': ('unknown-function', VAULT + 'fn f unit 3\ncall _ Vault.hidden\nret'),
    'proof_leak': ('unproved', VAULT + 'fn f unit 6\narg k Vault.Key\ncall x Vault.code k\nprove x u8:0..7\nret'),
    'work_leak': ('work-bound', VAULT + 'fn f unit 4\narg k Vault.Key\ncall x Vault.code k\nret'),
    'export_private': ('private-interface', 'module M\n' + PAIR + '\npub fn f unit 1\narg a [4]Pair\nret'),
    'moved_call': ('use-after-move', VAULT + 'fn f unit 9\narg k Vault.Key\ncall x Vault.code k\ncall y Vault.code k\nret'),
    'return_contract': ('type-mismatch', 'module M\nfn f i8:0..8 1\narg a i8\nret a'),
    'duplicate_cap': ('allocator', 'module M\nfn f unit 1\narg a Alloc\narg b Alloc\nret\nfn g unit 4\narg c Alloc\ncall _ f c c\nret'),
}


class Programs(unittest.TestCase):
    def test_export_surface(self):
        public = core.Checker().check(VAULT)
        self.assertEqual(public.types, {'Vault.Key': core.Type('Vault.Key', 8, 4)})
        api = core.Contract((public.types['Vault.Key'],), core.INTS['u8'].narrow(0, 9), 3)
        self.assertEqual(public.functions, {'Vault.code': api})

    def test_scalar_and_sequence_abi(self):
        checker = core.Checker()
        for name, size, align in [('u16', 2, 2), ('bool', 1, 1), ('i64', 8, 8), ('[]u8', 16, 8),
                                  ('[5]u32', 20, 4), ('v128', 16, 16), ('v256', 32, 32)]:
            ty = checker.type(name)
            self.assertEqual((ty.size, ty.align), (size, align))

    def test_loan_automaton(self):
        # Differential test all four-step traces against a reference lock
        # state per scope. Closing scopes must release exactly their loans.
        for trace in product('rwsme', repeat=4):
            locks = ['']
            lines = ['arg x u32']
            valid = True
            for i, action in enumerate(trace):
                if action == 'e':
                    if len(locks) == 1:
                        continue
                    locks.pop()
                    lines.append('end')
                    continue
                if action in 'sm':
                    locks.append('')
                    lines.extend(['scope', ('&' if action == 's' else '&mut') + f' ref{i} x'])
                else:
                    lines.append(f'copy y{i} x' if action == 'r' else 'set x x')
                if 'm' in locks or (action in 'wm' and 's' in locks):
                    valid = False
                    break
                if action in 'sm':
                    locks[-1] = action
            lines.extend(['end'] * (len(locks) - 1))
            try:
                core.Checker().check(program('; '.join(lines)))
                accepted = True
            except core.Reject:
                accepted = False
            self.assertEqual(valid, accepted, lines)

    def test_interval_soundness(self):
        # Cross-check accepted range transfers against independent concrete
        # evaluation on a grid containing sign changes and width boundaries.
        points = [-128, -10, -2, -1, 0, 1, 2, 7, 8, 10, 127]
        spans = [core.INTS['i8'].narrow(lo, hi) for lo, hi in combinations_with_replacement(points, 2)]
        samples = {s: [n for n in points if s.lo <= n <= s.hi] for s in spans}
        operations = {'add': lambda x, y: x + y, 'sub': lambda x, y: x - y,
                      'mul': lambda x, y: x * y, 'div': lambda x, y: int(x / y),
                      'rem': lambda x, y: x - int(x / y) * y,
                      'shl': lambda x, y: x * 2**y, 'shr': lambda x, y: x // 2**y}
        for op, evaluate in operations.items():
            for a, b in product(spans, repeat=2):
                try:
                    r = core.arithmetic(op, a, b)
                except core.Reject:
                    continue
                for x, y in product(samples[a], samples[b]):
                    value = evaluate(x, y)
                    self.assertTrue(-128 <= r.lo <= value <= r.hi <= 127, (op, x, y, r))


def case(source, expected=None):
    def verify(self):
        checker = core.Checker()
        if expected:
            with self.assertRaisesRegex(core.Reject, '(^|: )' + expected + '$'):
                checker.check(source)
        else:
            checker.check(source)
            self.assertGreater(checker.checked, 0)
    return verify


for name, source in GOOD.items():
    setattr(Programs, 'test_good_' + name, case(source))
for name, (error, source) in BAD.items():
    setattr(Programs, 'test_bad_' + name, case(source, error))


def bench():
    def check_suite():
        count = 0
        for source in GOOD.values():
            checker = core.Checker()
            checker.check(source)
            count += checker.checked
        return count

    count = check_suite()
    runs = timeit.repeat(check_suite, number=200, repeat=7)
    loc = len(Path(core.__file__).read_text().splitlines())
    print(f'checker_loc={loc} functions_per_suite={count} repetitions=7x200')
    print(f'check_us_per_fn={median(runs) * 1e6 / (count * 200):.3f}')


if __name__ == '__main__':
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(Programs)
    result = unittest.TextTestRunner().run(suite)
    if not result.wasSuccessful():
        sys.exit(1)
    print(f'tests_passed={result.testsRun} negative_bugs_caught={len(BAD)}')
    if '--bench' in sys.argv:
        bench()
