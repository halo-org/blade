// The stripped gate runs fixed native and simulator vectors. With Node,
// exercise every byte in every line position against a separate oracle.
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {readFileSync} from 'node:fs';

const dir = process.argv[2];
const image = readFileSync(dir + '/wasm32');
assert(WebAssembly.validate(image));
const mod = new WebAssembly.Module(image);
assert.deepEqual(WebAssembly.Module.imports(mod), []);
const {memory, run} = new WebAssembly.Instance(mod).exports;
const bytes = Buffer.from(memory.buffer);
assert.equal(bytes.length, 131072);
const p = 32768, out = 65536;

function reference(input) {
    let s = input.toString('latin1');
    if ((s.length === 5 || s.length === 8) && s.endsWith('\n')) s = s.slice(0, -1);
    if (s.length !== 4 && s.length !== 7) return '!LENGTH\n';
    if (s[0] !== '#') return '!BYTE:0\n';
    const digits = s.slice(1);
    const bad = digits.search(/[^a-fA-F0-9]/);
    if (bad >= 0) return '!BYTE:' + (bad + 1) + '\n';
    const full = digits.length === 3 ? digits.replace(/./g, '$&$&') : digits;
    return '#' + full.toUpperCase() + '\n';
}

let v8 = 0, parity = 0;
function check(input, all) {
    const line = Buffer.from(reference(input));
    const code = Number(line[0] === 33);
    bytes.fill(v8 % 2 ? 0xff : 0x30, p, p + 10);
    input.copy(bytes, p);
    const before = Buffer.from(bytes.subarray(p, p + 10));
    bytes.fill(0xa5, out - 1, out + 9);
    assert.equal(run(p, input.length, out), code);
    assert.deepEqual(bytes.subarray(out, out + 8), line);
    assert.equal(bytes[out - 1], 0xa5);
    assert.equal(bytes[out + 8], 0xa5);
    assert.deepEqual(bytes.subarray(p, p + 10), before);
    v8++;
    if (!all) return;
    for (const tier of ['--internal-dev', 'build']) {
        const r = spawnSync(dir + '/cli.' + tier, [], {input});
        assert.equal(r.status, code);
        assert.equal(r.stderr.length, 0);
        assert.deepEqual(r.stdout, line);
    }
    simulate(input, p, out, line, code);
}
function simulate(input, src, dst, line, code) {
    const n = input.length;
    const header = Buffer.alloc(24);
    [src, n, dst, n, dst, 8].forEach((v, i) => header.writeUInt32LE(v, 4 * i));
    const r = spawnSync(dir + '/arm', [], {input: Buffer.concat([header, input])});
    assert.equal(r.status, 0);
    assert.equal(r.stderr.length, 0);
    assert.equal(r.stdout.readUInt32LE(0), code);
    assert.deepEqual(r.stdout.subarray(4), line);
    parity++;
}

