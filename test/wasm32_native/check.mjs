import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {readFileSync, writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {algorithms} from './algorithms.mjs';
import {checkBytes, compile, dir, emit, factory, median, sha256, sizes, target} from './harness.mjs';

const reference = process.argv[3];
assert(process.argv.length <= 4, 'usage: check.mjs [build-dir [reference-dir]]');
const load = (...args) => factory(...args)();
const fixtureFile = name => load(compile(name + '.blade', name));
const compiler = join(dir, 'blade_rel');
console.log(algorithms(compile('../runner/fixtures/targets/algorithms.blade', 'algorithms')));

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
    const u8 = new Uint8Array(exports.memory.buffer), u32 = new Uint32Array(u8.buffer);
    if (name === 'qsort') {
        const inputs = [[], [3], [9,2], [0xffffffff, 5, 0, 5], Array(96).fill(7),
            Array.from({length: 128}, (_, i) => 128-i)];
        for (let n = 1; n <= 1024; n += 17) inputs.push(words.subarray(0, n));
        for (const v of inputs) {
            u32.set([33, ...v, 77], src/4);
            assert.equal(fn(src, 1, 1+v.length), 0);
            assert.deepEqual(u32.slice(src/4, src/4+v.length+2),
                Uint32Array.of(33, ...Uint32Array.from(v).sort(), 77));
            ++count;
        }
    } else if (name === 'byte_scan') {
        u8.set(bytes.subarray(0, 33000), src+3);
        for (const n of [...Array(66).keys(), 255, 1023, 32769]) {
            for (const key of [0, bytes[0], 255, 0x201]) {
                let hits = 0;
                for (let i = 0; i < n; ++i) hits += bytes[i] === (key & 255);
                assert.equal(fn(src+3, n, key), hits); ++count;
            }
        }
    } else if (name === 'sha256') {
        const lengths = [0,1,31,54,55,56,57,63,64,65,119,120,127,128,129,1024,8192,32768];
        for (const msg of [Buffer.from('abc'), ...lengths.map(n => bytes.subarray(0, n))]) {
            u8.fill(0xa5, src-1, src+msg.length+73); u8.set(msg, src);
            u8.fill(0x55, out-1, out+33); u8.fill(0x77, scratch-1, scratch+257);
            // Blade takes caller-owned 64-word scratch; clang uses static scratch.
            assert.equal(fn(src, msg.length, out, scratch), 0);
            checkBytes(u8, src, msg, 'overwrote message');
            assert.equal(u8[src-1], 0xa5); assert.equal(u8[src+msg.length+72], 0xa5);
            assert.equal(u8[out-1], 0x55); assert.equal(u8[out+32], 0x55);
            assert.equal(u8[scratch-1], 0x77); assert.equal(u8[scratch+256], 0x77);
            checkBytes(u8, out, sha256(msg), 'wrong digest');
            ++count;
        }
    } else {
        assert(['dot', 'simd_dot'].includes(name));
        u32.set(words.subarray(0, 5000), src/4); u32.set(words.subarray(5000, 10000), rhs/4);
        for (const n of [...Array(66).keys(), 255, 1027, 4096]) {
            let sum = 0;
            for (let i = 0; i < n; ++i) sum = (sum + Math.imul(words[i], words[5000+i])) | 0;
            assert.equal(fn(src, rhs, n), sum); ++count;
        }
    }
    return count;
}

for (const [name, expected] of Object.entries({fib:25, qsort:67, byte_scan:276, sha256:19, dot:69})) {
    const source = name + '.blade', blob = compile(source, name);
    const end = name === 'fib' ? 0 : 131072;
    const names = end ? [name, 'memory'].sort() : [name];
    const cases = exercise(name, load(blob, names, end));
    assert.equal(cases, expected, name);
    let baseline, median_cli_us;
    if (reference) {
        // External clang -Oz vectorizes scan and dot. Blade emits scalar i32.
        const other = name === 'dot' ? 'simd_dot' : name;
        baseline = readFileSync(join(reference, 'clang_' + other + '.wasm'));
        assert.equal(exercise(other, load(baseline, null, end)), cases);
        const samples = [], dest = join(dir, name + '.wasm');
        for (let j = 0; j < 31; ++j)
            assert.deepEqual(emit(compiler, target(source), dest, {samples}), blob);
        median_cli_us = Math.round(median(samples));
    }
    console.log(JSON.stringify({name, cases, ...sizes(blob, baseline), median_cli_us}));
}

let traps = 0, rejections = 0;
function trap(call, memory) {
    const before = memory?.slice();
    assert.throws(call, WebAssembly.RuntimeError);
    if (memory) assert.deepEqual(memory, before);
    ++traps;
}

// Exercise the generic emitter outside the benchmark source shapes, including
// a body and code section crossing the two-byte LEB size boundary.
const sample = join(dir, 'sample.blade');
function example(name, source, maxBytes = Infinity) {
    writeFileSync(sample, source);
    const bytes = compile(sample, name);
    assert(bytes.length <= maxBytes, name + ' grew');
    return load(bytes);
}
const bounds = '(bounds (stack 4096) (heap 0) (steps 1000000))';
const fixture = body => '(module Test (export run) (import) ' +
    '(contract run (params (p u32)) (returns u32) (uses) ' + bounds + ') ' +
    '(fn run (p) ' + body + '))';
