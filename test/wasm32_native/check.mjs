import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {createHash} from 'node:crypto';
import {readFileSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {performance} from 'node:perf_hooks';

const [dir, reference] = process.argv.slice(2);
const compiler = join(dir, 'blade_rel');
const build = (source, dest) => ['build', '--target=wasm32', source, '-o', dest];
function compile(source, name) {
    const dest = join(dir, name + '.wasm');
    const args = build(source, dest);
    execFileSync(compiler, args);
    const bytes = readFileSync(dest);
    for (const stage of ['blade0', 'blade1']) {
        execFileSync(join(dir, stage), args);
        assert.deepEqual(readFileSync(dest), bytes, stage + ': nondeterministic encoding');
    }
    return bytes;
}
function load(bytes) {
    assert(WebAssembly.validate(bytes));
    const module = new WebAssembly.Module(bytes);
    assert.deepEqual(WebAssembly.Module.imports(module), []);
    return new WebAssembly.Instance(module).exports;
}

// Unaligned byte addresses and disjoint word buffers beyond both data regions.
const src = 70000, rhs = 94000, out = 128000, scratch = 129024;
const words = new Uint32Array(16384);
let seed = 0x72657631;
for (let i = 0; i < words.length; ++i) {
    seed ^= seed << 13; seed ^= seed >>> 17; seed ^= seed << 5;
    words[i] = seed;
}
const bytes = new Uint8Array(words.buffer);
function exercise(name, exports) {
    const fn = exports[name];
    let count = 0;
    if (name === 'fib') {
        let a = 0, b = 1;
        for (let n = 0; n <= 24; ++n) {
            assert.equal(fn(n), a);
            [a, b] = [b, a+b]; ++count;
        }
        return count;
    }
    if (exports.memory.buffer.byteLength < 131072) exports.memory.grow(1);
    const u8 = new Uint8Array(exports.memory.buffer), u32 = new Uint32Array(u8.buffer);
    if (name === 'qsort') {
        const inputs = [[], [3], [9,2], [0xffffffff, 5, 0, 5], Array(96).fill(7),
            Array.from({length: 128}, (_, i) => 128-i)];
        for (let n = 1; n <= 1024; n += 17) inputs.push(words.slice(0, n));
        for (const v of inputs) {
            u32.set([33, ...v, 77], src/4);
            assert.equal(fn(src, 1, 1+v.length), 0);
            assert.deepEqual(u32.slice(src/4, src/4+v.length+2),
                Uint32Array.of(33, ...Uint32Array.from(v).sort(), 77));
            ++count;
        }
    } else if (name === 'byte_scan') {
        u8.set(bytes.slice(0, 33000), src+3);
        for (const n of [...Array(66).keys(), 255, 1023, 32769]) {
            for (const key of [0, bytes[0], 255, 0x201]) {
                let hits = 0;
                for (let i = 0; i < n; ++i) hits += bytes[i] === (key & 255);
                assert.equal(fn(src+3, n, key), hits); ++count;
            }
        }
    } else if (name === 'sha256') {
        const lengths = [0,1,31,54,55,56,57,63,64,65,119,120,127,128,129,1024,8192,32768];
        for (const msg of [Buffer.from('abc'), ...lengths.map(n => bytes.slice(0, n))]) {
            u8.fill(0xa5, src-1, src+msg.length+73); u8.set(msg, src);
            u8.fill(0x55, out-1, out+33); u8.fill(0x77, scratch-1, scratch+257);
            // Blade takes caller-owned 64-word scratch; clang uses static scratch.
            assert.equal(fn(src, msg.length, out, scratch), 0);
            assert.deepEqual(u8.slice(src, src+msg.length), Uint8Array.from(msg));
            assert.equal(u8[src-1], 0xa5); assert.equal(u8[src+msg.length+72], 0xa5);
            assert.equal(u8[out-1], 0x55); assert.equal(u8[out+32], 0x55);
            assert.equal(u8[scratch-1], 0x77); assert.equal(u8[scratch+256], 0x77);
            assert.deepEqual(Buffer.from(u8.slice(out, out+32)), createHash('sha256').update(msg).digest());
            ++count;
        }
    } else {
        assert(['dot', 'simd_dot'].includes(name));
        u32.set(words.slice(0, 5000), src/4); u32.set(words.slice(5000, 10000), rhs/4);
        for (const n of [...Array(66).keys(), 255, 1027, 4096]) {
            let sum = 0;
            for (let i = 0; i < n; ++i) sum = (sum + Math.imul(words[i], words[5000+i])) | 0;
            assert.equal(fn(src, rhs, n), sum); ++count;
        }
    }
    return count;
}

for (const name of ['fib', 'qsort', 'byte_scan', 'sha256', 'dot']) {
    const source = name + '.blade';
    const blob = compile(source, name);
    const exports = load(blob);
    assert.deepEqual(Object.keys(exports).sort(), name === 'fib' ? [name] : [name, 'memory'].sort());
    const cases = exercise(name, exports);
    const record = {name, cases, bytes: blob.length};
    if (reference) {
        // External clang -Oz oracle vectorizes scan and dot; Blade emits scalar i32.
        const other = name === 'dot' ? 'simd_dot' : name;
        const baseline = readFileSync(join(reference, 'clang_' + other + '.wasm'));
        assert.equal(exercise(other, load(baseline)), cases);
        record.clang_Oz_bytes = baseline.length;
        const samples = [];
        const args = build(source, join(dir, name + '.wasm'));
        for (let j = 0; j < 31; ++j) {
            const start = performance.now();
            execFileSync(compiler, args);
            samples.push((performance.now()-start)*1000);
        }
        record.median_cli_us = Math.round(samples.sort((a,b) => a-b)[15]);
    }
    console.log(JSON.stringify(record));
}

// Exercise the generic emitter outside the benchmark source shapes, including
// a body and code section crossing the two-byte LEB size boundary.
const sample = join(dir, 'sample.blade');
const prefix = '(uses) (bounds (stack 4096) (heap 0) (steps 1000000))';
const fixture = body => '(module Test (export run) (import) (fn run (params (p u32)) u32 ' + prefix + ' (body ' + body + ')))';
const wide = '(var x u32 p)' + '(set! x (+ x 1))'.repeat(2500) + '(return x)';
writeFileSync(sample, fixture(wide));
assert.equal(load(compile(sample, 'wide')).run(-1), 2499);
writeFileSync(sample, '(module Test (export run reset) (import) ' +
    '(fn run (params (n u32)) u32 ' + prefix +
    ' (body (if (or (== n 0) (== (/ 7 n) 1)) (body (return (later 0x80000000))) (body (return (later 0xffffffff))))))' +
    '(fn later (params (x u32)) u32 ' + prefix + ' (body (return (^ x 64))))' +
    '(fn reset (params (dst (mut-slice u8))) unit ' + prefix + ' (body (put dst 1 512) (return unit))))');
const control = load(compile(sample, 'control'));
assert.equal(control.run(0), 0x80000000 ^ 64);
assert.equal(control.run(5), 0x80000000 ^ 64);
assert.equal(control.run(2), -1 ^ 64);
const u8 = new Uint8Array(control.memory.buffer);
u8.fill(3, 0, 4); control.reset(1);
assert.deepEqual([...u8.slice(0, 4)], [3, 3, 0, 3]);
assert.throws(() => control.reset(u8.length), WebAssembly.RuntimeError);
writeFileSync(sample, fixture('(var x u32 p) (var count u32 0) ' +
    '(for i 0 x (body (set! x 0) (set! count (+ count 1)))) (return count)'));
const captured = load(compile(sample, 'captured'));
assert.equal(captured.run(0), 0);
assert.equal(captured.run(20), 20);
const rejected = join(dir, 'rejected.wasm');
writeFileSync(rejected, 'unchanged');
function reject(source, status, args = build(sample, rejected)) {
    writeFileSync(sample, source);
    const p = spawnSync(compiler, args, {encoding: 'utf8'});
    assert.equal(p.status, status, p.stderr);
    assert.equal(readFileSync(rejected, 'utf8'), 'unchanged');
    assert.equal(readFileSync(sample, 'utf8'), source);
}
reject('(', 3);
reject(fixture('(return p)'), 1, build(sample, sample));
reject(fixture('(return p)'), 1, ['build', '--target=unknown', sample, '-o', rejected]);
for (const source of [fixture('(return unknown)'), fixture('(return (run))'),
        fixture('(return 4294967296)'), fixture('(return (at p 0))'), fixture('(let a 1)'),
        fixture('(return p)').replace('(p u32)', '(p u64)'),
        fixture('(return p)').replace('(p u32)', '(p u32) (p u32)'),
        fixture('(return p)').replace('(export run)', '(export run run)'),
        fixture('(put p 0 0) (return 0)').replace('(p u32)', '(p (slice u8))'),
        fixture('(when true (body (let x 7))) (return x)'),
        fixture('(let x 0)'.repeat(127) + '(return 1)')]) reject(source, 4);

const linear = (body, pages = '1') => fixture(body).replace('(import)', '(import) (meta pages '+pages+')');
writeFileSync(sample, linear('(assert (!= p 0)) (call fill p 255 16) ' +
    '(call store32 p 0x12345678 1) (call copy (+ p 2) (+ p 1) 8) ' +
    '(call store64 p (load64 p 2) 8) (return (load32 p 8))'));
const memoryOps = load(compile(sample, 'linear'));
assert.equal(memoryOps.memory.buffer.byteLength, 65536);
assert.equal(memoryOps.run(3), 0x12345678);
assert.deepEqual([...new Uint8Array(memoryOps.memory.buffer,3,16)],
    [255,120,120,86,52,18,255,255,120,86,52,18,255,255,255,255]);
assert.throws(() => memoryOps.run(0), WebAssembly.RuntimeError);
assert.throws(() => memoryOps.run(65521), WebAssembly.RuntimeError);
writeFileSync(sample, linear('(return (load32 p 4))'));
assert.throws(() => load(compile(sample, 'offset')).run(-4), WebAssembly.RuntimeError);
writeFileSync(sample, linear('(return (choose (shr-s p 5) 7 (gt64 (load64 0) (load64 8))))'));
const typed = load(compile(sample, 'typed'));
const wideValues = new BigUint64Array(typed.memory.buffer, 0, 2);
wideValues.set([1n << 63n, (1n << 63n)-1n]);
assert.equal(typed.run(-128), -4);
wideValues.reverse();
assert.equal(typed.run(-128), 7);
for (const source of [fixture('(return (load32 p))'), linear('(return p)', '0'),
        linear('(return p)', '65537'), linear('(return p)', '1) (meta pages 2'),
        linear('(return (load32 p p))'), linear('(return (load32 p 4294967296))'),
        linear('(return (load8 p 0 0))'), linear('(return (load64 p))'),
        linear('(call store64 p (load32 p)) (return p)'),
        linear('(call store128 p (loadf p)) (return p)'),
        linear('(call copy p p) (return p)'), linear('(return (choose p 0))')]) reject(source, 4);
console.log('stage0_dev_release_equal=true wide_leb=true typed_linear_memory=true negative_cases=26');
