import assert from 'node:assert/strict';
import {readFileSync, readSync, writeSync} from 'node:fs';

const image = readFileSync(process.argv[2]);
assert(WebAssembly.validate(image));
const wasm = new WebAssembly.Module(image);
assert.deepEqual(WebAssembly.Module.imports(wasm), []);
assert.deepEqual(WebAssembly.Module.exports(wasm), [
    {name: 'memory', kind: 'memory'}, {name: 'run', kind: 'function'}
]);
const {memory, run} = new WebAssembly.Instance(wasm).exports;
const bytes = new Uint8Array(memory.buffer);
assert.equal(bytes.length, 131072);
assert.equal(run.length, 3);

// Replay each block in a fresh instance with a different input tail and
// output fill. Only the reported prefix may change, even for a short read.
const src = 32768, dst = 65536;
for (;;) {
    bytes.fill(0xa5, src);
    const n = readSync(process.stdin.fd, bytes, src, dst - src);
    if (!n) break;
    const input = bytes.slice(src, dst);
    const fresh = new WebAssembly.Instance(wasm).exports;
    const other = new Uint8Array(fresh.memory.buffer);
    other.fill(0x5a, src);
    other.set(input.subarray(0, n), src);
    const used = run(src, n, dst);
    if (used < 0 || used > 65536) throw new Error('invalid result length');
    assert.equal(fresh.run(src, n, dst), used);
    assert.deepEqual(bytes.subarray(src, dst), input);
    assert.deepEqual(other.subarray(src, src + n), input.subarray(0, n));
    assert.deepEqual(bytes.subarray(dst, dst + used), other.subarray(dst, dst + used));
    assert(bytes.subarray(dst + used).every(b => b === 0xa5));
    assert(other.subarray(dst + used).every(b => b === 0x5a));
    if (writeSync(process.stdout.fd, bytes, dst, used) !== used) throw new Error('short write');
}