// Keep the local limit independent of duplicate-name rejection.
const locals = n => Array.from({length: n}, (_, i) => '(let x' + i + ' 0)').join(' ');
const wide = '(let (mut x) (type u32 p))' + '(set! x (+ x 1))'.repeat(2500) + '(return x)';
assert.equal(example('wide', fixture(wide)).run(-1), 2499);
const control = example('control', '(module Test (export run reset) (import) ' +
    '(contract run (params (n u32)) (returns u32) (uses) ' + bounds + ') ' +
    '(fn run (n) (if (or (== n 0) (== (/ 7 n) 1)) ' +
    '(body (return (later 0x80000000))) (body (return (later 0xffffffff)))))' +
    '(contract later (params (x u32)) (returns u32) (uses) ' + bounds + ') ' +
    '(fn later (x) (return (^ x 64)))' +
    '(contract reset (params (dst (mut-slice u8))) (returns unit) (uses (write dst)) ' + bounds + ') ' +
    '(fn reset (dst) (set! (at dst 1) 512) (return unit)))');
assert.equal(control.run(0), 0x80000000 ^ 64);
assert.equal(control.run(5), 0x80000000 ^ 64);
assert.equal(control.run(2), -1 ^ 64);
const u8 = new Uint8Array(control.memory.buffer);
u8.fill(3, 0, 4); control.reset(1);
assert.deepEqual([...u8.slice(0, 4)], [3, 3, 0, 3]);
trap(() => control.reset(u8.length), u8);
const captured = example('captured', fixture('(let (mut x) (type u32 p)) (let (mut count) (type u32 0)) ' +
    '(for i 0 x (set! x 0) (set! count (+ count 1))) (return count)'));
assert.equal(captured.run(0), 0);
assert.equal(captured.run(20), 20);
const rejected = join(dir, 'rejected.wasm');
writeFileSync(rejected, 'unchanged');
function reject(source, status = 4, args = [...target(sample), '-o', rejected], reason) {
    writeFileSync(sample, source);
    const p = spawnSync(compiler, args, {encoding: 'utf8'});
    assert.ifError(p.error);
    assert.equal(p.status, status, p.stderr);
    const expected = reason ?? 'error[E' + String(status).padStart(3, '0') + ']:';
    assert(p.stderr.includes(expected), p.stderr);
    assert.equal(readFileSync(rejected, 'utf8'), 'unchanged');
    assert.equal(readFileSync(sample, 'utf8'), source);
    ++rejections;
}
reject('(', 3);
reject(fixture('(return p)'), 1, [...target(sample), '-o', sample]);
reject(fixture('(return p)'), 1, ['build', '--target=unknown', sample, '-o', rejected]);
for (const source of [fixture('(return unknown)'), fixture('(return (run))'),
        fixture('(return 4294967296)'), fixture('(return (at p 0))'), fixture('(let a 1)'),
        fixture('(return p)').replace('(p u32)', '(p u64)'),
        fixture('(return p)').replace('(p u32)', '(p u32) (p u32)').replace('(fn run (p)', '(fn run (p p)'),
        fixture('(return p)').replace('(export run)', '(export run run)'),
        fixture('(set! (at p 0) 0) (return 0)').replace('(p u32)', '(p (slice u8))'),
        fixture('(when true (let x 7)) (return x)'),
        fixture(locals(127) + '(return 1)')]) reject(source);
assert.deepEqual([traps, rejections], [1, 14]);
console.log('stage0_dev_release_equal=true wide_leb=true negative_cases=14');

// Linear operations require an explicit memory ABI and exact operand types.
const linearProgram = body => fixture(body).replace('(import)', '(import) (linear-memory)');
const linear = example('linear', linearProgram('(store32 p 1 0x89abcdef) (memory-copy (+ p 2) (+ p 1) 4) ' +
    '(return (signed-lt (load32 p 2) 0))'));
assert.equal(linear.run(13), 1);
assert.deepEqual([...new Uint8Array(linear.memory.buffer, 14, 5)], [239,239,205,171,137]);
trap(() => linear.run(-1), new Uint8Array(linear.memory.buffer));
for (const source of [fixture('(return (load32 p 0))'),
        linearProgram('(return (load32 p p))'), linearProgram('(return (load32 p 1 2))'),
        linearProgram('(return (load64 p 0))'), linearProgram('(store64 p 0 3) (return 1)'),
        linearProgram('(return (f32-bits (load-v128 p 0)))'), linearProgram('(return (select 1 p))'),
        linearProgram('(return (memory-fill p 0 5))'), linearProgram('(trap p) (return 0)'),
        linearProgram('(return 0)').replace('(linear-memory)', '(linear-memory) (linear-memory)')]) reject(source);
assert.deepEqual([traps, rejections], [2, 24]);
console.log('linear_memory=true typed_rejections=10');

// A forwarded local can cross pushes of other locals, but never a trap,
// memory access, branch, or a set of one of its dependencies.
const forwarded = example('forwarded', linearProgram('(let x (load32 p 0)) (store32 p 4 x) (return (+ x 3))'));
const stored = new DataView(forwarded.memory.buffer);
stored.setUint32(5, 91, true);
assert.equal(forwarded.run(5), 94);
assert.equal(stored.getUint32(9, true), 91);
assert.equal(example('chain', fixture('(let x (+ p 7)) (let y (+ x x)) (return (+ x y))')).run(5), 36);
assert.equal(example('once', fixture('(let x (+ p 7)) (return (- 32768 x))')).run(5), 32756);
// A read can consume any pending set in a straight-line region. Both
// directions of motion must account for intervening writes, even in chains.
const scheduled = example('scheduled', fixture('(let x (+ p 2)) (let y (* x x)) (let z (^ y p)) ' +
    '(set! p (+ p 9)) (return (- (+ p z) (+ x y)))'));