for (const s of ['', '#0f9', '#abC\n', '#A9b0Fc', '#ffffff\n', '#11223344',
                 '0123', '#zZz', '#a\0b', '#FF0xzz', '#12345g\n', '#fff\r\n']) {
    check(Buffer.from(s), true);
}
for (let n = 0; n <= 9; n++) check(Buffer.from('#fa03c9\n!').subarray(0, n), true);
for (const sample of ['#a0F', '#F0a394', '#a0F\n', '#F0a394\n']) {
    for (let i = 0; i < sample.length; i++) {
        for (let b = 0; b < 256; b++) {
            const input = Buffer.from(sample);
            input[i] = b;
            check(input, [0,10,35,47,48,57,58,64,65,70,71,96,97,102,103,255].includes(b));
        }
        // A bad terminator takes precedence over decoding. Otherwise the
        // first bad byte must escape before the second one is observed.
        for (let j = i + 1; j < sample.length; j++) {
            const pair = Buffer.from(sample);
            pair[i] = 0xff;
            pair[j] = 0;
            check(pair, true);
        }
    }
}
// Reparse each short color's expansion in the other slot. This catches
// handlers that emit a line the next invocation cannot consume unchanged.
for (let n = 0; n < 4096; ++n) {
    const digits = n.toString(16).padStart(3, '0');
    const input = Buffer.from('#' + digits[0] + digits[1].toUpperCase() + digits[2]);
    const line = Buffer.from(reference(input));
    input.copy(bytes, p);
    assert.equal(run(p, input.length, out), 0);
    assert.deepEqual(bytes.subarray(out, out + 8), line);
    assert.equal(run(out, 8, p), 0);
    assert.deepEqual(bytes.subarray(p, p + 8), line);
    assert.deepEqual(bytes.subarray(out, out + 8), line);
    v8 += 2;
    if (n % 65 === 0) {
        simulate(input, p, out, line, 0);
        simulate(line, out, p, line, 0);
    }
}
// Put the result directly next to the input in both directions. Check
// the entire data area, including the part of a previous line that is
// outside this request. Replay the exact address pairs on the simulator.
for (const sample of ['#1ab', '#BAD!', '#7Bf\n', '#a0B090', '#ffFfFf\n', '#12\r\n',
                      '#0ff\0aa', '#12g45!\n', 'x#ffFF00', '#b09bef\r\n']) {
    const input = Buffer.from(sample);
    const line = Buffer.from(reference(input));
    const code = Number(line[0] === 33);
    for (const [src, dst] of [[p + 1, p + 1 + input.length], [out + 9, out + 1],
                              [bytes.length - input.length - 8, bytes.length - 8]]) {
        input.copy(bytes, src);
        const expected = Buffer.from(bytes.subarray(p));
        line.copy(expected, dst - p);
        assert.equal(run(src, input.length, dst), code);
        assert.deepEqual(bytes.subarray(p), expected);
        v8++;
        simulate(input, src, dst, line, code);
    }
}
// Reuse the same tail slot without clearing it between increments.
// A prefix that happens to be a valid short color must not inspect
// stale bytes from the longer line immediately before it.
for (const text of ['#0aF930', '#FACEdb', '#BAD!00', '#0012g7', '#AAABBB']) {
    const data = Buffer.from(text + String.fromCharCode(10));
    const src = bytes.length - data.length, dst = src - 8;
    data.copy(bytes, src);
    for (const n of [8, 4, 7, 3, 5, 0, 6, 1, 2, 8]) {
        const prefix = data.subarray(0, n);
        const line = Buffer.from(reference(prefix));
        const code = Number(line[0] === 33);
        const expected = Buffer.from(bytes.subarray(p));
        line.copy(expected, dst - p);
        assert.equal(run(src, n, dst), code);
        assert.deepEqual(bytes.subarray(p), expected);
        ++v8;
        simulate(prefix, src, dst, line, code);
    }
}
// Repair two bad digits in opposite orders in the same slot. A failed
// request must not retain the previous first error or its output buffer.
for (let i = 1; i <= 5; ++i) {
    for (let j = i + 1; j <= 6; ++j) {
        const src = bytes.length - 16, dst = src + 8;
        const clean = Buffer.from('#Fa07bD\n');
        clean.copy(bytes, src);
        for (const [pos, value] of [[i, 0], [j, 255], [i, clean[i]], [j, clean[j]],
                                    [j, 0], [i, 255], [j, clean[j]], [i, clean[i]]]) {
            bytes[src + pos] = value;
            const input = bytes.subarray(src, dst);
            const line = Buffer.from(reference(input));
            const status = Number(line[0] === 33);
            const expected = Buffer.from(bytes.subarray(p));
            line.copy(expected, dst - p);
            assert.equal(run(src, input.length, dst), status);
            assert.deepEqual(bytes.subarray(p), expected);
            simulate(input, src, dst, line, status);
            ++v8;
        }
    }
}

// Read overlapping candidate lines from one resident byte stream. A
// successful short prefix can become a length error, a bad digit or
// a full color as the window advances. Leave the previous result live.
const stream = Buffer.from('?#abc#DEF\n#012f#bad024#0abC7D\n');
const base = bytes.length - stream.length;
stream.copy(bytes, base);
for (let i = 0; i < stream.length; ++i) {
    for (const n of [4, 5, 7, 8]) {
        if (i + n > stream.length) continue;
        const input = stream.subarray(i, i + n);
        const line = Buffer.from(reference(input));
        const status = Number(line[0] === 33);
        const dst = n % 2 ? base - 8 : p;
        const expected = Buffer.from(bytes.subarray(p));
        line.copy(expected, dst - p);
        assert.equal(run(base + i, n, dst), status);
        assert.deepEqual(bytes.subarray(p), expected);
        simulate(input, base + i, dst, line, status);
        ++v8;
    }
}

// Feed a diagnostic or an expanded color back to the same handler.
// Alternate between a line straddling the page and one ending exactly
// at the end of memory. Only the selected prefix is the next request.
for (const text of ['#1Da', '#1gA', '!LENGTH', '#f9b8ea', '#1a2b3?']) {
    for (let left = 1; left < 8; ++left) {
        let src = out - left, dst = bytes.length - 8;
        Buffer.from(text).copy(bytes, src);
        for (const n of [text.length, 8, 4, 7, 5, 8]) {
            const input = Buffer.from(bytes.subarray(src, src + n));
            const line = Buffer.from(reference(input));
            const code = Number(line[0] === 33);
            const expected = Buffer.from(bytes.subarray(p));
            line.copy(expected, dst - p);
            assert.equal(run(src, n, dst), code);
            assert.deepEqual(bytes.subarray(p), expected);
            simulate(input, src, dst, line, code);
            ++v8;
            [src, dst] = [dst, src];
        }
    }
}

