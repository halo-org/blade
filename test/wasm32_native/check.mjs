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
console.log('stage0_dev_release_equal=true wide_leb=true negative_cases=14');

// Linear operations require an explicit memory ABI and exact operand types.
const raw = body => fixture(body).replace('(import)', '(import) (meta linear-memory true)');
writeFileSync(sample, raw('(call store32 p 1 0x89abcdef) (call memory-copy (+ p 2) (+ p 1) 4) ' +
                          '(return (signed-lt (load32 p 2) 0))'));
const linear = load(compile(sample, 'linear'));
assert.equal(linear.run(13), 1);
assert.deepEqual([...new Uint8Array(linear.memory.buffer, 14, 5)], [239,239,205,171,137]);
assert.throws(() => linear.run(-1), WebAssembly.RuntimeError);
for (const source of [fixture('(return (load32 p 0))'),
        raw('(return (load32 p p))'), raw('(return (load32 p 1 2))'),
        raw('(return (load64 p 0))'), raw('(call store64 p 0 3) (return 1)'),
        raw('(return (f32-bits (load-v128 p 0)))'), raw('(return (select 1 p))'),
        raw('(return (memory-fill p 0 5))'), raw('(call trap p) (return 0)'),
        raw('(return 0)').replace('linear-memory true', 'linear-memory false')]) reject(source, 4);
console.log('linear_memory=true typed_rejections=10');

// A forwarded local can cross pushes of other locals, but never a trap,
// memory access, branch, or a set of one of its dependencies.
writeFileSync(sample, raw('(let x (load32 p 0)) (call store32 p 4 x) (return (+ x 3))'));
const forwarded = load(compile(sample, 'forwarded'));
new DataView(forwarded.memory.buffer).setUint32(5, 91, true);
assert.equal(forwarded.run(5), 94);
assert.equal(new DataView(forwarded.memory.buffer).getUint32(9, true), 91);
writeFileSync(sample, fixture('(let x (+ p 7)) (let y (+ x x)) (return (+ x y))'));
assert.equal(load(compile(sample, 'chain')).run(5), 36);
writeFileSync(sample, fixture('(let x (+ p 7)) (return (- 32768 x))'));
assert.equal(load(compile(sample, 'once')).run(5), 32756);
// A read can consume any pending set in a straight-line region. Both
// directions of motion must account for intervening writes, even in chains.
writeFileSync(sample, fixture('(let x (+ p 2)) (let y (* x x)) (let z (^ y p)) ' +
    '(set! p (+ p 9)) (return (- (+ p z) (+ x y)))'));
const scheduled = load(compile(sample, 'scheduled'));
for (const p of [0, 127, 65536, -1]) {
    const x = p+2, y = Math.imul(x, x);
    assert.equal(scheduled.run(p), (p+9+(y^p)-x-y)|0);
}
writeFileSync(sample, raw('(let x (load32 p 0)) (let y (+ p 4)) (call store32 p 0 y) ' +
    '(return (- (load32 p 0) x))'));
const reload = load(compile(sample, 'reload'));
new DataView(reload.memory.buffer).setUint32(5, 91, true);
assert.equal(reload.run(5), 9-91);
writeFileSync(sample, fixture('(let x (/ 7 p)) (let y (+ 5 p)) (return (and (!= p 0) (+ x y)))'));
assert.throws(() => load(compile(sample, 'eager')).run(0), WebAssembly.RuntimeError);
writeFileSync(sample, fixture('(var s u32 0) (while (and (!= p 0) (and (> (/ 32 p) 1) (> p 0))) ' +
    '(body (var z u32 0) (set! z (+ z p)) (set! s (+ s z)) (set! p (- p 1)))) (return s)'));
const guards = load(compile(sample, 'guards'));
assert.equal(guards.run(0), 0);
assert.equal(guards.run(5), 15);
assert.equal(guards.run(60), 0);
writeFileSync(sample, fixture('(var n u32 0) (while (> p 0) ' +
    '(body (set! n (+ n 1)) (set! p (- p 1)))) (return (!= n 0))'));