for (const p of [0, 127, 65536, -1]) {
    const x = p+2, y = Math.imul(x, x);
    assert.equal(scheduled.run(p), (p+9+(y^p)-x-y)|0);
}
const reload = example('reload', linearProgram('(let x (load32 p 0)) (let y (+ p 4)) (store32 p 0 y) ' +
    '(return (- (load32 p 0) x))'));
new DataView(reload.memory.buffer).setUint32(5, 91, true);
assert.equal(reload.run(5), 9-91);
const eager = example('eager', fixture('(let x (/ 7 p)) (let y (+ 5 p)) (return (and (!= p 0) (+ x y)))'));
trap(() => eager.run(0));
const guards = example('guards', fixture('(let (mut s) (type u32 0)) (while (and (!= p 0) (and (> (/ 32 p) 1) (> p 0))) ' +
    '(let (mut z) (type u32 0)) (set! z (+ z p)) (set! s (+ s z)) (set! p (- p 1))) (return s)'));
assert.equal(guards.run(0), 0);
assert.equal(guards.run(5), 15);
assert.equal(guards.run(60), 0);
assert.equal(example('normalized', fixture('(let (mut n) (type u32 0)) (while (> p 0) ' +
    '(set! n (+ n 1)) (set! p (- p 1))) (return (!= n 0))')).run(7), 1);
console.log('local_forwarding=true loop_guards=true');

// Reuse the exact guard load across pure stack operations, not across a
// changed address, a write, or an update that is live on the backedge.
const scan = example('guard-load', linearProgram('(let (mut n) (type u32 0)) ' +
    '(while (< (- (load8 p 1) 48) 10) (set! n (+ (* n 10) (- (load8 p 1) 48))) ' +
    '(set! p (+ p 1))) (let (mut z) (type u32 0)) (return (+ n z))'));
const scanBytes = new Uint8Array(scan.memory.buffer);
scanBytes.set([51, 50, 53, 56, 120], 3);
assert.equal(scan.run(2), 3258);
assert.equal(scan.run(6), 0);
assert.throws(() => scan.run(scanBytes.length - 1), WebAssembly.RuntimeError);
for (const [name, op, value] of [
    ['store', '(store32 p 0 15)', 15],
    ['address', '(set! p (+ p 4))', 19],
]) {
    const changed = example('guard-' + name, linearProgram('(while (< (load32 p 0) 12) ' +
        op + ' (return (load32 p 0))) (return 0)'));
    new DataView(changed.memory.buffer).setUint32(4, 19, true);
    assert.equal(changed.run(0), value);
}
assert.equal(example('guard-carried', fixture('(let (mut n) (type u32 0)) (while (!= p 0) ' +
    '(set! n (+ n 1)) (set! p (- p 1))) (return n)')).run(5), 5);

// Splitting a zero assignment must not exceed the local limit or change the
// value carried by a loop. A new outer local must not inherit a dead slot.
assert.equal(example('split', fixture('(let (mut acc) (type u32 p)) (for i 0 3 (let tmp (+ i acc)) ' +
    '(set! acc tmp)) (let old acc) (set! acc 0) (return (+ old acc))')).run(15), 18);
assert.equal(example('full', fixture(locals(126) + '(set! p 0) (return p)')).run(7), 0);

// Compare shifted indices with ordinary wrapping i32 arithmetic, including
// ranges where scaling would wrap the limit or skip a mixed use.
for (const [lo, hi, shift, mixed] of [[0, 23, 3, false], [7, 11, 34, false],
        [1073741821, 1073741825, 2, false], [4, 17, 2, true]]) {
    const use = mixed ? '(+ i (<< i ' +shift+ '))' : '(<< i ' +shift+ ')';
    const stride = example('stride', fixture('(for i ' +lo+ ' ' +hi+ ' (set! p (+ p ' +use+ '))) (return p)'));
    let expected = 123;
    for (let i = lo; i < hi; ++i) expected = (expected + (i << shift) + (mixed ? i : 0))|0;
    assert.equal(stride.run(123), expected);
}
assert.equal(example('mutating', fixture('(for i 0 5 (set! p (+ p (<< i 2))) ' +
    '(set! i (+ i 1))) (return p)')).run(0), 24);
// A local reused in a second iteration may contain a stale nonzero value.
// Keep the reset if the guard, a partial arm, or a loop exit can read it.
function initial(name, body, answer) {
    const src = fixture('(let (mut s) (type u32 0)) (for i 0 2 ' +
        '(let (mut x) (type u32 0)) ' + body + ' (set! s (+ s x))) (return s)');
    assert.equal(example(name, src).run(1), answer);
}
initial('branches', '(if (== i 0) (body (set! x 7)) (body (set! x 2)))', 9);
initial('partial', '(if (== i 0) (body (set! x 7)) (body (set! s (+ s 1))))', 8);
initial('rhs', '(if (== i 0) (body (set! x 7)) (body (set! x (+ x 1))))', 8);
initial('guard', '(if (== x 0) (body (set! x 7)) (body (set! x 2)))', 14);
initial('skipped', '(while (!= p 0) (set! x 7) (set! p 0))', 7);
console.log('fresh_locals=true scaled_induction=true overwritten_initializers=true');

// An assignment can take an index outside {0,1}. In particular, the
// wrapping increment after UINT_MAX enters the loop again at zero.
const changedIndex = example('changed-index', linearProgram(
    '(for i 0 2 (when (== p 0) (set! i 0xffffffff)) (set! p (+ p 1))) (return p)'));
assert.equal(changedIndex.run(0), 3);
assert.equal(changedIndex.run(1), 3);

