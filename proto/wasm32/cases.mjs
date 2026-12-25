// The same black-box tests run against Blade, clang and rustc output.
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';

export async function instantiate(binary) {
  assert(WebAssembly.validate(binary));
  const module = await WebAssembly.compile(binary);
  assert.deepEqual(WebAssembly.Module.imports(module), []);
  const instance = await WebAssembly.instantiate(module);
  return instance.exports;
}

export async function check(name, binary) {
  const x = await instantiate(binary);
  assert.equal(typeof x[name], 'function');
  if (name === 'fib') {
    let a = 0, b = 1;
    for (let n = 0; n < 26; n++) {
      assert.equal(x.fib(n), a);
      [a, b] = [b, a+b];
    }
    return;
  }
  // Allocate above each implementation's static memory and stack.
  const base = x.memory.grow(name === 'sha256' ? 16 : 1) * 65536;
  const bytes = new Uint8Array(x.memory.buffer);
  const p = base + 64;
  if (name === 'strlen') {
    for (const text of ['', 'DOM', 'a\0b', 'λ🗡️', 'x'.repeat(16384)]) {
      const utf8 = new TextEncoder().encode(text + '\0');
      bytes.set(utf8, p);
      assert.equal(x.strlen(p), utf8.indexOf(0));
    }
  } else if (name === 'qsort') {
    let seed = 29;
    const random = () => seed = (Math.imul(seed, 1664525) + 1013904223) | 0;
    const cases = [[], [77], [2,1], [0,-2147483648,2147483647,-1,1],
      Array(4096).fill(-1), Array.from({length: 2048}, (_,i) => 2048-i)];
    for (let n = 0; n < 100; ++n) cases.push(Array.from({length: n}, random));
    for (const values of cases) {
      const words = new Int32Array(bytes.buffer, p, values.length);
      words.set(values);
      bytes[p-1] = 0xca;
      bytes[p+words.byteLength] = 0xfe;
      x.qsort(p, values.length);
      assert.deepEqual([...words], values.sort((a,b) => a-b));
      assert.equal(bytes[p-1], 0xca);
      assert.equal(bytes[p+words.byteLength], 0xfe);
    }
  } else if (name === 'sha256') {
    const messages = [Buffer.alloc(0), Buffer.from('abc'), Buffer.alloc(1_000_000, 97)];
    for (const n of [1, 7, 55, 56, 57, 63, 64, 65, 119, 120, 127, 128, 129, 2049])
      messages.push(Buffer.from(Array.from({length: n}, (_, i) => i * 193 + 41)));
    for (const msg of messages) {
      bytes.fill(0xd5, base, p + msg.length + 73);
      bytes.set(msg, p);
      x.sha256(p, msg.length, base);
      assert.deepEqual(Buffer.from(bytes.slice(base, base+32)), createHash('sha256').update(msg).digest());
      assert.deepEqual(Buffer.from(bytes.slice(p, p+msg.length)), msg);
      assert.equal(bytes[base+32], 0xd5);
      assert.equal(bytes[p+msg.length+72], 0xd5);
    }
  } else throw Error('unknown benchmark');
}
