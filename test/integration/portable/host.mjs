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
// Exercise both sides of every restricted UTF-8 lead range. Truncate
// each suffix at every continuation with the preceding ASCII still live.
for (const hex of ['c1bf', 'c280', 'dfbf', 'e09fbf', 'e0a080', 'ed9fbf', 'eda080',
                   'efbfbf', 'f08fbfbf', 'f0908080', 'f48fbfbf', 'f4908080', 'f5808080']) {
    const suffix = Buffer.from(hex, 'hex');
    const block = Buffer.concat([Buffer.alloc(32768 - suffix.length, 0x23), suffix]);
    for (let i = 0; i <= suffix.length; i++) {
        replay(block.subarray(0, block.length - i));
    }
}

// On a reused instance place the output immediately before or after
// the input slot, including odd addresses. Repeated FF crosses the first
// Adler accumulator modulus between lengths 256 and 257.
for (const n of [0, 1, 255, 256, 257, 4095, 4096, 4097, 32767, 32768]) {
    for (const fill of [0xff, 0x7f]) {
        const block = Buffer.alloc(n, fill);
        const want = reference(block);
        check(edge, src + 1, dst + 1, fill ^ 0xff, block, want);
        check(edge, end - 32768, end - 32768 - width, fill ^ 0xaa, block, want);
    }
}

// A filter invocation sees one block, not a streaming decoder. Split
// across every byte of a scalar and try both fragments before the whole
// block on the same instance, alternating the direction of adjacency.
for (const hex of ['00c2807f', '41e0a08042', '41ed9fbf42', '41eda08042',
                   '41f090808042', '41f48fbfbf42', '41f490808042', 'efbbbfc080']) {
    const block = Buffer.from(hex, 'hex');
    for (let cut = 0; cut <= block.length; ++cut) {
        const left = block.subarray(0, cut), right = block.subarray(cut);
        check(edge, dst - left.length, dst, 0x80, left, reference(left));
        check(edge, dst + width, dst, 0xc2, right, reference(right));
        check(edge, end - block.length, src, 0xff, block, reference(block));
    }
}

// Keep the continuation bytes resident across two short reads. Changing
// the length alone must suffice to invalidate and restore a scalar.
for (const tail of ['c2bf', 'df80', 'e0a080', 'ed9fbf', 'f0908080', 'f48fbfbf']) {
    const input = Buffer.concat([Buffer.from('prefix'), Buffer.from(tail, 'hex')]);
    const at = end - input.length, out = at - width;
    const data = Buffer.from(edge.memory.buffer);
    input.copy(data, at);
    for (const n of [input.length, 7, input.length - 1, 6, 0, input.length]) {
        const expected = Buffer.from(data.subarray(src));
        reference(input.subarray(0, n)).copy(expected, out - src);
        assert.equal(edge.run(at, n, out), width);
        assert.deepEqual(data.subarray(src), expected);
    }
}

// Change one byte at a time without rewriting the full input or clearing
// the previous result. Exercise transitions between valid and invalid
// scalars at offsets where block readers may split the four bytes.
for (const boundary of [16, 256, 4096, 32764]) {
    const at = end - boundary - 3, out = at - width;
    const data = Buffer.from(edge.memory.buffer);
    data.fill(0x61, at);
    Buffer.from('f0908080', 'hex').copy(data, end - 4);
    for (const [offset, byte] of [[0, 0xf0], [1, 0x8f], [1, 0x90], [0, 0xf4],
                                  [1, 0x8f], [2, 0x7f], [2, 0x80], [3, 0xc0],
                                  [3, 0xbf], [0, 0xf5], [0, 0xf1]]) {
        data[end - 4 + offset] = byte;
        const expected = Buffer.from(data.subarray(src));
        reference(data.subarray(at)).copy(expected, out - src);
        assert.equal(edge.run(at, end - at, out), width);
        assert.deepEqual(data.subarray(src), expected);
    }
}

// Rotate three full-size slots. Each result becomes the next block's
// prefix, followed by the resident suffix, without a host-side copy.
const slots = [src, dst, end - 32768];
const ring = Buffer.from(edge.memory.buffer);
for (const [i, slot] of slots.entries()) {
    ring.fill([0x61, 0xff, 0x7f][i], slot, slot + 32768);
    Buffer.from('f48fbfbf', 'hex').copy(ring, slot + width);
}
const expected = Buffer.from(ring.subarray(src));
for (const [i, n] of [32768, width + 3, width, 0, width + 4, 32767,
                      256, width + 1, 257, 32768, width + 4, 1].entries()) {
    const from = slots[i % 3], to = slots[(i + 1) % 3];
    const data = expected.subarray(from - src, from - src + n);
    reference(data).copy(expected, to - src);
    assert.equal(edge.run(from, n, to), width);
    assert.deepEqual(ring.subarray(src), expected);
}

// Straddle the page boundary at each alignment. Feed the result and
// untouched suffix back in both directions without clearing either slot.
for (const hex of ['00e0a080ff', '61ed9fbf62', '7ff0908080', '80f4908080']) {
    const block = Buffer.from(hex, 'hex');
    const data = Buffer.from(edge.memory.buffer);
    for (let left = 1; left < block.length; ++left) {
        const at = dst - left, tail = end - block.length;
        block.copy(data, at);
        block.copy(data, tail);
        const want = Buffer.from(data.subarray(src));
        for (const [from, to, n] of [[at, tail, block.length], [tail, at, width],
                                    [at, tail, width + 1], [tail, at, block.length]]) {
            reference(want.subarray(from - src, from - src + n)).copy(want, to - src);
            assert.equal(edge.run(from, n, to), width);
            assert.deepEqual(data.subarray(src), want);
        }
    }
}