// Inverting an inner test must retain signedness. A branch to the end
// of the outer arm is not a branch to its else.
let tailCases = 0;
const limits = [0, 1, 63, 64, 0x7fffffff, 0x80000000, 0xfffffffe, 0xffffffff];
for (const [op, test] of [
    ['==', (x, y) => x === y], ['!=', (x, y) => x !== y],
    ['<', (x, y) => x < y], ['<=', (x, y) => x <= y],
    ['>', (x, y) => x > y], ['>=', (x, y) => x >= y],
    ['signed-lt', (x, y) => (x | 0) < (y | 0)],
    ['signed-gt', (x, y) => (x | 0) > (y | 0)],
]) {
    const {run} = example('tail-guard', '(module Test (export run) (import) (linear-memory) ' +
        '(contract run (params (x u32) (y u32) (take u32)) (returns u32) (uses) ' + bounds + ') ' +
        '(fn run (x y take) (let (mut value) (type u32 3)) (if (== take 1)' +
        ' (body (when (' + op + ' x y) (set! value 7)))' +
        ' (body (set! value 11))) (return value)))');
    for (const x of limits) for (const y of limits) {
        assert.equal(run(x, y, 0), 11);
        assert.equal(run(x, y, 1), test(x, y) ? 7 : 3);
        tailCases += 2;
    }
}
assert.equal(tailCases, 1024);
console.log('tail_guard_cases=' + tailCases);

// A conditional add/sub followed by a read may consume a comparison,
// not a raw word. Negating the one-byte -64 immediate needs two bytes.
let conditionalCases = 0;
for (const n of [-65, -64, -63, -1, 0, 1, 63, 64, 65]) {
    for (const [op, delta] of [['+', n], ['-', -n]]) {
        const body = '(set! p (' + op + ' p ' + (n >>> 0) + '))) (return p)';
        const step = example('step', linearProgram('(when (<= p 0x80000000) ' + body));
        const raw = example('raw-step', linearProgram('(when p ' + body));
        for (const p of [0, 1, 2, 0x80000000, 0xffffffff]) {
            assert.equal(step.run(p) >>> 0, (p <= 0x80000000 ? p + delta : p) >>> 0);
            assert.equal(raw.run(p) >>> 0, (p ? p + delta : p) >>> 0);
            conditionalCases += 2;
        }
    }
}
assert.equal(conditionalCases, 180);
console.log('mutated_index_cases=2 conditional_steps=' + conditionalCases);

// Positive SLEB boundaries are one byte wider than their negatives.
for (const n of [64, 8192, 1048576, 134217728]) {
    const {run} = example('signed-boundary', fixture('(return (^ (+ p ' + n + ') (| (<< (>= p ' + n +
        ') 1) (< p ' + n + '))))'));
    for (const x of [0, n-1, n, n+1, 0xffffffff])
        assert.equal(run(x), (x + n) ^ (x >= n ? 2 : 1));
}
assert.equal(example('offset', linearProgram('(memory-fill p 511 1) (store8 0 128 448) ' +
    '(return (+ (load8 1 127) (load8 p 0)))')).run(10), 447);
const offsetTrap = example('offset-trap', linearProgram('(return (load8 62 4294967295))'));
trap(() => offsetTrap.run(0));
console.log('signed_boundaries=true exact_memarg=true');

// Checked slice arguments are address/length pairs, including on internal calls.
const slices = fixtureFile('slices');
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
assert.equal(traps, 4);
for (const call of [() => slices.sum(-1, 0), () => slices.sum(end, 1),
                   () => slices.change(100, 0, 0, 11), () => slices.change(100, 3, 3, 42),
                   () => slices.change(100, 2, -1, 42), () => slices.literal(3),
                   () => slices.lookup(3), () => slices.lookup(0x40000000),
                   () => slices.word(end - 3, 1, 101, 1, 0),
                   () => slices.word(67, 2, 101, 1, 1),
                   () => slices.word(67, 0x40000001, 101, 1, 0)]) {
    trap(call, memory);
}
const checked = body => fixture(body).replace('(import)', '(import) (checked-slices)');
reject(fixture('(return (len p))').replace('(p u32)', '(p (slice u8))'));
reject(checked('(return (len p))'));
reject(checked('(set! (at "abc" 0) 0) (return p)'));
reject(checked('(return (len "' + 'A'.repeat(65537) + '"))'));
reject(checked('(return (len p))').replace('(p u32)', '(p (slice u16))'));
reject(checked('(return (run "a"))').replace('(p u32)', '(p (mut-slice u8))'));
reject(checked('(return p)').replace('(checked-slices)', '(checked-slices) (checked-slices)'));
assert.deepEqual([traps, rejections], [15, 31]);
console.log('checked_slices=true bounds_traps=11 slice_rejections=7');

// A reference is one address, even alongside a two-slot slice.
const records = fixtureFile('records');
const data = new DataView(records.memory.buffer), recordBytes = new Uint8Array(data.buffer);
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
    trap(() => records.sample(base, 256, 64), recordBytes);
}
for (const addr of [data.byteLength - 11, -1])
    trap(() => records.update(addr, 256, 64, 1), recordBytes);
const record = (layout, body) => fixture(body)
    .replace('(p u32)', '(p (mut-ref T))')
    .replace('(uses)', '(uses (write p))')
    .replace('(import)', '(import) (struct T ' + layout + ')');