assert.equal(load(compile(sample, 'normalized')).run(7), 1);
console.log('local_forwarding=true loop_guards=true');

// Splitting a zero assignment must not exceed the local limit or change the
// value carried by a loop. A new outer local must not inherit a dead slot.
writeFileSync(sample, fixture('(var acc u32 p) (for i 0 3 (body (let tmp (+ i acc)) ' +
    '(set! acc tmp))) (let old acc) (set! acc 0) (return (+ old acc))'));
assert.equal(load(compile(sample, 'split')).run(15), 18);
writeFileSync(sample, fixture('(let x 0)'.repeat(126) + '(set! p 0) (return p)'));
assert.equal(load(compile(sample, 'full')).run(7), 0);

// Compare shifted indices with ordinary wrapping i32 arithmetic, including
// ranges where scaling would wrap the limit or skip a mixed use.
for (const [lo, hi, shift, mixed] of [[0, 23, 3, false], [7, 11, 34, false],
        [1073741821, 1073741825, 2, false], [4, 17, 2, true]]) {
    const use = mixed ? '(+ i (<< i ' +shift+ '))' : '(<< i ' +shift+ ')';
    writeFileSync(sample, fixture('(for i ' +lo+ ' ' +hi+ ' (body (set! p (+ p ' +use+ ')))) (return p)'));
    let expected = 123;
    for (let i = lo; i < hi; ++i) expected = (expected + (i << shift) + (mixed ? i : 0))|0;
    assert.equal(load(compile(sample, 'stride')).run(123), expected);
}
writeFileSync(sample, fixture('(for i 0 5 (body (set! p (+ p (<< i 2))) ' +
    '(set! i (+ i 1)))) (return p)'));
assert.equal(load(compile(sample, 'mutating')).run(0), 24);
console.log('fresh_locals=true scaled_induction=true');

// Bit tests must agree with wrapping unsigned arithmetic. Include unaligned
// ranges, the gap crossing a power of two and pairs we must not fold.
const probes = [...Array(257).keys(), 0x7fffffff, 0x80000000, 0xfffffffe, 0xffffffff];
for (const [lo, span] of [[0,0], [8,8], [12,3], [9,4], [63,1], [64,32],
                          [120,16], [0x7fffffff,2], [0xfffffffe,4]]) {
    const hi = (lo + span) >>> 0;
    writeFileSync(sample, fixture('(var bits u32 0) (for i 0 1 (body (set! bits (| ' +
        '(| (== p ' + hi + ') (== p ' + lo + ')) ' +
        '(| (<< (< (- p ' + lo + ') ' + span + ') 1) ' +
        '(<< (<= (- p ' + lo + ') ' + span + ') 2)))))) (return bits)'));
    const {run} = load(compile(sample, 'masks'));
    for (const x of [...probes, lo, hi, (hi-1) >>> 0]) {
        const delta = (x-lo) >>> 0;
        assert.equal(run(x), (x === hi || x === lo) | ((delta < span) << 1) | ((delta <= span) << 2));
    }
}
// A bitwise union of predicates evaluates both sides exactly once, left
// first. The final OR with an arbitrary word must keep all its high bits.
writeFileSync(sample, raw('(call store32 0 0 0) (var x u32 0) (for i 0 1 (body ' +
    '(set! x (| (| (== (next) 0) (== (next) 1)) p)))) (return x)').replace('(fn run ', '(fn next (params) u32 ' + prefix +
    ' (body (let v (load32 0 0)) (call store32 0 0 (+ v 1)) (return v))) (fn run '));
const flags = load(compile(sample, 'flags'));
assert.equal(flags.run(256), 257);
assert.equal(new DataView(flags.memory.buffer).getUint32(0, true), 2);
console.log('masked_membership=true eager_flags=true');

