// The stripped gate runs fixed native and simulator vectors. With Node,
// exercise every byte in every digit position against a separate oracle.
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
    input.copy(bytes, p);
    bytes.fill(0xa5, out - 1, out + 9);
    assert.equal(run(p, input.length, out), code);
    assert.deepEqual(bytes.subarray(out, out + 8), line);
    assert.equal(bytes[out - 1], 0xa5);
    assert.equal(bytes[out + 8], 0xa5);
    assert.deepEqual(bytes.subarray(p, p + input.length), input);
    v8++;
    if (!all) return;
    for (const tier of ['--internal-dev', 'build']) {
        const r = spawnSync(dir + '/cli.' + tier, [], {input});
        assert.equal(r.status, code);
        assert.deepEqual(r.stdout, line);
    }
    const n = input.length;
    const header = Buffer.alloc(24);
    [p, n, out, n, out, 8].forEach((v, i) => header.writeUInt32LE(v, 4 * i));
    const r = spawnSync(dir + '/arm', [], {input: Buffer.concat([header, input])});
    assert.equal(r.status, 0);
    assert.equal(r.stdout.readUInt32LE(0), code);
    assert.deepEqual(r.stdout.subarray(4), line);
    parity++;
}

for (const s of ['', '#0f9', '#abC\n', '#A9b0Fc', '#ffffff\n', '#11223344',
                 '0123', '#zZz', '#a\0b', '#FF0xzz', '#12345g\n', '#fff\r\n']) {
    check(Buffer.from(s), true);
}
for (const sample of ['#a0F', '#F0a394']) {
    for (let i = 1; i < sample.length; i++) {
        for (let b = 0; b < 256; b++) {
            const input = Buffer.from(sample);
            input[i] = b;
            check(input, [0,10,35,47,48,57,58,64,65,70,71,96,97,102,103,255].includes(b));
        }
    }
}
// Invalid ranges must trap before touching either input or output. The same
// instance must still accept a line ending exactly at the memory boundary.
let traps = 0;
for (const args of [[p, 98305, out], [p, 0, bytes.length - 7], [p, 7, -1],
                    [p, -1, out], [-1, 1, out], [bytes.length + 1, 0, out]]) {
    const before = Buffer.from(bytes);
    assert.throws(() => run(...args), WebAssembly.RuntimeError);
    assert.deepEqual(bytes, before);
    traps++;
    for (const text of ['#1dF', '#12*', '#aaBBcc', '']) {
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
console.log('effects_demo_v8=' + v8 + ' effects_demo_parity=' + parity + ' effects_demo_traps=' + traps);