const scalar = '(layout 4 4) (x u32 0)';
assert.equal(example('field', record(scalar, '(set! p.x 123) (return p.x)')).run(9), 123);
for (const [layout, status, reason] of [
    ['(layout 4 4) (x u32 4)', 6, 'Unproved VC: x'],
    ['(layout 8 4) (x u32 2)', 42],
    ['(layout 8 4) (x u32 0) (x u32 4)', 42],
    ['(layout 8 4) (x u32 0) (y u8 1)', 42],
    ['(layout 8 4) (x u64 0)', 42],
    ['(layout 8 1) (x u32 0)', 42],
    ['(layout 4 4) (inv true) (x u32 0)', 6, 'Unproved VC: struct invariant true'],
]) reject(record(layout, '(return 1)'), status, undefined, reason);
for (const [body, status, reason] of [
    ['(return p.y)', 24], ['(return p.x.y)', 24], ['(return p)', 21],
    ['(return (at p 0))', 20], ['(set! p.y 8) (return 0)', 24],
    ['(return (run p.x))', 54, 'recursive call cycle: run'],
]) reject(record(scalar, body), status, undefined, reason);
reject(record(scalar, '(return p.x)').replace('(mut-ref T)', '(mut-ref U)'), 12);
reject(record(scalar, '(return p.x)').replace('(import)', '(import) (struct T ' + scalar + ')'));
reject(record(scalar, '(return (other p))').replace('(import)', '(import) (struct U ' + scalar +
    ') (contract other (params (q (ref U))) (returns u32) (uses (read q)) ' +
    '(bounds (stack 128) (steps 256))) (fn other (q) (return q.x))'), 21);
assert.deepEqual([traps, rejections], [19, 47]);
console.log('struct_calls=128 struct_traps=4 struct_rejections=16');

const enums = readFileSync(new URL('enums.blade', import.meta.url), 'utf8');
for (const [from, to, code] of [
    ['Set Flip', 'Set Set', 36], ['Set Flip', 'Set Unknown', 23],
    ['Merge 1', 'Merge 0', 36], ['Flip 8', 'Flip 256', 36],
    ['match op', 'match x', 36], ['case _', 'case And', 36],
    ['(case _ (& x bias))', '(case _ (& x bias)) (case And bias)', 36],
    ['Join 0', 'Join 0 u32', 36], ['Flag u8', 'Flag u64', 4],
    ['(import)', '(import) (enum Box u32 (Some 1 u64))', 4],
]) {
    const mutated = enums.replace(from, to);
    assert.notEqual(mutated, enums);
    // Adding the payload makes Op an aggregate with an explicit read effect.
    const changed = from === 'Join 0' ? mutated.replace('(uses)', '(uses (read op))') : mutated;
    for (const backend of ['wasm32', 'arm64']) {
        reject(changed, code, ['build', '--target=' + backend, sample, '-o', rejected]);
    }
}
assert.equal(rejections, 67);
console.log('enum_rejections=20');

const nested = example('nested-enums', '(module Counter (export run) (import) ' +
    '(enum Op u32 (First 4) (Next 8) (Last 16)) (struct State (op Op) (count u32)) ' +
    '(contract take (params (s (mut-ref State))) (returns Op) (uses (write s)) (bounds (stack 512) (steps 4096))) ' +
    '(fn take (s) (set! s.count (+ s.count 1)) s.op) ' +
    '(contract run (params (s (mut-ref State)) (other Op) (n u32)) (returns u32) (uses (write s)) ' +
    '(bounds (stack 1024) (steps 65536))) (fn run (s other n) (let v (match (take s) ' +
    '(case First (match other (case Next n) (case _ Op.Last))) ' +
    '(case (or Next Last) (+ 1 n)))) (+ v s.count)))');
const state = new Uint32Array(nested.memory.buffer, 128, 2);
for (const [op, other, expected] of [[4, 8, 43], [4, 16, 17], [8, 17, 44], [16, 4, 44], [4, 17], [17, 4]]) {
    state.set([op, 0]);
    if (expected === undefined) assert.throws(() => nested.run(128, other, 42), WebAssembly.RuntimeError);
    else assert.equal(nested.run(128, other, 42), expected);
    assert.equal(state[1], 1, 'match must evaluate its scrutinee exactly once');
}

// Keep the original words on the operand stack only when both stores are
// disjoint and a read-only loop preserves the base. Compare the full heap,
// including the partial result when the second update traps.
function writeback(name, offset, step, fault = false) {
    const update = {move: '(set! p (+ p 1))', store: '(store32 p 0 a)',
        fill: '(memory-fill p 47 8)', pure: ''}[step];
    const source = linearProgram(
        '(let (mut a) (type u32 (load32 p 0))) ' +
        '(let (mut b) (type u32 (load32 p ' + offset + '))) ' +
        '(for i 0 3 (set! a (^ a 17)) (set! b (+ b 1)) ' + update + ') ' +
        '(store32 p 0 (+ (load32 p 0) a)) ' +
        '(store32 p ' + offset + ' (' + (fault ? '/' : '^') + ' (load32 p ' + offset + ') b)) ' +
        '(return a)');
    const {run, memory} = example(name, source);
    const data = Buffer.from(memory.buffer);
    if (name === 'forwarded') {
        const image = readFileSync(join(dir, name + '.wasm'));
        assert(image.includes(Buffer.from('200020002800002201200020002800042202', 'hex')));
    }
    for (const start of [0, 1, 65534, 130800]) {
        data.fill(0xa5);
        data.writeUInt32LE(0x89abcdef, start);
        data.writeUInt32LE(fault ? 0xfffffffd : 0x34567890, start + offset);
        const expected = Buffer.from(data);
        let p = start, a = data.readUInt32LE(p), b = data.readUInt32LE(p + offset);
        for (let j = 0; j < 3; ++j) {
            a = (a ^ 17) >>> 0;
            b = (b + 1) >>> 0;
            if (step === 'move') ++p;
            if (step === 'store') expected.writeUInt32LE(a, p);
            if (step === 'fill') expected.fill(47, p, p + 8);
        }
        expected.writeUInt32LE((expected.readUInt32LE(p) + a) >>> 0, p);
        if (fault) {
            assert.throws(() => run(start), WebAssembly.RuntimeError);
        } else {
            expected.writeUInt32LE((expected.readUInt32LE(p + offset) ^ b) >>> 0, p + offset);
            assert.equal(run(start) >>> 0, a);
        }
        assert.deepEqual(data, expected, name);
    }
}
writeback('forwarded', 4, 'pure');
writeback('offset', 20, 'pure');
writeback('wide-offset', 128, 'pure');
writeback('overlap', 2, 'pure');
writeback('loop-base', 4, 'move');
writeback('loop-store', 4, 'store');
writeback('loop-fill', 4, 'fill');
writeback('late-fault', 4, 'pure', true);