// A shared physical index must not give a copy the original counter's
// scaling or let writes to the copy change the next loop iteration.
for (const update of [false, true]) {
    writeFileSync(sample, fixture('(var acc u32 0) (for i 0 19 (body (var x u32 (<< i 2)) ' +
        (update ? '(set! x (+ x 1)) ' : '') +
        '(set! acc (+ acc (+ x (<< x 2)))))) (return acc)'));
    assert.equal(load(compile(sample, 'coalesced')).run(0), 5*(4*171 + (update ? 19 : 0)));
}
writeFileSync(sample, fixture('(var copy u32 p) (set! copy (+ copy 1)) (return (+ p copy))'));
assert.equal(load(compile(sample, 'still-live')).run(9), 19);
// The intermediate alias dies, but its forwarded source is still live.
writeFileSync(sample, fixture('(let first p) (var copy u32 first) ' +
    '(set! copy 7) (return (+ p copy))'));
assert.equal(load(compile(sample, 'live-origin')).run(9), 16);
writeFileSync(sample, fixture('(var copy u32 p) (for i 0 3 (body ' +
    '(set! copy (+ copy 1)))) (return (| (== copy 12) (== copy 16)))'));
assert.equal(load(compile(sample, 'dead-source')).run(9), 1);
console.log('coalesced_locals=true');

// Positive SLEB boundaries are one byte wider than their negatives.
for (const n of [64, 8192, 1048576, 134217728]) {
    writeFileSync(sample, fixture('(return (^ (+ p ' + n + ') (| (<< (>= p ' + n +
        ') 1) (< p ' + n + '))))'));
    const {run} = load(compile(sample, 'signed-boundary'));
    for (const x of [0, n-1, n, n+1, 0xffffffff])
        assert.equal(run(x), (x + n) ^ (x >= n ? 2 : 1));
}
writeFileSync(sample, raw('(call memory-fill p 511 1) (call store8 0 128 448) ' +
    '(return (+ (load8 1 127) (load8 p 0)))'));
assert.equal(load(compile(sample, 'offset')).run(10), 447);
writeFileSync(sample, raw('(return (load8 62 4294967295))'));
assert.throws(() => load(compile(sample, 'offset-trap')).run(0), WebAssembly.RuntimeError);
console.log('signed_boundaries=true exact_memarg=true');

// Checked slice arguments are address/length pairs, including on internal calls.
const slices = load(compile('slices.blade', 'slices'));
const memory = new Uint8Array(slices.memory.buffer);
const end = memory.length;
assert.equal(slices.sum(end, 0), 0);
for (let n = 1; n <= 128; ++n) {
    const base = end - n;
    memory.set(bytes.subarray(0, n), base);
    const i = n >> 1;
    const sum = bytes.subarray(0, n).reduce((a, b) => a + b, 0);
    assert.equal(slices.sum(base, n), sum);
    assert.equal(slices.change(base, n, i, 0x15a), sum - bytes[i] + 0x5a);
    assert.equal(memory[base + i], 0x5a);
}
for (let i = 0; i < 3; ++i) {
    assert.equal(slices.literal(i), 97 + 10 + 34 + 92 + 5 + 65 + i);
    assert.equal(slices.lookup(i), 3 ^ [5, 9, 0xfedcba98][i]);
}
const view = new DataView(memory.buffer);
view.setUint32(71, 0xaabbccdd, true);
assert.equal(slices.word(67, 2, 101, 3, 1) >>> 0, 0xaabbcce0);
assert.equal(view.getUint32(105, true), 0xaabbcce0);
const before = memory.slice();
for (const trap of [() => slices.sum(-1, 0), () => slices.sum(end, 1),
                    () => slices.change(100, 0, 0, 11), () => slices.change(100, 3, 3, 42),
                    () => slices.change(100, 2, -1, 42), () => slices.literal(3),
                    () => slices.lookup(3), () => slices.lookup(0x40000000),
                    () => slices.word(end - 3, 1, 101, 1, 0),
                    () => slices.word(67, 2, 101, 1, 1),
                    () => slices.word(67, 0x40000001, 101, 1, 0)]) {
    assert.throws(trap, WebAssembly.RuntimeError);
    assert.deepEqual(memory, before);
}
const checked = body => fixture(body).replace('(import)', '(import) (meta checked-slices true)');
reject(fixture('(return (len p))').replace('(p u32)', '(p (slice u8))'), 4);
reject(checked('(return (len p))'), 4);
reject(checked('(put "abc" 0 0) (return p)'), 4);
reject(checked('(return (len "' + 'A'.repeat(65537) + '"))'), 4);
reject(checked('(return (len p))').replace('(p u32)', '(p (slice u16))'), 4);
reject(checked('(return (run "a"))').replace('(p u32)', '(p (mut-slice u8))'), 4);
reject(checked('(return p)').replace('checked-slices true', 'checked-slices false'), 4);
console.log('checked_slices=true bounds_traps=11 slice_rejections=7');

