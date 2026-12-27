// Compare complete outputs, not exit codes or a digest of the prefix words.
import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {rmSync} from 'node:fs';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {compile, dir, emit, factory} from './harness.mjs';

const fixture = relative => fileURLToPath(new URL(relative, import.meta.url));
const kernel = fixture('prefix.blade');
const compiler = join(dir, 'blade_rel');
const modes = {dev: '--internal-dev', checked: 'build', release: '--internal-release'};
const native = Object.entries(modes).map(([name, mode]) => {
    const exe = join(dir, 'prefix-' + name);
    emit(compiler, [mode, kernel, fixture('../reference/prefix_main.blade')], exe);
    if (mode === 'build') execFileSync(compiler, ['verify', exe]);
    return exe;
});
const simulator = join(dir, 'prefix-sim'), guest = join(dir, 'prefix-arm64');
const translated = guest + '.host';
emit(compiler, ['--internal-dev', fixture('../arm64/sim.blade')], simulator);
emit(compiler, ['build', '--target=arm64', kernel], guest);
rmSync(translated, {force: true});
execFileSync(simulator, [guest, translated, '--slices']);
const wasm = factory(compile(kernel, 'prefix'), ['memory', 'run'])();
const memory = Buffer.from(wasm.memory.buffer);
const src = 1024, dst = 4096, words = 256;
const record = Buffer.alloc(8 + words * 4);
const payload = record.subarray(8);

function compare(exe, input, expected, status = 0) {
    const p = spawnSync(exe, [], {input, timeout: 5000});
    assert.ifError(p.error);
    assert.equal(p.status, status, exe);
    assert.equal(p.stderr.length, 0, exe);
    assert.deepEqual(p.stdout, expected, exe);
}

let cases = 0, traps = 0;
function exercise(n, capacity) {
    const short = capacity < n;
    record.writeUInt32LE(n);
    record.writeUInt32LE(capacity, 4);
    const expected = short ? Buffer.alloc(0) : execFileSync(join(dir, 'prefix-c'), {input: record});
    if (!short) assert.equal(expected.length, (n + 1) * 4);
    for (const exe of native) compare(exe, record, expected, short ? 255 : 0);

    // The ARM simulator accepts address/count pairs and explicit byte ranges.
    const header = Buffer.from(Uint32Array.of(src, n, dst, payload.length, dst, n * 4, capacity).buffer);
    compare(translated, Buffer.concat([header, payload]), expected, short ? 67 : 0);

    payload.copy(memory, src);
    memory.fill(0xa5, dst - 4, dst + payload.length + 4);
    const before = Buffer.from(memory);
    const run = () => wasm.run(src, n, dst, capacity);
    if (short) {
        assert.throws(run, WebAssembly.RuntimeError);
        ++traps;
    } else {
        assert.equal(run() >>> 0, expected.readUInt32LE());
        assert.deepEqual(memory.subarray(dst, dst + n * 4), expected.subarray(4));
        ++cases;
    }
    // A late bounds trap can leave earlier stores, but never an out-of-range write.
    assert.deepEqual(memory.subarray(0, dst), before.subarray(0, dst));
    assert.deepEqual(memory.subarray(dst + capacity * 4), before.subarray(dst + capacity * 4));
}

const edges = [0, 1, 0xffffffff, 0x80000000, 0x7fffffff, 31, 32, 33];
let seed = 0x13579bdf;
for (const random of [false, true]) {
    for (let i = 0; i < words; ++i) {
        seed ^= seed << 13; seed ^= seed >>> 17; seed ^= seed << 5;
        payload.writeUInt32LE(random ? seed >>> 0 : edges[i % edges.length], i * 4);
    }
    for (const n of [0, 1, 2, 3, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129, 255, 256]) {
        exercise(n, n);
        if (n) exercise(n, n - 1);
    }
}
console.log(JSON.stringify({cross_cases: cases, cross_bounds_traps: traps}));