// A select treats any nonzero word as true; only comparisons are known
// to produce a multiplier of exactly zero or one.
for (const [op, delta] of [['+', 129], ['-', -129]]) {
    const scaled = example('scaled-select', linearProgram(
        '(return (select (' + op + ' p 129) p (< p 257)))'));
    const truthy = example('truthy', linearProgram(
        '(return (select (' + op + ' p 129) p p))'));
    for (const p of [0, 1, 2, 255, 256, 257, 0x80000000, 0xffffffff]) {
        assert.equal(scaled.run(p) >>> 0, (p < 257 ? p + delta : p) >>> 0);
        assert.equal(truthy.run(p) >>> 0, (p ? p + delta : p) >>> 0);
    }
}
console.log('writeback_cases=32 scaled_choices=32');

// Local tee scheduling cannot move an earlier read past a clobber, a
// changed address, a possible trap, or a branch that skips its first use.
for (const [middle, answer] of [
    ['', 19],
    ['(store32 p 0 99)', 19],
    ['(set! p (+ p 4))', 24],
    ['(set! x 27)', 39],
    ['(when (== p 0) (return 42))', 42],
]) {
    const {run, memory} = example('defer-read', linearProgram(
        '(let (mut x) (type u32 (load32 p 0))) ' + middle + ' (return (+ (load32 p 4) x))'));
    new Uint32Array(memory.buffer).set([7, 12, 17]);
    assert.equal(run(0), answer);
    assert.throws(() => run(131071), WebAssembly.RuntimeError);
}
const firstRead = example('early-fault', linearProgram(
    '(let x (load32 p 0)) (store32 0 0 1) (return (+ (load32 0 4) x))'));
assert.throws(() => firstRead.run(-1), WebAssembly.RuntimeError);
assert.equal(new Uint32Array(firstRead.memory.buffer)[0], 0);
console.log('deferred_read_cases=11');

// Rebuild exports and calls in declaration order. The inlined helper
// has a mutable first argument and conditional zero-initialized locals;
// the caller still needs the original argument after the call.
const joined = example('joined', '(module Test (export run shared) (import) (linear-memory) ' +
    '(contract bump (params (x u32) (y u32)) (returns u32) (uses) ' + bounds + ') ' +
    '(fn bump (x y) (let (mut z) (type u32 0)) (when (& y 1) (set! z 9))' +
    ' (set! x (+ x z)) (when (& y 2) (return (shared x))) (return x))' +
    '(contract shared (params (x u32)) (returns u32) (uses) ' + bounds + ') ' +
    '(fn shared (x) (return (^ x 63)))' +
    '(contract run (params (x u32) (n u32) (base u32)) (returns u32) (uses) ' + bounds + ') ' +
    '(fn run (x n base) (let (mut value) (type u32 0))' +
    ' (while (!= n 0) (set! value (+ value (bump x n))) (set! n (- n 1)))' +
    ' (return (+ base (+ value (shared x))))))', 154);
for (const x of [0, 17, 0x7fffffff, 0xffffffff]) {
    let expected = x ^ 63;
    assert.equal(joined.shared(x), expected);
    for (let n = 0; n < 16; ++n) {
        if (n) expected += (x + (n & 1 ? 9 : 0)) ^ (n & 2 ? 63 : 0);
        assert.equal(joined.run(x, n, 5), (expected + 5) | 0);
    }
}

// Nested calls retain argument order, including side effects and a trap in
// the second argument. The final store must wait for both values.
const calls = example('calls', '(module Test (export run) (import) (linear-memory) ' +
    '(contract first (params (p u32)) (returns u32) (uses) ' + bounds + ') ' +
    '(fn first (p) (store8 0 0 17) (return p))' +
    '(contract second (params (p u32)) (returns u32) (uses) ' + bounds + ') ' +
    '(fn second (p) (store8 0 1 23) (return (load32 p 0)))' +
    '(contract add (params (x u32) (y u32)) (returns u32) (uses) ' + bounds + ') ' +
    '(fn add (x y) (return (+ x y)))' +
    '(contract run (params (p u32)) (returns u32) (uses) ' + bounds + ') ' +
    '(fn run (p) (let value (add (first p) (second p))) (store32 0 4 value) (return 0)))', 86);
const contents = new Uint8Array(calls.memory.buffer);
for (const p of [0, 131068, 131069, 0xffffffff]) {
    contents.fill(0);
    const expected = contents.slice();
    expected.set([17, 23]);
    if (p > 131068) assert.throws(() => calls.run(p), WebAssembly.RuntimeError);
    else {
        assert.equal(calls.run(p), 0);
        new DataView(expected.buffer).setUint32(4, p || 0x1711, true);
    }
    assert.deepEqual(contents, expected);
}
console.log('single_caller_cases=68 single_caller_traps=2');