// A reference is one address, even alongside a two-slot slice.
const records = load(compile('records.blade', 'records'));
const data = new DataView(records.memory.buffer);
assert.equal(records.update.length, 4);
for (const base of [3, data.byteLength - 12]) {
    data.setUint32(base, 0x55667788, true);
    data.setUint32(base + 4, 0, true);
    let total = 0xffffffff;
    data.setUint32(base + 8, total, true);
    for (let i = 0; i < 64; ++i) {
        data.setUint32(256 + 4*i, words[i], true);
        assert.equal(records.sample(base, 256, i + 1) >>> 0, words[i]);
        total = (total + words[i]) >>> 0;
        assert.equal(records.update(base, 256, i + 1, i + 256), total ^ i);
        assert.equal(data.getUint32(base, true), 0x55667700 + i);
        assert.equal(data.getUint32(base + 4, true), i + 1);
        assert.equal(data.getUint32(base + 8, true), total);
    }
    assert.throws(() => records.sample(base, 256, 64), WebAssembly.RuntimeError);
}
for (const addr of [data.byteLength - 11, -1])
    assert.throws(() => records.update(addr, 256, 64, 1), WebAssembly.RuntimeError);
const record = (layout, body) => fixture(body).replace('(p u32)', '(p (ref T))')
    .replace('(import)', '(import) (struct T ' + layout + ')');
const scalar = '(layout 4 4) (x u32 0)';
writeFileSync(sample, record(scalar, '(set! (field p x) 123) (return (field p x))'));
assert.equal(load(compile(sample, 'field')).run(9), 123);
for (const layout of ['(layout 4 4) (x u32 4)', '(layout 8 4) (x u32 2)',
                      '(layout 8 4) (x u32 0) (x u32 4)', '(layout 8 4) (x u32 0) (y u8 1)',
                      '(layout 8 4) (x u64 0)', '(layout 8 1) (x u32 0)',
                      '(layout 4 4) (inv true) (x u32 0)'])
    reject(record(layout, '(return 1)'), 4);
for (const body of ['(return p.y)', '(return p.x.y)', '(return p)', '(return (at p 0))',
                    '(set! p.y 8) (return 0)', '(return (run p.x))'])
    reject(record(scalar, body), 4);
reject(record(scalar, '(return p.x)').replace('(ref T)', '(ref U)'), 4);
reject(record(scalar, '(return p.x)').replace('(import)', '(import) (struct T ' + scalar + ')'), 4);
reject(record(scalar, '(return (other p))').replace('(import)', '(import) (struct U ' + scalar +
    ') (fn other (params (q (ref U))) u32 ' + prefix + ' (body (return q.x)))'), 4);
console.log('struct_calls=128 struct_traps=4 struct_rejections=16');