// A late load fault leaves a previously published checksum or verdict
// in place. Shorten only the request, not the resident scalar, then
// replay all its prefixes into neighboring slots across the page.
for (const hex of ['30c280', '7fe0a080', '61ed9fbf', '61f0908080', '61f48fbfbf']) {
    const block = Buffer.from(hex, 'hex');
    const at = end - block.length;
    const bytes = Buffer.from(edge.memory.buffer);
    block.copy(bytes, at);
    const want = Buffer.from(bytes.subarray(src));
    for (let n = 0; n <= block.length; ++n) {
        const out = dst - (n % (width + 1));
        assert.throws(() => edge.run(at, block.length + 1, out), WebAssembly.RuntimeError);
        assert.deepEqual(bytes.subarray(src), want);
        reference(block.subarray(0, n)).copy(want, out - src);
        assert.equal(edge.run(at, n, out), width);
        assert.deepEqual(bytes.subarray(src), want);
    }
}

// Linear memory checks individual stores. A short destination can
// contain the leading bytes of the Adler result before its next store
// traps. Retry from the same unaligned source without clearing that tail.
for (let room = 0; room < width; ++room) {
    const block = Buffer.from('6162f090808063', 'hex');
    const at = dst - room - 1;
    const bytes = Buffer.from(edge.memory.buffer);
    block.copy(bytes, at);
    bytes.fill(0x5a, end - width);
    const want = Buffer.from(bytes.subarray(src));
    const digest = reference(block);
    digest.copy(want, end - room - src, 0, room);
    assert.throws(() => edge.run(at, block.length, end - room), WebAssembly.RuntimeError);
    assert.deepEqual(bytes.subarray(src), want);
    digest.copy(want, end - width - src);
    assert.equal(edge.run(at, block.length, end - width), width);
    assert.deepEqual(bytes.subarray(src), want);
}

// A scalar cut off at the end of memory can fail in three ways. An
// overlong span traps on the missing continuation, an invalid output
// traps on the store, and valid spans must return the prefix result.
for (const hex of ['c280', 'e0a080', 'ed9fbf', 'f0908080', 'f48fbfbf']) {
    const scalar = Buffer.from(hex, 'hex');
    for (let kept = 1; kept < scalar.length; ++kept) {
        const at = end - kept;
        const bytes = Buffer.from(edge.memory.buffer);
        scalar.copy(bytes, at, 0, kept);
        const want = Buffer.from(bytes.subarray(src));
        const result = reference(scalar.subarray(0, kept));
        assert.throws(() => edge.run(at, scalar.length, at - width), WebAssembly.RuntimeError);
        assert.deepEqual(bytes.subarray(src), want);
        assert.throws(() => edge.run(at, kept, end), WebAssembly.RuntimeError);
        assert.deepEqual(bytes.subarray(src), want);
        result.copy(want, at - width - src);
        assert.equal(edge.run(at, kept, at - width), width);
        assert.deepEqual(bytes.subarray(src), want);
    }
}

// Reuse the tail of a failed store as input. Only the bytes that fit
// can replace the previous suffix. Feed this mixed block back across
// the page, then retry the original request with enough room.
for (const hex of ['61', 'c280', 'eda080', 'f48fbfbf']) {
    const block = Buffer.from(hex, 'hex');
    const digest = reference(block);
    const data = Buffer.from(edge.memory.buffer);
    const at = dst - 1, tail = end - 4;
    for (let room = 0; room < width; ++room) {
        block.copy(data, at);
        Buffer.from('f0908080', 'hex').copy(data, tail);
        const want = Buffer.from(data.subarray(src));
        digest.copy(want, end - room - src, 0, room);
        assert.throws(() => edge.run(at, block.length, end - room), WebAssembly.RuntimeError);
        assert.deepEqual(data.subarray(src), want);
        const next = at - width;
        reference(want.subarray(tail - src)).copy(want, next - src);
        assert.equal(edge.run(tail, 4, next), width);
        assert.deepEqual(data.subarray(src), want);
        digest.copy(want, end - width - src);
        assert.equal(edge.run(at, block.length, end - width), width);
        assert.deepEqual(data.subarray(src), want);
    }
}

// Publish a result immediately before a resident four-byte suffix. Feed
// the combined range back across the page and consume that result after
// the original data. Vary every possible continuation and lead byte.
const resident = Buffer.from(edge.memory.buffer);
const shadow = Buffer.from(resident.subarray(src));
function place(block, at) {
    block.copy(resident, at);
    block.copy(shadow, at - src);
}
function filter(at, n, to) {
    const block = shadow.subarray(at - src, at - src + n);
    reference(block).copy(shadow, to - src);
    assert.equal(edge.run(at, n, to), width);
    assert.deepEqual(resident.subarray(src), shadow);
}
let readbacks = 0;
for (let byte = 0; byte < 256; ++byte) {
    for (const prefix of [Buffer.of(0x61, byte, 0x80), Buffer.of(0xf4, byte, 0x80, 0x80)]) {
        const at = dst - prefix.length, tail = end - 4 - width;
        place(prefix, at);
        place(Buffer.of(0xf0, byte, 0x80, 0x80), end - 4);
        filter(at, prefix.length, tail);
        filter(tail, width + 4, dst);
        filter(at, prefix.length + width, end - width);
        readbacks += 2;
    }
}
assert.equal(readbacks, 1024);

const input = Buffer.alloc(dst - src);
for (;;) {
    const n = readSync(process.stdin.fd, input, 0, input.length);
    if (!n) break;
    const result = replay(input.subarray(0, n));
    if (writeSync(process.stdout.fd, result) !== width) throw new Error('short write');
}