// Reuse a source read only within a straight-line region. Even an earlier
// assignment of the destination matters if it would overwrite the new tee.
for (const middle of ['', '(set! z 9)', '(store32 0 8 z)', '(set! x (+ x 1))',
        '(when (== y 0) (return z))']) {
    const {run, memory} = example('copy-barrier',
        '(module Test (export run) (import) (linear-memory)' +
        ' (contract run (params (x u32) (y u32) (z u32)) (returns u32) (uses) ' + bounds + ') ' +
        '(fn run (x y z) (store32 0 0 x) ' + middle + ' (set! z x) (store32 0 4 y) (return z)))');
    const data = new Uint32Array(memory.buffer);
    for (const x of limits) {
        for (const y of [0, 1]) {
            const z = x ^ 0xdeadbeef;
            const early = middle.startsWith('(when') && !y;
            const answer = early ? z : x + Number(middle.startsWith('(set! x'));
            data.fill(17);
            assert.equal(run(x, y, z), answer | 0);
            assert.deepEqual(data.slice(0, 4), Uint32Array.of(x, early ? 17 : y,
                middle.startsWith('(store32') ? z : 17, 17));
        }
    }
}
console.log('copy_barriers=80');

// A deferred computation must not move a possible trap beyond the store.
// A retained value must not hide a change to its inputs, even for a load
// using both a base and a mutable index.
for (const op of ['/', '%']) {
    const {run, memory} = example('unsafe-divisor', linearProgram(
        '(let x (' + op + ' p (- p 3))) (store32 0 0 19) (return (- (load32 0 0) x))'), 74);
    const data = new Uint32Array(memory.buffer);
    data[0] = 42;
    assert.throws(() => run(3), WebAssembly.RuntimeError);
    assert.equal(data[0], 42);
    assert.equal(run(5), op === '/' ? 17 : 18);
    assert.equal(data[0], 19);
}
const address = example('index-change', linearProgram(
    '(let (mut i) (type u32 (load32 p 0))) (let x (load32 (+ p (<< i 2)) 0)) ' +
    '(set! i (+ i 1)) (store32 p 0 i) (return (- (load32 (+ p (<< i 2)) 0) x))'));
const cells = new Uint32Array(address.memory.buffer);
cells.set([1, 7, 29]);
assert.equal(address.run(0), 22);
assert.equal(cells[0], 2);
cells[0] = cells.length;
assert.throws(() => address.run(0), WebAssembly.RuntimeError);
assert.equal(cells[0], cells.length);
cells[0] = cells.length - 1;
assert.throws(() => address.run(0), WebAssembly.RuntimeError);
assert.equal(cells[0], cells.length);
console.log('value_barriers=7');

// Only a right-hand operand one word below the top needs a reversed
// comparison. An extra live word or a conditional update precludes it.
for (const [name, expr, expected] of [
    ['left', '(< key (load32 p 4))', (x, y) => x < y],
    ['right', '(< (load32 p 4) key)', (x, y) => y < x],
    ['deep', '(- 17 (< (load32 p 4) key))', (x, y) => 17 - (y < x)],
    ['difference', '(< (- (load32 p 4) key) 17)', (x, y) => ((y - x) >>> 0) < 17],
    ['updated', '(< (load32 p 4) key)', (x, y) => y < (y ? 7 : x)],
]) {
    const change = name === 'updated' ? '(when (load32 p 4) (set! key 7)) ' : '';
    const {run, memory} = example('order-' + name, linearProgram(
        '(let (mut key) (type u32 (load32 p 0))) (store32 p 0 13) ' + change + '(return ' + expr + ')'));
    const data = new Uint32Array(memory.buffer);
    for (const x of [0, 7, 17, 0x80000000, 0xffffffff]) for (const y of [0, 1, 7, 17, 0xffffffff]) {
        data.set([x, y]);
        assert.equal(run(0), Number(expected(x, y)), name);
        assert.deepEqual(data.slice(0, 2), Uint32Array.of(13, y));
    }
}
console.log('comparison_barriers=125');

// The first and last values here are compared, not added. Forward the
// original loads across a read-only loop, never across a write or overlap.
const compared = (offset, inside = '') => linearProgram(
    '(let (mut a) (type u32 (load32 p 0))) (let (mut b) (type u32 (load32 p ' + offset + '))) ' +
    '(for i 0 4 (set! a (+ a 1)) (set! b (- b 1)) ' + inside + ') ' +
    '(store32 p 0 (< (load32 p 0) a)) (store32 p ' + offset + ' (signed-gt (load32 p ' + offset +
    ') b)) (return (^ a b))');