// Invalid ranges must trap before touching either input or output. The same
// instance must still accept a line ending exactly at the memory boundary.
let traps = 0;
for (const args of [[p, 98305, out], [p, 0, bytes.length - 7], [p, 7, -1],
                    [p, -1, out], [-1, 1, out], [bytes.length + 1, 0, out],
                    [bytes.length - 3, 4, out], [bytes.length - 7, 8, out],
                    [p, 4, bytes.length - 7], [-8, 8, out], [p, 8, -8]]) {
    const before = Buffer.from(bytes);
    assert.throws(() => run(...args), WebAssembly.RuntimeError);
    assert.deepEqual(bytes, before);
    traps++;
    for (const text of ['#1dF', '#12*', '#aaBBcc', '', '#12f\n', '#aabBcD\n', '*#fF']) {
        const input = Buffer.from(text);
        const line = Buffer.from(reference(input));
        for (const [src, dst] of [[bytes.length - input.length, out], [p, bytes.length - 8]]) {
            bytes.fill(0xa5, p);
            input.copy(bytes, src);
            const expected = Buffer.from(bytes);
            line.copy(expected, dst);
            assert.equal(run(src, input.length, dst), Number(line[0] === 33));
            assert.deepEqual(bytes.subarray(p), expected.subarray(p));
            v8++;
        }
    }
}
// Keep both the old and the next result live at the page break.
// A checked-slice trap must not publish even a prefix when room is
// short. Retry immediately with a shifted destination, alternating a
// valid expansion with a first-digit or terminator escape.
for (let room = 0; room < 8; ++room) {
    const src = p + room;
    for (const text of ['#F20', '#0g1', '#00fba1', '#0000f7!', '#00f']) {
        const input = Buffer.from(text);
        input.copy(bytes, src);
        const before = Buffer.from(bytes);
        assert.throws(() => run(src, input.length, bytes.length - room), WebAssembly.RuntimeError);
        assert.deepEqual(bytes, before);
        ++traps;
        const dst = out - room;
        const line = Buffer.from(reference(input));
        const code = Number(line[0] === 33);
        line.copy(before, dst);
        assert.equal(run(src, input.length, dst), code);
        assert.deepEqual(bytes.subarray(p), before.subarray(p));
        simulate(input, src, dst, line, code);
        ++v8;
    }
}
// Leave a short request at the very end of memory. An invalid span
// must trap even when the first byte already rules out a color. Fix
// the source and destination separately, then replay the prefix on ARM.
for (const text of ['#fa30Bd', '#12!45g', '?0f5bd2', '#bA9']) {
    const line = Buffer.from(text + '\n');
    for (let n = 0; n < line.length; ++n) {
        const input = line.subarray(0, n);
        const src = bytes.length - n, dst = out - n;
        input.copy(bytes, src);
        const expected = Buffer.from(bytes);
        for (const [size, target] of [[line.length, dst], [n, bytes.length - 7]]) {
            assert.throws(() => run(src, size, target), WebAssembly.RuntimeError);
            assert.deepEqual(bytes, expected);
            ++traps;
        }
        const result = Buffer.from(reference(input));
        const code = Number(result[0] === 33);
        result.copy(expected, dst);
        assert.equal(run(src, n, dst), code);
        assert.deepEqual(bytes.subarray(p), expected.subarray(p));
        simulate(input, src, dst, result, code);
        ++v8;
    }
}
// Preserve a published line at the end of memory across a short-store
// trap. Read the old line back before retrying the failed replacement.
// A leaked prefix could turn a valid color into a different valid color.
function publish(input, at, dst, want) {
    const line = Buffer.from(reference(input));
    const code = Number(line[0] === 33);
    line.copy(want, dst);
    assert.equal(run(at, input.length, dst), code);
    assert.deepEqual(bytes.subarray(p), want.subarray(p));
    simulate(input, at, dst, line, code);
    ++v8;
}
for (const [first, second] of [['#abc', '#0ff'], ['#12f', '?123'],
                               ['#0gg', '#Bf9'], ['#aa012!', '#1!0']]) {
    const src = out - 2, tail = bytes.length - 8;
    const old = Buffer.from(first), next = Buffer.from(second);
    for (let room = 1; room < 8; ++room) {
        old.copy(bytes, src);
        const want = Buffer.from(bytes);
        publish(old, src, tail, want);
        next.copy(bytes, src);
        next.copy(want, src);
        assert.throws(() => run(src, next.length, bytes.length - room), WebAssembly.RuntimeError);
        assert.deepEqual(bytes.subarray(p), want.subarray(p));
        ++traps;
        publish(want.subarray(tail), tail, src - 8, want);
        publish(next, src, tail, want);
    }
}
// Read windows that span two independently published lines. The line
// break must remain visible when the second publication starts on a
// new page or when the last byte sits at the end of memory.
const priorParity = parity;
for (const [a, b] of [['#f8a', '#3B07fe'], ['#abc', '#9b!'],
                      ['#gfe', '#123'], ['#1234', '#a0?']]) {
    for (const split of [out, bytes.length - 8]) {
        const want = Buffer.from(bytes);
        for (const [text, dst] of [[a, split - 8], [b, split]]) {
            const input = Buffer.from(text);
            input.copy(bytes, p);
            input.copy(want, p);
            publish(input, p, dst, want);
        }
        for (const n of [4, 5, 7, 8]) {
            for (let left = 0; left <= n; ++left) {
                const at = split - left;
                publish(want.subarray(at, at + n), at, p + 9, want);
            }
        }
    }
}
assert.equal(parity - priorParity, 240);
console.log('effects_demo_v8=' + v8 + ' effects_demo_parity=' + parity + ' effects_demo_traps=' + traps);
