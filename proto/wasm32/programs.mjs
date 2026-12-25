import {emit, fn, ins} from './emit.mjs';

const get = i => ins('get', i), set = i => ins('set', i), c = i => ins('const', i);
const call = name => ins('call', name), addr = name => ins('addr', name);
const br = depth => ins('br', depth), until = depth => ins('br_if', depth);
const inc = i => [get(i), c(1), 'add', set(i)];
const dec = i => [get(i), c(1), 'sub', set(i)];
const word = (base, i) => [base, i, c(2), 'shl', 'add'];
const whileDo = (test, ...body) => [
  'block', 'loop', test, 'eqz', until(1), body, br(0), 'end', 'end',
];
const fromTo = (i, first, end, ...body) => [
  first, set(i), whileDo([get(i), end, 'lt_u'], body, inc(i)),
];

const fib = fn(1, 0, true,
  get(0), c(2), 'lt_u', 'if', get(0), 'return', 'end',
  get(0), c(1), 'sub', call('fib'), get(0), c(2), 'sub', call('fib'), 'add');

// UTF-8 byte length up to the first NUL, not JS UTF-16 string length.
const strlen = fn(1, 1, true,
  whileDo([get(0), get(1), 'add', 'load8'], inc(1)), get(1));

const swap = fn(2, 1, false,
  get(0), 'load', set(2), get(0), get(1), 'load', 'store', get(1), get(2), 'store');

function quicksort() {
  const base = get(0), n = get(1), i = 2, j = 3, pivot = 4;
  const at = k => word(base, get(k));
  return fn(2, 3, false,
    n, c(2), 'lt_u', 'if', 'return', 'end',
    word(base, [n, c(1), 'shr_u']), 'load', set(pivot),
    n, c(1), 'sub', set(j),
    whileDo([get(i), get(j), 'le_s'],
      whileDo([at(i), 'load', get(pivot), 'lt_s'], inc(i)),
      whileDo([at(j), 'load', get(pivot), 'gt_s'], dec(j)),
      get(i), get(j), 'le_s', 'if',
        at(i), at(j), call('swap'), inc(i), dec(j),
      'end'),
    get(j), c(0), 'gt_s', 'if', base, get(j), c(1), 'add', call('qsort'), 'end',
    get(i), n, 'lt_u', 'if', at(i), n, get(i), 'sub', call('qsort'), 'end');
}

// Standard SHA-256 round constants and initial hash words, shared with
// the two comparison builds so all three implementations embed the tables.
export const K = [
  0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
  0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
  0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
  0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
  0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
  0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
  0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
  0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
];
export const IV = [
  0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
  0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
];
const bswap = fn(1, 0, true,
  get(0), c(8), 'rotr', c(0xff00ff00), 'and',
  get(0), c(24), 'rotr', c(0x00ff00ff), 'and', 'or');
const rotate = (x, n) => [x, c(n), 'rotr'];
const sigma = (x, a, b, d, last = 'rotr') => [
  rotate(x, a), rotate(x, b), 'xor', x, c(d), last, 'xor',
];

// sha256(msg, len, out): scratch and tables occupy [0,544). The caller
// supplies disjoint 32-byte output and writable msg with 72 tail bytes.
function sha256() {
  const msg = get(0), len = get(1), out = get(2);
  const size = 3, i = 4, block = 5, x = 6, y = 7, t1 = 8, t2 = 9;
  const [a, b, d0, d, e, f, g, h] = IV.map((_, i) => 10 + i);
  const work = c(288), w = word(work, get(i));
  const previous = k => [w, c(k * 4), 'sub', 'load'];
  const dst = word(out, get(i));
  const ch = [get(g), get(e), get(f), get(g), 'xor', 'and', 'xor'];
  const maj = [get(a), get(b), 'and', get(a), get(b), 'xor', get(d0), 'and', 'or'];
  return fn(3, 15, false,
    len, c(72), 'add', c(-64), 'and', set(size),
    msg, len, 'add', c(128), 'store8',
    fromTo(i, [len, c(1), 'add'], [get(size), c(8), 'sub'], msg, get(i), 'add', c(0), 'store8'),
    msg, get(size), 'add', c(8), 'sub', len, c(29), 'shr_u', call('bswap'), 'store',
    msg, get(size), 'add', c(4), 'sub', len, c(3), 'shl', call('bswap'), 'store',
    fromTo(i, c(0), c(8), dst, word(addr('iv'), get(i)), 'load', 'store'),
    whileDo([get(block), get(size), 'lt_u'],
      fromTo(i, c(0), c(16), w, word([msg, get(block), 'add'], get(i)), 'load', call('bswap'), 'store'),
      fromTo(i, c(16), c(64),
        previous(15), set(x), previous(2), set(y),
        w, previous(16), sigma(get(x), 7, 18, 3, 'shr_u'), 'add', previous(7), 'add',
        sigma(get(y), 17, 19, 10, 'shr_u'), 'add', 'store'),
      IV.map((_, j) => [out, ins('load', j * 4), set(a + j)]),
      fromTo(i, c(0), c(64),
        get(h), sigma(get(e), 6, 11, 25), 'add', ch, 'add',
        word(addr('k'), get(i)), 'load', 'add', w, 'load', 'add', set(t1),
        sigma(get(a), 2, 13, 22), maj, 'add', set(t2),
        get(g), set(h), get(f), set(g), get(e), set(f), get(d), get(t1), 'add', set(e),
        get(d0), set(d), get(b), set(d0), get(a), set(b), get(t1), get(t2), 'add', set(a)),
      IV.map((_, j) => [out, out, ins('load', j * 4), get(a + j), 'add', ins('store', j * 4)]),
      get(block), c(64), 'add', set(block)),
    fromTo(i, c(0), c(8), dst, dst, 'load', call('bswap'), 'store'));
}

const add4 = fn(3, 0, false,
  get(0), get(1), 'v128.load', get(2), 'v128.load', 'i32x4.add', 'v128.store');
function words(values) {
  const view = new DataView(new ArrayBuffer(values.length * 4));
  values.forEach((n, i) => view.setUint32(i * 4, n, true));
  return new Uint8Array(view.buffer);
}
const functions = {fib, qsort: quicksort(), swap, sha256: sha256(), bswap, strlen, add4};
const data = {k: {offset: 0, bytes: words(K)}, iv: {offset: 256, bytes: words(IV)}};
export const benchmarks = ['fib', 'qsort', 'sha256', 'strlen'];
export function suite(...exports) {
  const memory = {pages: 1, export: exports.some(x => x !== 'fib') ? 'memory' : null};
  return {functions, data, exports, memory};
}

if (import.meta.main) {
  const roots = process.argv.slice(2);
  if (!roots.length) throw Error('usage: node programs.mjs fib|qsort|strlen|sha256|add4 [...]');
  process.stdout.write(emit(suite(...roots)));
}