let compareRuns = 0;
for (const [name, offset, store] of [['words', 4, false], ['alias', 2, false], ['write', 4, true]]) {
    const code = compared(offset, store ? '(store32 p 0 i)' : '');
    const {run, memory} = example('compare-' + name, code, name === 'words' ? 115 : Infinity);
    const data = Buffer.from(memory.buffer);
    for (const x of [0, 1, 0x7fffffff, 0x80000000, 0xffffffff]) {
        for (const y of [0, 4, 0x7fffffff, 0x80000000, 0xffffffff]) {
            data.fill(0xa5);
            data.writeUInt32LE(x, 7);
            data.writeUInt32LE(y, 7 + offset);
            const expected = Buffer.from(data);
            const a = (data.readUInt32LE(7) + 4) >>> 0;
            const b = (y - 4) | 0;
            if (store) expected.writeUInt32LE(3, 7);
            expected.writeUInt32LE(Number(expected.readUInt32LE(7) < a), 7);
            expected.writeUInt32LE(Number(expected.readInt32LE(7 + offset) > b), 7 + offset);
            assert.equal(run(7), a ^ b, name);
            assert.deepEqual(data, expected, name);
            ++compareRuns;
        }
    }
    // Fault on the second read. The first result must not have been stored.
    const before = Buffer.from(data);
    assert.throws(() => run(data.length - 4), WebAssembly.RuntimeError);
    assert.deepEqual(data, before, name);
}
assert.equal(compareRuns, 75);
console.log('forwarded_comparisons=75 second_load_faults=3');

// A caller and its inlined callee can together cross the 64-bit read mask.
// A collision may retain an extra tee but must not discard a live one.
const bindings = n => Array.from({length: n}, (_, i) => '(let v' + i + ' 1)').join(' ');
for (const [count, limit] of [[30, 256], [31, 259], [32, 264], [60, 348]]) {
    const source = '(module Wide (export run) (import) (linear-memory) ' +
        '(contract inner (params (p u32)) (returns u32) (uses) ' + bounds + ') ' +
        '(fn inner (p) ' + bindings(31) +
        ' (let x (load32 p 0)) (store32 p 0 13) (return (+ (+ x p) x))) ' +
        '(contract run (params (p u32)) (returns u32) (uses) ' + bounds + ') ' +
        '(fn run (p) ' + bindings(count) + ' (return (inner p))))';
    const {run, memory} = example('live-' + count, source, limit);
    const data = Buffer.from(memory.buffer);
    for (const x of [0, 1, 13, 0x7fffffff, 0x80000000, 0xffffffff]) {
        data.writeUInt32LE(x, 5);
        assert.equal(run(5), (2*x + 5) | 0);
        assert.equal(data.readUInt32LE(5), 13);
    }
}
console.log('wide_live_tees=24');

// These calls are inlineable, not movable. The load still sees the old
// word, and a fault in the helper must leave the later store invisible.
let lateBarriers = 0;
for (const [name, expr, value] of [
    ['alias', '(load32 x 0)', (old, n) => old],
    ['division', '(/ x y)', (old, n) => n ? Math.floor(13 / n) : undefined],
    ['remainder', '(% x y)', (old, n) => n ? 13 % n : undefined],
]) {
    const source = '(module Inline (export run) (import) (linear-memory) ' +
        '(contract mix (params (x u32) (y u32)) (returns u32) (uses) ' + bounds + ') ' +
        '(fn mix (x y) (return ' + expr + ')) ' +
        '(contract run (params (p u32) (n u32)) (returns u32) (uses) ' + bounds + ') ' +
        '(fn run (p n) (let key (mix p n)) ' +
        '(store32 p 0 n) (return (- (load32 p 0) key))))';
    const {run, memory} = example('late-' + name, source);
    const data = Buffer.from(memory.buffer);
    for (const old of [0, 0x80000000, 0xffffffff]) for (const n of [0, 1, 7, 0xffffffff]) {
        data.writeUInt32LE(old, 13);
        const key = value(old, n);
        if (key === undefined) {
            assert.throws(() => run(13, n), WebAssembly.RuntimeError);
            assert.equal(data.readUInt32LE(13), old);
        } else {
            assert.equal(run(13, n), (n - key) | 0);
            assert.equal(data.readUInt32LE(13), n);
        }
        ++lateBarriers;
    }
}
assert.equal(lateBarriers, 36);
console.log('late_barriers=36');

// A parameter cannot be loaned to a local before an unconditional first
// write. A later read, write, or back edge can also keep the old slot live.
{
    const inputs = [0, 1, 3, 26, 27, 0x7fffffff, 0x80000000, 0xffffffff];
    for (const [name, body, answer] of [
        ['initial-zero', '(let (mut x) (type u32)) (return (- p x))', p => p],
        ['skipped-set', '(let (mut x) (type u32)) (when (== p 3) (set! x 5)) (return (+ x x))',
            p => p === 3 ? 10 : 0],
        ['later-read', '(let x (+ p 5)) (when (< x 32) (return (^ p x))) (return (^ x 17))',
            p => (p + 5) ^ (((p + 5) >>> 0) < 32 ? p : 17)],
        ['later-write', '(let x (+ p 5)) (set! p 17) (return (- p x))', p => 12 - p],
        ['loop-input', '(while (< (load32 0 0) 3) (let key (+ p 5)) ' +
            '(store32 0 0 (+ (load32 0 0) 1)) (store32 4 0 (^ key (+ key 11)))) (return (load32 4 0))',
            p => (p + 5) ^ (p + 16)],
    ]) {
        const {run, memory} = example('slots-' + name, linearProgram(body));
        for (const p of inputs) {
            new Uint32Array(memory.buffer, 0, 2).fill(0);
            assert.equal(run(p), answer(p) | 0, name);
        }
    }
    // Moving the first local to p must leave space for a distinct y.
    const {run, memory} = example('slots-shift', linearProgram(
        '(let x (+ p 7)) (let y (* x 3)) (let ignored (load32 0 0)) ' +
        '(store32 4 0 (- y x)) (return (^ x y))'), 82);
    for (const p of inputs) {
        const x = p + 7, y = Math.imul(x, 3);
        assert.equal(run(p), x ^ y);
        assert.equal(new Int32Array(memory.buffer)[1], (y - x) | 0);
    }
}
console.log('parameter_lifetimes=48');
