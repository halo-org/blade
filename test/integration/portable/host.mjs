import assert from 'node:assert/strict';
import {readFileSync, readSync, writeSync} from 'node:fs';

const image = readFileSync(process.argv[2]);
assert(WebAssembly.validate(image));
const wasm = new WebAssembly.Module(image);
assert.deepEqual(WebAssembly.Module.imports(wasm), []);
assert.deepEqual(WebAssembly.Module.exports(wasm), [
    {name: 'memory', kind: 'memory'}, {name: 'run', kind: 'function'}
]);
const src = 32768, dst = 65536, end = 131072;
const fresh = () => new WebAssembly.Instance(wasm).exports;
const stream = fresh(), edge = fresh();
assert.equal(stream.memory.buffer.byteLength, end);
assert.equal(stream.run.length, 3);

// The two filters have fixed result widths, even for a zero-length block.
const width = stream.run(src, 0, dst);
assert(width === 4 || width === 1);
const utf8 = new TextDecoder('utf-8', {fatal: true});
function reference(input) {
    if (width === 1) {
        try {
            utf8.decode(input);
            return Buffer.of(1);
        } catch (error) {
            assert(error instanceof TypeError);
            return Buffer.of(0);
        }
    }
    let a = 1, b = 0;
    for (const byte of input) {
        a = (a + byte) % 65521;
        b = (b + a) % 65521;
    }
    return Buffer.of(b >>> 8, b & 255, a >>> 8, a & 255);
}

// Compare the entire data region, including short-read tails, unused
// output capacity and any gaps between relocated input and output.
function check({memory, run}, p, out, fill, input, want) {
    const bytes = Buffer.from(memory.buffer);
    bytes.fill(fill, src);
    input.copy(bytes, p);
    const expected = Buffer.from(bytes.subarray(src));
    want.copy(expected, out - src);
    assert.equal(run(p, input.length, out), width);
    assert.deepEqual(bytes.subarray(src), expected);
    return bytes.subarray(out, out + width);
}
function replay(input) {
    const want = reference(input);
    check(fresh(), src, dst, 0x5a, input, want);
    check(edge, end - 32768, src, 0xff, input, want);
    check(edge, src + 1, end - width, 0, input, want);
    return check(stream, src, dst, 0xa5, input, want);
}

// Force both early and late load traps with a valid ASCII prefix, then
// reuse the same instance at both ends of memory before the next fault.
for (const args of [[end, 1, dst], [end - 1, 2, dst], [end - 32767, 32768, src],
                    [src, 1, end], [-1, 1, dst], [src, 0, -1]]) {
    const bytes = Buffer.from(edge.memory.buffer);
    bytes.fill(0x61, src);
    const before = Buffer.from(bytes.subarray(src));
    assert.throws(() => edge.run(...args), WebAssembly.RuntimeError);
    assert.deepEqual(bytes.subarray(src), before);
    replay(Buffer.alloc(0));
    replay(Buffer.alloc(32768, 0x61));
}
for (const hex of ['c280', 'e0a080', 'eda080', 'f48fbfbf', 'f4908080']) {
    const suffix = Buffer.from(hex, 'hex');
    const block = Buffer.concat([Buffer.alloc(32768 - suffix.length, 0x23), suffix]);
    for (let i = 0; i <= suffix.length; i++) {
        replay(block.subarray(0, block.length - i));
    }
}

const input = Buffer.alloc(dst - src);
for (;;) {
    const n = readSync(process.stdin.fd, input, 0, input.length);
    if (!n) break;
    const result = replay(input.subarray(0, n));
    if (writeSync(process.stdout.fd, result) !== width) throw new Error('short write');
}
