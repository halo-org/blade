const fs = require('fs');
const assert = require('assert').strict;
const load = name => fs.readFileSync(process.argv[2] + '/' + name + '.wasm32');
function instantiate(bytes) {
    assert(WebAssembly.validate(bytes));
    const module = new WebAssembly.Module(bytes);
    assert.deepEqual(WebAssembly.Module.imports(module), []);
    const e = new WebAssembly.Instance(module).exports;
    assert.deepEqual(Object.keys(e), ['memory', 'run']);
    assert.equal(e.memory.buffer.byteLength, 131072);
    return e;
}
const programs = ['stateless', 'console', 'portable', 'transport'].map(n => instantiate(load(n)));
let seed = 73;
const random = n => ((seed = (seed * 1664525 + 1013904223) >>> 0) % n);
const cases = ['', 'x', 'xx', 'xxx', 'xxxx', 'A\rB\nX', '12345', '12x45', '1234x'];
for (let i = 0; i < 256; i++) {
    cases.push(String.fromCharCode(...Array.from({length: random(6)}, () => random(4) ? 48 + random(10) : random(256))));
}
for (const s of cases) {
    const input = [...Buffer.from(s, 'latin1')], n = input.length;
    const out = input.map(x => x === 13 ? 10 : x);
    const prefix = s.match(/^[0-9]*/)[0];
    const result = prefix.length === n ? Number(s) + 1 : 0xffffffff;
    const expected = [[11 + n, 0, 0, 0], [n, n, out.reduce((a,b) => a+b, 0), out[n-1] || 0],
        [result, prefix.length, result, 1], [[44,51,50,40,24,24][n], 0, 0, 0]];
    programs.forEach(({run, memory}, j) => {
        new Uint8Array(memory.buffer).set(input, 32768);
        const actual = [run(32768, n, 65536) >>> 0, ...new Uint32Array(memory.buffer, 65536, 3)];
        assert.deepEqual(actual, expected[j]);
    });
}
const bytes = load('portable');
const offset = bytes.indexOf(Buffer.from([65,127,65,1,15]));
assert(offset >= 0);
bytes[offset+3] = 2;
const invalid = instantiate(bytes);
assert.throws(() => invalid.run(32768,1,65536), WebAssembly.RuntimeError);
assert.throws(() => programs[2].run(32768,98305,65536), WebAssembly.RuntimeError);
assert.throws(() => programs[2].run(32768,1,131064), WebAssembly.RuntimeError);
console.log('effects_v8_runs=' + programs.length * cases.length + ' effects_v8_traps=3');
