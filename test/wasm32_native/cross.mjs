// Compare complete outputs, not exit codes or a digest of the prefix words.
import assert from 'node:assert/strict';
import {execFileSync, spawnSync} from 'node:child_process';
import {existsSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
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

function portable(source, name, slices = false, linear = slices) {
    const arm = join(dir, name + '-arm64');
    const args = ['build', '--target=arm64', source];
    const stage0 = emit(join(dir, 'blade0'), args, arm);
    assert.deepEqual(emit(join(dir, 'blade1'), args, arm), stage0, name + ': ARM64 dev');
    assert.deepEqual(emit(compiler, args, arm), stage0, name + ': ARM64 release');
    const host = arm + '.host';
    rmSync(host, {force: true});
    execFileSync(simulator, slices ? [arm, host, '--slices'] : [arm, host]);
    const blob = compile(source, name);
    const exports = factory(blob, linear ? ['memory', 'run'] : ['run'])();
    return {host, ...exports, bytes: blob.length};
}

function scalarTargets(name, main) {
    const source = fixture(name + '.blade');
    const files = [source, fixture('native/' + main + '_main.blade')];
    const audited = join(dir, name + '-native');
    execFileSync(compiler, ['audit', ...files]);
    emit(compiler, ['build', '--nonfunc', ...files], audited);
    execFileSync(compiler, ['verify', audited]);
    return {audited, ...portable(source, name)};
}

const scalar = scalarTargets('enums', 'enum');
assert(scalar.bytes <= 131, 'scalar matches grew');
const wire = (...words) => Buffer.from(Uint32Array.from(words).buffer);
let values = 0, invalid = 0;
function match(x, op, flag, answer) {
    const bad = answer === undefined;
    const expected = bad ? Buffer.alloc(0) : wire(answer);
    compare(scalar.audited, wire(x, op, flag), expected, bad ? 255 : 0);
    compare(scalar.host, wire(x, op, flag, 0, 0, 0), expected, bad ? 65 : 0);
    if (bad) {
        assert.throws(() => scalar.run(x, op, flag), WebAssembly.RuntimeError);
        ++invalid;
    } else {
        assert.equal(scalar.run(x, op, flag), answer);
        ++values;
    }
}
for (const x of [0, 1, 4, 11, 65535]) {
    for (const flag of [2, 7, 8]) {
        const bias = flag === 2 ? 5 : 1;
        for (const op of [0, 1]) match(x, op, flag, x | bias);
        for (const op of [5, 64]) match(x, op, flag, x ^ bias);
        for (const op of [0x80000000, 0xffffffff]) match(x, op, flag, x & bias);
    }
}
for (const flag of [0, 1, 3, 6, 9, 255]) match(42, 1, flag);
for (const op of [2, 4, 6, 63, 65, 0x7fffffff, 0x80000001, 0xfffffffe]) match(42, op, 8);
assert.deepEqual([values, invalid], [90, 14]);
console.log(JSON.stringify({enum_cases: values, invalid_tag_traps: invalid, bytes: scalar.bytes}));

function wordsExpected(x, y, z) {
    let tag = z & 255, word = x;
    const entries = [];
    for (let i = 0; i < 4; ++i) {
        entries.push((word | y) ^ tag);
        word = (z >>> 1) ^ (x | i);
        tag = (i ^ x) & 255;
    }
    return entries.reduce((acc, v) => v ^ (acc >>> 3), (entries[1] | word) ^ (y & 255)) >>> 0;
}

function bytesExpected(x, y, z) {
    let prior = z;
    for (let i = 0; i < 5; ++i) {
        const value = (x ^ i ^ (i === 1 ? y : 0)) & 255;
        prior = (prior >>> 1) ^ value;
    }
    return prior ^ 5;
}

for (const [name, oracle, limit] of [['flat', wordsExpected, 285], ['flat_bytes', bytesExpected, 311]]) {
    const {audited, host, run, bytes} = scalarTargets(name, name);
    assert(bytes <= limit, name + ' grew');
    let cases = 0;
    for (const x of [0, 11, 255, 65535]) {
        for (const y of [0, 1, 0x80000000, 0xabcdef]) {
            for (const z of [0, 1, 3, 255, 256, 0xffffffff]) {
                const answer = oracle(x, y, z);
                const expected = wire(answer);
                compare(audited, wire(x, y, z), expected);
                compare(host, wire(x, y, z, 0, 0, 0), expected);
                assert.equal(run(x, y, z) >>> 0, answer);
                ++cases;
            }
        }
    }
    assert.equal(cases, 96);
    console.log(JSON.stringify({name, cases, bytes}));
}

// An external caller need not respect the source precondition. Do not let
// an out-of-range selector silently pick a register or discard a write.
const file = join(dir, 'flat-control.blade');
const source = readFileSync(fixture('flat.blade'), 'utf8');
for (const [kind, before, after] of [
    ['read', '(at values 1)', '(at values y)'],
    ['write', '(at values i)', '(at values y)'],
]) {
    const guarded = source.replace('(ensures', '(requires (< y 4)) (ensures').replace(before, after);
    assert(guarded.includes('(requires (< y 4))') && guarded.includes(after));
    writeFileSync(file, guarded);
    const {host, run} = portable(file, 'bad-' + kind);
    for (const y of [4, 0x80000000, 0xffffffff]) {
        compare(host, wire(11, y, 7, 0, 0, 0), Buffer.alloc(0), 65);
        assert.throws(() => run(11, y, 7), WebAssembly.RuntimeError);
    }
}

const bad = join(dir, 'rejected-aggregate');
function rejectPortable(changed, status, armStatus = status) {
    let checked = 0;
    writeFileSync(file, changed);
    for (const target of ['arm64', 'wasm32']) {
        rmSync(bad, {force: true});
        const p = spawnSync(compiler, ['build', '--target=' + target, file, '-o', bad]);
        assert.ifError(p.error);
        assert.equal(p.status, target === 'arm64' ? armStatus : status, p.stderr.toString());
        if (p.status === 24) assert.match(p.stderr.toString(), /returned slice may outlive its backing storage/);
        assert(!existsSync(bad));
        ++checked;
    }
    return checked;
}

let rejections = 0;
for (const [before, after, status] of [
    ['(at values 1)', '(at values 4)', 6],
    ['(array u32 4)', '(array u32 126)', 4],
    ['(contract mix', '(struct Nested (lane Lane)) (contract mix', 4],
    ['(contract mix (params (lane Lane)', '(struct Other (tag u8) (word u32)) (contract mix (params (lane Other)', 21],
]) {
    const changed = source.replaceAll(before, after);
    assert.notEqual(changed, source);
    rejections += rejectPortable(changed, status);
}
console.log(JSON.stringify({aggregate_rejections: rejections, aggregate_bounds_traps: 6}));

// The checked targets carry bytes in word lanes. Compare the full result
// so a lost wrap before a shift, comparison or widening stays observable.
{
    const widen = '(contract widen (params (v u8)) (returns u32) (uses) ' +
        '(bounds (stack 128) (steps 128))) (fn widen (v) (u32 v))';
    const narrow = '(contract narrow (params (v u32)) (returns u8) (uses) ' +
        '(bounds (stack 128) (steps 128))) (fn narrow (v) v)';
    const cases = [
        ['add', '(u32 (+ (u8 x) (u8 y)))', 2],
        ['subtract', '(u32 (- (u8 y) (u8 x)))', 4],
        ['multiply', '(u32 (* (u8 x) (u8 x)))', 1],
        ['left', '(u32 (<< (u8 x) 1))', 254],
        ['right', '(u32 (>> (+ (u8 x) 1) 1))', 0],
        ['divide', '(u32 (/ (+ (u8 x) (u8 y)) 2))', 1],
        ['remainder', '(u32 (% (+ (u8 x) (u8 y)) 3))', 2],
        ['compare', '(u32 (== (+ 1 (u8 x)) 0))', 1],
        ['local', '(let a (+ (u8 x) 3)) (u32 a)', 2],
        ['init', '(let a (type u8 (+ x y))) (u32 a)', 2],
        ['update', '(mut a (u8 0)) (set! a (+ x y)) (u32 a)', 2],
        ['typed', '(mut a (type u8 0)) (set! a (+ x y)) (u32 a)', 2],
        ['argument', '(widen (+ x y))', 2, widen],
        ['return', '(u32 (narrow (+ x y)))', 2, narrow],
        ['branch', '(return (u32 (if (== z 1) (body (let a (type u8 (+ x y))) a) (u8 x))))', 2],
        ['word', '(+ x y)', 258],
        ['if', '(return (if (== z 0) (+ x y) (/ x z)))', 258],
    ];
    const source = (body, helper = '') => `(module FlatBytes
  (pure)
  (export run)
  (import)
  ${helper}
  (contract run (params (x u32) (y u32) (z u32)) (returns u32) (uses)
    (bounds (stack 1024) (steps 4096)))
  (fn run (x y z) ${body}))`;
    const file = join(dir, 'checked-byte.blade');
    const driver = fixture('native/flat_bytes_main.blade');
    for (const [tag, body, expected, helper] of cases) {
        writeFileSync(file, source(body, helper));
        const native = join(dir, 'checked-' + tag + '-x64');
        emit(compiler, ['build', '--nonfunc', file, driver], native);
        execFileSync(compiler, ['verify', native]);
        const {host, run} = portable(file, 'checked-' + tag);
        // With z = 0 the untaken arm would divide by zero.
        for (const [z, answer] of tag === 'if' ? [[0, expected], [3, 85]] : [[1, expected]]) {
            compare(native, wire(255, 3, z), wire(answer));
            compare(host, wire(255, 3, z, 0, 0, 0), wire(answer));
            assert.equal(run(255, 3, z) >>> 0, answer, tag);
        }
    }
    rejectPortable(source('(return (if (== z 0) x))'), 3, 7);
    // A strict contract must still reject unproved arithmetic.
    rejectPortable(source('(u32 (+ (u8 x) (u8 y)))').replace(
        '(steps 4096))', '(steps 4096)) (ensures (<= result 255))'), 6);
    console.log(JSON.stringify({checked_byte_cases: cases.length - 1, checked_if_arms: 2}));
}

// Build Packet through its constructors in the native adapter; only integer
// arrays support byte views. ARM and WebAssembly still receive the raw tag.
const taggedFile = fixture('payloads.blade');
const tagged = readFileSync(taggedFile, 'utf8');
const nativeSource = join(dir, 'payloads-main.blade');
const nativeTagged = join(dir, 'payloads-native');
writeFileSync(nativeSource, tagged.trimEnd().slice(0, -1).replace('(export run)', '(export main)') +
`
  (contract main (params) (returns u64)
    (uses linux)
    (bounds (stack 4096) (steps 262144))
    (ensures (<= result 2)))
  (fn main ()
    (let (mut args) (type (array u32 3)))
    (when (!= (read 0 (view-as u8 args)) 12) (return 1))
    (let tag (at args 0))
    (let y (at args 1))
    (let z (at args 2))
    (let (mut pair) (type (array u32 2)))
    (set! (at pair 0) y)
    (set! (at pair 1) z)
    (let (mut p) (type Packet (Empty)))
    (cond
      (on (== tag 1) (body (set! p (Word y))))
      (on (== tag 4) (body (set! p (Both (Pair y z)))))
      (on (== tag 7) (body (set! p (Bytes pair))))
      (on (== tag 8) (body (set! p (Index y))))
      (on (== tag 9) (body (set! p (Bad))))
      (on (== tag 10) (body (set! p (Small (Header (u8 y) z)))))
      (on (== tag 12) (body (set! p (Tiny (u8 y)))))
      (on (== tag 0x40000000) (body (set! p (Other))))
      (body (assert (== tag 0))))
    (let (mut result) (type (array u32 1)))
    (set! (at result 0) (run p))
    (when (!= (write 1 (view-as u8 result)) 4) (return 2)) 0))`);
execFileSync(compiler, ['audit', nativeSource]);
emit(compiler, ['build', '--nonfunc', nativeSource], nativeTagged);
execFileSync(compiler, ['verify', nativeTagged]);
const packet = {audited: nativeTagged, ...portable(taggedFile, 'payloads')};
const box = scalarTargets('box', 'box');
assert(packet.bytes <= 657 && box.bytes <= 467, 'payload code grew');
let payloadCases = 0, payloadTraps = 0, payloadRejections = 0;
function checkPayload({audited, host, run}, x, y, z, answer) {
    const trap = answer === undefined;
    const expected = trap ? Buffer.alloc(0) : wire(answer);
    compare(audited, wire(x, y, z), expected, trap ? 255 : 0);
    compare(host, wire(x, y, z, 0, 0, 0), expected, trap ? 65 : 0);
    if (trap) {
        assert.throws(() => run(x, y, z), WebAssembly.RuntimeError);
        ++payloadTraps;
    } else {
        assert.equal(run(x, y, z) >>> 0, answer >>> 0);
        ++payloadCases;
    }
}
for (const y of edges) {
    for (const z of edges) {
        for (const x of [0, 1, 2, 3]) {
            const bias = x === 1 ? z & 255 : x === 2 ? Number(y < z) : 5;
            checkPayload(box, x, y, z, (y ^ bias) ^ (x === 3 ? z : y & 255) ^ x);
        }
        checkPayload(packet, 0, y, z, 4);
        checkPayload(packet, 1, y, z, (y ^ 17) ^ (y | 11));
        checkPayload(packet, 4, y, z, (y ^ (z >>> 1)) ^ z);
        checkPayload(packet, 7, y, z, y ^ z ^ 2 ^ 7);
        checkPayload(packet, 8, y, z, [0, 215][y]);
        checkPayload(packet, 9, y, z); // valid unit tag; invalid Word projection
        checkPayload(packet, 10, y, z, (y & 255) ^ z ^ 7);
        checkPayload(packet, 12, y, z, (y & 255) ^ 7);
        checkPayload(packet, 0x40000000, y, z, 20);
    }
}
// Check the complete low-byte tag range, including every hole caught by
// wildcard matching, plus two values immediately below the upper tag.
for (const tag of [...Array(256).keys(), 0x3ffffffe, 0x3fffffff]) {
    if (![0, 1, 4, 7, 8, 9, 10, 12].includes(tag)) checkPayload(packet, tag, 13, 27);
}
for (const [before, after, status] of [
    ['(payload p Word)', '(payload p Empty)', 36],
    ['(payload p Word)', '(payload p Missing)', 23],
    ['(contract fold', '(struct Nested (wrap Packet)) (contract fold', 4],
    ['(contract fold', '(enum Nested u32 (Wrap 1 Packet)) (contract fold', 42],
    ['(contract fold', '(enum Huge u32 (Big 1 u64)) (contract fold', 4],
    ['(contract fold', '(enum Ptr u32 (Ref 1 (ref Pair))) (contract fold', 42],
    ['(case Bad', '(case Empty', 36],
    ['(Pair (payload p Word) 11)', '13', 21],
    ['(case _ 19)', '(case (Other n) n)', 36],
    ['(at (payload p Bytes) 0)', '(at (payload p Bytes) 2)', 4],
    ['(Other 0x40000000)', '(Other 4)', 42],
    ['(Word pair.right)', '(Word)', 34],
    ['(Word pair.right)', '(Empty 1)', 34],
]) {
    const changed = tagged.replace(before, after);
    assert.notEqual(changed, tagged);
    payloadRejections += rejectPortable(changed, status);
}
assert.deepEqual([payloadCases, payloadTraps, payloadRejections], [720, 362, 26]);
console.log(JSON.stringify({payloadCases, payloadTraps, payloadRejections,
    boxBytes: box.bytes, packetBytes: packet.bytes}));

let windowCases = 0, windowTraps = 0, windowRejections = 0;
function probeWindows(name, limit, exe, source = fixture(name + '.blade')) {
    const {host, run, memory, bytes} = portable(source, name, true);
    assert(bytes <= limit, name + ' grew');
    const heap = Buffer.from(memory.buffer);
    return (input, n, capacity, output, answer, status = 67) => {
        const fault = answer === undefined;
        const expected = fault ? Buffer.alloc(0) : Buffer.concat([wire(answer), output]);
        if (exe) compare(exe, input, expected, fault ? 255 : 0);
        const header = wire(src, n, dst, input.length, dst, output.length, capacity);
        compare(host, Buffer.concat([header, input]), expected, fault ? status : 0);

        input.copy(heap, src);
        heap.fill(0, dst, dst + output.length);
        const after = Buffer.from(heap);
        output.copy(after, dst);
        if (fault) {
            assert.throws(() => run(src, n, dst, capacity), WebAssembly.RuntimeError);
            ++windowTraps;
        } else {
            assert.equal(run(src, n, dst, capacity) >>> 0, answer);
            ++windowCases;
        }
        // No scratch memory, even when a later access traps after some effects.
        assert.deepEqual(heap, after);
    };
}

const windows = fixture('windows.blade'), windowsExe = join(dir, 'windows-native');
emit(compiler, ['build', '--nonfunc', windows, fixture('native/windows_main.blade')], windowsExe);
execFileSync(compiler, ['verify', windowsExe]);
const probeWords = probeWindows('windows', 652, windowsExe);
const lanes = edges.concat([...edges].reverse());
function testWindow(start, count, offset, i, probe = probeWords) {
    const input = wire(start, count, offset, i, ...lanes);
    const output = Buffer.alloc(64);
    let answer;
    if (start + count <= 16 && offset + count <= 16 && (count ? i < count : i === 0)) {
        answer = 0;
        if (count) {
            const value = (lanes[start + i] ^ count) >>> 0;
            output.writeUInt32LE(value, 4 * (offset + i));
            answer = (value | 1) >>> 0;
        }
    }
    probe(input, 20, 16, output, answer);
}
for (const count of [0, 1, 2, 3, 7, 8, 15, 16]) {
    for (const start of new Set([0, 16 - count, 17 - count])) {
        for (const offset of new Set([0, 16 - count, 17 - count])) {
            for (const i of new Set([0, Math.max(0, count - 1), count])) testWindow(start, count, offset, i);
        }
    }
}
for (const high of [0x80000000, 0xffffffff]) {
    testWindow(high, 1, 0, 0);
    testWindow(1, high, 1, 0);
    testWindow(0, 1, high, 0);
    testWindow(0, 1, 0, high);
    testWindow(16, 0, 16, high);
}

// A base check must evaluate both bounds exactly once, left to right. The
// third marker is the RHS: only execute it after checking the destination.
const probeBytes = probeWindows('byte_windows', 451);
for (const n of [0, 1, 2, 3, 4]) {
    for (const capacity of [1, 2, 3]) {
        const output = Buffer.alloc(3);
        output[0] = n >= 3 && capacity === 3 ? 27 : 6;
        const valid = n === 4 && capacity === 3;
        if (valid) output[2] = 116;
        probeBytes(Buffer.from('test'), n, capacity, output, valid ? 116 ^ 66 : undefined);
    }
}

// Record windows use the declared stride, not the field width. A bad enum
// tag in the selected record must still trap before updating its destination.
const probeRecords = probeWindows('record_windows', 349);
for (const flag of [2, 5, 0, 6]) {
    for (const value of [99, 0x80000000]) {
        const input = wire(0, 0, 0, flag, value, 7);
        const answer = flag === 2 ? value - 7 : flag === 5 ? value + 7 : undefined;
        probeRecords(input, 2, 2, wire(0, 0, 0, 0, answer, 0), answer, 65);
        probeRecords(input, 1, 2, Buffer.alloc(24));
        if (answer !== undefined) probeRecords(input, 2, 1, Buffer.alloc(24));
    }
}

const wordSource = readFileSync(windows, 'utf8');
for (const [before, after, armStatus] of [
    ['(window data 0 count)', '(window data 0)'],
    ['(window data 0 count)', '(window data 0 count 0)'],
    ['(window data 0 count)', '(window start 0 count)'],
    ['(window data 0 count)', '(window data src count)'],
    ['(window data 0 count)', '(window data 0 dst)'],
    ['(window data 0 count)', '(window "abc" 0 count)'],
    ['(window dst sink', '(window data sink'],
    ['(window dst 0', '(window src 0'],
    ['(checked-slices)', '', 7],
]) {
    const changed = wordSource.replace(before, after);
    assert.notEqual(changed, wordSource);
    windowRejections += rejectPortable(changed, 4, armStatus);
}
assert.deepEqual([windowCases, windowTraps, windowRejections], [55, 164, 18]);
console.log(JSON.stringify({windowCases, windowTraps, windowRejections}));

// Both targets return the same two words, including through a nested call
// with a live prefix. An invalid projection must still trap at the caller.
const handoff = scalarTargets('handoff', 'handoff');
assert(handoff.bytes <= 372, 'paired matches grew');
const priorCases = payloadCases + windowCases, priorTraps = payloadTraps + windowTraps;
for (const x of edges) {
    for (const y of edges) {
        for (let mode = 0; mode < 8; ++mode) {
            const [a, b] = mode & 1 ? [y, x] : [x, y];
            const [left, right, value] = mode & 2 ? [b ^ 7, a, b >>> 1] : [a ^ 17, b, 5];
            const answer = mode & 4 ? (mode & 2 ? left ^ b : undefined) : left ^ value ^ right;
            checkPayload(handoff, mode, x, y, answer);
        }
    }
}

const cutFile = fixture('returned_windows.blade'), cutExe = join(dir, 'cut-native');
emit(compiler, ['build', '--nonfunc', cutFile, fixture('native/returned_windows_main.blade')], cutExe);
execFileSync(compiler, ['verify', cutExe]);
const probeCuts = probeWindows('returned_windows', 513, cutExe);
for (const count of [0, 1, 7, 16]) {
    for (const start of [0, 16 - count, 17 - count, 0xffffffff]) {
        for (const dst of [0, 16 - count, 17 - count]) {
            for (const index of [0, Math.max(0, count - 1), count, 0x80000000])
                testWindow(start, count, dst, index, probeCuts);
        }
    }
}
const pairs = readFileSync(fixture('handoff.blade'), 'utf8');
const cuts = readFileSync(cutFile, 'utf8');
const wide = '(enum Wide u32 (Many 1 Pair)) ' +
    '(contract broad (params (n Pair)) (returns Wide) (uses (read n)) (bounds (stack 128) (steps 256))) ' +
    '(fn broad (n) (Many n)) ';
// Exporting carry requires declaring access to its aggregate argument.
const exportable = pairs.replace('(item Choice)) (returns Choice)',
    '(item Choice)) (returns Choice) (uses (read item))');
assert.notEqual(exportable, pairs);
let pairRejections = 0;
for (const [text, before, after, status, armStatus] of [
    [exportable, '(export run)', '(export run carry)', 4, 7],
    [pairs, '(contract flip', wide + '(contract flip', 4],
    [pairs, '(Pair p.second p.first)', '(Plain)', 21],
    [pairs, '(Item p.second)', '(Pair p.second p.first)', 21],
    [pairs, '(choose pair mode) Item', '(choose pair mode) Plain', 36],
    [cuts, '(export run)', '(export run target)', 4, 7],
    [cuts, '(checked-slices)', '', 4, 7],
    [cuts, '(returns (slice u32))', '(returns (mut-slice u32))', 4],
    [cuts, '(returns (slice u32))', '(returns (slice u8))', 4],
    [cuts, '(span data 0 count)', '(span data 0)', 4],
    [cuts, '(target dst sink', '(span dst sink', 4],
    [cuts, '(window src start count)', 'start', 4],
]) {
    const changed = text.replace(before, after);
    assert.notEqual(changed, text);
    pairRejections += rejectPortable(changed, status, armStatus);
}
const pairCases = payloadCases + windowCases - priorCases, pairTraps = payloadTraps + windowTraps - priorTraps;
assert.deepEqual([pairCases, pairTraps, pairRejections], [420, 284, 24]);
console.log(JSON.stringify({pairCases, pairTraps, pairRejections}));

// The first function returns (7, 13), the exported caller combines them.
// A pair is legal on an internal edge but not in the public scalar ABI.
const validator = join(dir, 'check-pairs');
emit(compiler, ['build', fixture('validate_wasm.blade')], validator);
const pairModule = '0061736d01000000' + '010a026000027f7f6000017f' + '0303020001' +
    '0707010372756e0001' + '0a0e0206004107410d0b05001000730b';
const moduleFile = join(dir, 'pair-control.wasm');
const good = Buffer.from(pairModule, 'hex');
assert.equal(factory(good, ['run'])().run(), 7 ^ 13);
writeFileSync(moduleFile, good);
execFileSync(validator, [moduleFile]);
for (const [before, after] of [
    ['6000027f7f', '6000037f7f'], // too many results
    ['6000027f7f', '6000027f7e'], // non-word second lane
    ['6e0001', '6e0000'],         // pair exposed at the boundary
    ['4107410d', '41074545'],     // one word reaches the final end
    ['4107410d', '41070f00'],     // one word reaches an early return
    ['1000730b', '1000450b'],     // caller leaves a word behind
]) {
    const changed = pairModule.replace(before, after);
    assert.notEqual(changed, pairModule);
    writeFileSync(moduleFile, Buffer.from(changed, 'hex'));
    assert.equal(spawnSync(validator, [moduleFile]).status, 1, before);
}

// A branch that is not taken must not check its window. Each iteration
// replaces the entire record twice on even indices, including a self-swap.
const rolling = fixture('rolling.blade'), rollingExe = join(dir, 'rolling-native');
emit(compiler, ['build', '--nonfunc', rolling, fixture('native/rolling_main.blade')], rollingExe);
execFileSync(compiler, ['verify', rollingExe]);
const probeRolling = probeWindows('rolling', 626, rollingExe);
const initialCases = windowCases, initialTraps = windowTraps;
for (const n of [0, 1, 3, 8, 16, 17, 0xffffffff]) {
    for (const offset of [0, 1, 8, 16, 17, 0xffffffff]) {
        for (const mode of [0, 9]) {
            for (const initial of [0, 0x80000000, 0xffffffff]) {
                const input = wire(n, mode, offset, initial, ...lanes);
                const output = Buffer.alloc(64);
                const start = mode ? offset : 0;
                let answer;
                if (start + n <= 16) {
                    let first = initial, last = 13;
                    for (let j = 0; j < n; ++j) {
                        [first, last] = [(last ^ lanes[start + j]) >>> 0, first];
                        output.writeUInt32LE(first, j * 4);
                        if (!(j & 1)) [first, last] = [last, first];
                    }
                    answer = (first ^ (last >>> 1)) >>> 0;
                }
                probeRolling(input, 20, 16, output, answer);
            }
        }
    }
}
const rollSource = readFileSync(rolling, 'utf8');
let rollRejections = 0;
for (const [before, after, status] of [
    ['(window src offset n)', 'offset', 24],
    ['(window src offset n)', '(window "a" offset n)', 21],
    ['(roll s (at data j))', 'path', 21],
    ['(roll s (at data j))', '(roll path (at data j))', 21],
    ['(case (Right p)', '(case (Left p)', 36],
    ['(choose (window src 4 16) path n)', '(choose (window src 4 16) path)', 31],
]) {
    const changed = rollSource.replace(before, after);
    assert.notEqual(changed, rollSource);
    rollRejections += rejectPortable(changed, status);
}
const rollCases = windowCases - initialCases, rollTraps = windowTraps - initialTraps;
assert.deepEqual([rollCases, rollTraps, rollRejections], [132, 120, 12]);
console.log(JSON.stringify({rollCases, rollTraps, rollRejections}));

// Invalidate the generated loop at instruction boundaries, keeping section
// lengths intact. Require independent agreement from V8 and the Blade reader.
const rollingHex = readFileSync(join(dir, 'rolling.wasm')).toString('hex');
execFileSync(validator, [join(dir, 'rolling.wasm')]);
for (const [before, after] of [
    ['1001210a2109', '1000210a2109'],         // call needs five arguments, not three
    ['200a2009210a21090b', '200a2009220a21090b'], // one lane leaks out of the swap
    ['0c010b0b', '0c030b0b'],                 // branch beyond the function
    ['0c010b0b', '0d010b0b'],                 // backedge consumes a missing condition
]) {
    assert.equal(rollingHex.split(before).length, 2);
    const changed = Buffer.from(rollingHex.replace(before, after), 'hex');
    assert.equal(WebAssembly.validate(changed), false, before);
    writeFileSync(moduleFile, changed);
    assert.equal(spawnSync(validator, [moduleFile]).status, 1, before);
}

// Each iteration passes a pair and a returned tagged value into another
// pair-returning call. A late window trap must preserve all earlier stores.
const weave = fixture('weave.blade'), woven = join(dir, 'weave-native');
emit(compiler, ['build', '--nonfunc', weave, fixture('native/weave_main.blade')], woven);
execFileSync(compiler, ['verify', woven]);
const probeWeave = probeWindows('weave', 654, woven);
const startCases = windowCases, startTraps = windowTraps;
for (const n of [0, 1, 2, 5, 15, 16, 17, 0xffffffff]) {
    for (const offset of [0, 15, 16, 0xffffffff]) {
        for (const cut of [0, 1, 14, 0xffffffff]) {
            for (const initial of [0, 0x80000000, 0xffffffff]) {
                const input = wire(n, offset, cut, initial, ...lanes);
                const output = Buffer.alloc(64);
                let left = initial, right = 23, done = 0;
                if (n <= 16) {
                    for (; done < n; ++done) {
                        const x = lanes[done === cut ? offset : done];
                        if (x === undefined) break;
                        if (x & 1) {
                            const mix = x ^ (left >>> 3);
                            [left, right] = [right ^ (mix >>> 1), left ^ ((mix & 255) << 7)];
                        } else {
                            [left, right] = [right, left];
                        }
                        output.writeUInt32LE(left >>> 0, done * 4);
                    }
                }
                const answer = done === n ? (left ^ (right >>> 31)) >>> 0 : undefined;
                probeWeave(input, 20, 16, output, answer);
            }
        }
    }
}
const weaveSource = readFileSync(weave, 'utf8');
let weaveRejections = 0;
for (const [before, after, status] of [
    ['(classify state lane)', 'state', 21],
    ['(Swap)', '(Swap x)', 34],
    ['(case (Mix x)', '(case (Swap x)', 36],
    ['(pick data offset)', '(pick data)', 31],
    ['(window data start 1)', 'start', 24],
    ['(set! state (advance state (classify state lane)))', '(set! state (classify state lane))', 21],
]) {
    const changed = weaveSource.replace(before, after);
    assert.notEqual(changed, weaveSource);
    weaveRejections += rejectPortable(changed, status);
}
const weaveCases = windowCases - startCases, weaveTraps = windowTraps - startTraps;
assert.deepEqual([weaveCases, weaveTraps, weaveRejections], [222, 162, 12]);
console.log(JSON.stringify({weaveCases, weaveTraps, weaveRejections}));

// Three private callees, including a loop with early exits and two mutable
// parameters passed the same local. ARM64 keeps calls; compact Wasm inlines.
const splices = portable(fixture('splices.blade'), 'splices', false, true);
assert(splices.bytes <= 223, 'spliced helpers grew');
const raw = Buffer.from(splices.memory.buffer);
let spliceCases = 0;
for (const start of [1, 1024, 65533]) {
    for (const delta of [0, 4, 7, 1024]) {
        for (const n of [0, 1, 2, 7, 8, 31, 64]) {
            const end = start + delta, len = 8 * n;
            raw.fill(0xa5);
            for (let i = 0; i < n; ++i) {
                raw.writeUInt32LE(((edges[i & 7] & ~7) | (i & 7)) >>> 0, start + 8 * i);
                raw.writeUInt32LE((0x80000001 + i * 0x12345) >>> 0, start + 8 * i + 4);
            }
            const input = Buffer.concat([wire(start, n, end, len, end, n*4), raw.subarray(start, start+len)]);
            const expected = Buffer.from(raw);
            let x = 0x80000001;
            for (let i = 0; i < n; ++i) {
                const y = expected.readUInt32LE(start + 8*i);
                const z = expected.readUInt32LE(start + 8*i + 4);
                let acc = 0, t = x;
                for (let j = 0; j < 4; ++j) {
                    if ((y & 7) === j) { acc ^= y >>> 3; break; }
                    acc += t << 31;
                    t = y - (t >>> 5);
                }
                x = (x + ((z >>> 17) | (z << 15))) | (z << 7);
                expected.writeUInt32LE((acc ^ x) >>> 0, end + 4*i);
            }
            const answer = (x - ((x & ((x >>> 11) | (x << 21))) << 3)) >>> 0;
            compare(splices.host, input, Buffer.concat([wire(answer), expected.subarray(end, end+n*4)]));
            assert.equal(splices.run(start, n, end) >>> 0, answer);
            assert.deepEqual(raw, expected, 'linear memory outside explicit stores');
            ++spliceCases;
        }
    }
}
assert.equal(spliceCases, 84);
console.log(JSON.stringify({spliceCases, bytes: splices.bytes}));

// The masked halves reverse the same four bytes only when both rotate
// counts, masks and source words agree. Use byte order as the oracle.
const reverse = portable(fixture('reverse.blade'), 'reverse', false, true);
assert(reverse.bytes <= 235, 'byte reversal fixture grew');
const reverseArena = Buffer.from(reverse.memory.buffer);
let reverseCases = 0;
for (const x of [0, 1, 0x11223344, 0x3fffffff, 0x017fff80, 0x1555aaaa]) {
    for (const y of [...edges, 0xaaff0180, 0x11223344]) {
        for (const out of [1, 4096, reverseArena.length - 24]) {
            const a = wire(x).readUInt32BE(), b = wire(y).readUInt32BE();
            const hi = a & 0xff00ff00, lo = a & 0x00ff00ff;
            const result = wire(b, a, hi | (b & 0x00ff00ff), a & ~1,
                hi | ((x >>> 16 | x << 16) & 0x00ff00ff), hi - lo);
            compare(reverse.host, wire(x, y, out, 0, out, result.length), Buffer.concat([wire(a), result]));
            reverseArena.fill(0xa5);
            const expected = Buffer.from(reverseArena);
            result.copy(expected, out);
            assert.equal(reverse.run(x, y, out) >>> 0, a);
            assert.deepEqual(reverseArena, expected);
            ++reverseCases;
        }
    }
}
assert.equal(reverseCases, 180);
console.log(JSON.stringify({reverseCases, bytes: reverse.bytes}));

// The inner and outer selects both have loop-invariant wide literals. A
// remainder, nonzero memory offset or ordinary call can destroy scratch
// registers. The tail and second helpers are not unary reversals of arg 0.
const choiceSource = readFileSync(fixture('choices.blade'), 'utf8');
const swapped = x => wire(x).readUInt32BE();
let choiceCases = 0, choiceRejects = 0;
for (const [name, operand, transform] of [
    ['leaf', 'x', x => x],
    ['remainder', '(% x 7)', x => x % 7],
    ['offset', '(+ x (load32 p 4))', x => x + swapped(x) + 7],
    ['caller', '(tail x)', x => swapped(x) + 7],
]) {
    writeFileSync(file, choiceSource.replace('(^ y x)', '(^ y ' + operand + ')'));
    const choices = portable(file, 'choices-' + name, false, true);
    const data = Buffer.from(choices.memory.buffer);
    for (const x of [0, 1, 31, 32, 33, 0x11223344, 0x3ffffffc, 0x3fffffff]) {
        for (const n of [0, 1, 2, 3, 4, 7, 16]) {
            for (const out of [1, 4096, data.length - 16]) {
                let y = 0;
                for (let k = n; k; --k) {
                    const add = !(k & 1) ? 0xfedcba98 : k === 3 ? 0x76543210 : out;
                    y = ((y ^ transform(x)) + add) >>> 0;
                }
                const words = wire(swapped(x), swapped(x) + 7, swapped(n), swapped(x + n) + n);
                compare(choices.host, wire(x, n, out, 0, out, 16), Buffer.concat([wire(y), words]));
                data.fill(0xa5);
                const expected = Buffer.from(data);
                words.copy(expected, out);
                assert.equal(choices.run(x, n, out) >>> 0, y, name);
                assert.deepEqual(data, expected, name);
                ++choiceCases;
            }
        }
    }
}
for (const [before, after] of [
    ['(swap x)', '(swap x n)'],
    ['(swap x)', '(swap)'],
    ['(rotr32 x 24)', '(rotr32 x)'],
    ['(rotr32 x 8)', '(rotr32 y 8)'],
    ['(mix x n out)', '(mix x n)'],
    ['(select 0x76543210 p (== n 3))', '(select 0x76543210 p)'],
    ['0xfedcba98', '0x100000001'],
]) {
    const changed = choiceSource.replace(before, after);
    assert.notEqual(changed, choiceSource);
    choiceRejects += rejectPortable(changed, 4);
}
assert.deepEqual([choiceCases, choiceRejects], [672, 14]);
console.log(JSON.stringify({choiceCases, choiceRejects}));

// Nested disjunctions can select a previous predicate, but arithmetic
// consumes that fact. Store the answers separately so errors cannot cancel.
const predicateFile = fixture('predicates.blade');
const predicates = portable(predicateFile, 'predicates', false, true);
assert(predicates.bytes <= 192, 'predicate fixture grew');
const arena = Buffer.from(predicates.memory.buffer);
let predicateCases = 0, predicateTraps = 0, predicateRejects = 0;
const spans = [[1, 1], [1023, 1027], [65531, 65535], [131060, 131056], [511, 4096]];
for (const [p, out] of spans) {
    for (let i = 0; i < edges.length; ++i) {
        const x = edges[i];
        for (let j = 0; j < edges.length; ++j) {
            const y = edges[j], mask = edges[(i + j) % edges.length];
            for (const z of [0, 0x80000000, 0xffffffff]) {
                const data = wire(x, y, z);
                const input = Buffer.concat([wire(p, mask, out, data.length, out, 16), data]);
                arena.fill(0xa5);
                data.copy(arena, p);
                const expected = Buffer.from(arena);
                const bit = Number(x === 0 || ((y - 1) >>> 0) <= x || ((x + y) >>> 0) === 0);
                const mixed = (mask + Number(x === y)) | Number(((x + 1) >>> 0) >= z);
                wire(bit, mixed).copy(expected, out);
                const call = () => predicates.run(p, mask, out);
                if ((z & 31) === 31) {
                    compare(predicates.host, input, Buffer.alloc(0), 65);
                    assert.throws(call, WebAssembly.RuntimeError);
                    ++predicateTraps;
                } else {
                    const last = Number(x !== y || (z & mask) === 0);
                    wire(x === y ? 0x12345678 : 0xfedcba98, last).copy(expected, out + 8);
                    const result = Number(z > x || y <= mask) | (bit << 31);
                    compare(predicates.host, input, Buffer.concat([wire(result), expected.subarray(out, out + 16)]));
                    assert.equal(call(), result);
                    ++predicateCases;
                }
                assert.deepEqual(arena, expected, 'writes before and after conditional trap');
            }
        }
    }
}
const predicateSource = readFileSync(predicateFile, 'utf8');
for (const [before, after] of [
    ['(classify x y)', '(classify x)'],
    ['(load32 p 8)', '(load32 p mask)'],
    ['(store32 out 0 bit)', '(store32 out 0)'],
    ['(== x 0)', '(== x missing)'],
    ['(linear-memory)', ''],
]) {
    const changed = predicateSource.replace(before, after);
    assert.notEqual(changed, predicateSource);
    predicateRejects += rejectPortable(changed, 4);
}
assert.deepEqual([predicateCases, predicateTraps, predicateRejects], [640, 320, 10]);
console.log(JSON.stringify({predicateCases, predicateTraps, predicateRejects, bytes: predicates.bytes}));

// A failed inner test can branch to the end of an enclosing arm, but
// must neither enter its else nor skip code after a non-tail condition.
const nested = portable(fixture('nested.blade'), 'nested', false, true);
assert(nested.bytes <= 195, 'nested guard fixture grew');
const nestedArena = Buffer.from(nested.memory.buffer);
let nestedCases = 0;
for (const n of [0, 1, 2, 5, 8, 23]) {
    for (const p of [1, 65533, nestedArena.length - n]) {
        for (const first of [0, 1, 127, 128, 255]) {
            for (const stop of [0, n >> 1, n]) {
                const data = Buffer.alloc(n, first);
                if (stop < n) data[stop] = 10;
                let h = 0;
                for (const byte of data) {
                    if (byte === 10) break;
                    h = (Math.imul(h, 31) + byte) >>> 0;
                }
                const end = stop === n, out = 8193;
                const result = wire(end ? Number(!h) : 2, n && h <= 127 ? h : 0,
                    end ? 0 : h > 127 ? 3 : 4);
                const value = (h + Number(!end)) >>> 0;
                const input = Buffer.concat([wire(p, n, out, n, out, result.length), data]);
                compare(nested.host, input, Buffer.concat([wire(value), result]));
                nestedArena.fill(0);
                data.copy(nestedArena, p);
                const expected = Buffer.from(nestedArena);
                result.copy(expected, out);
                assert.equal(nested.run(p, n, out) >>> 0, value);
                assert.deepEqual(nestedArena, expected);
                ++nestedCases;
            }
        }
    }
}
assert.equal(nestedCases, 270);
const nestedHex = readFileSync(join(dir, 'nested.wasm')).toString('hex');
execFileSync(validator, [join(dir, 'nested.wasm')]);
for (const [before, after] of [
    ['410a460d00', '410a460d03'], // conditional branch beyond function
    ['21000c010b0b', '21000c030b0b'], // rebased backedge beyond function
    ['20040d002002', '20040d022002'], // else guard beyond function
    ['41ff004b0d00', '41ff00920d00'], // floating addition on word operands
]) {
    assert.equal(nestedHex.split(before).length, 2, before);
    const blob = Buffer.from(nestedHex.replace(before, after), 'hex');
    assert.equal(WebAssembly.validate(blob), false, before);
    writeFileSync(moduleFile, blob);
    assert.equal(spawnSync(validator, [moduleFile]).status, 1, before);
}
console.log(JSON.stringify({nestedCases, nestedRejections: 4, bytes: nested.bytes}));

// The first two scans have the same trip guard. Even on the zero-trip
// path the updated end must be visible before the sentinel scan traps.
const scanFile = fixture('scans.blade');
const scans = portable(scanFile, 'scans', false, true);
assert(scans.bytes <= 282, 'adjacent scan fixture grew');
const mutated = join(dir, 'changed-scan.blade');
const scanSource = readFileSync(scanFile, 'utf8');
writeFileSync(mutated, scanSource.replace('(set! sum (+ sum', '(set! n 0) (set! sum (+ sum')
    .replace('(>= p end)', '(> p end)'));
const changedScan = portable(mutated, 'changed-scan', false, true);
let scanCases = 0, scanTraps = 0;
for (const p of [1, 1023, 65535]) {
    const out = 4095;
    for (const n of [0, 1, 2, 7, 16, 31]) {
        for (const zero of new Set([-1, 0, n >>> 1, n - 1])) {
            if (zero >= n) continue;
            const data = Buffer.alloc(3 * n, 255);
            if (zero >= 0) data[2 * n + zero] = 0;
            const input = Buffer.concat([wire(p, n, out, data.length, out, 12), data]);
            for (const probe of [scans, changedScan]) {
                const mem = Buffer.from(probe.memory.buffer);
                mem.fill(0);
                data.copy(mem, p);
                const expected = Buffer.from(mem);
                const second = probe === scans ? n : 0;
                let sum = n * 255;
                for (let i = 0; i < second; ++i) sum = Math.imul(sum, 3);
                const end = p + n + second;
                // Adjacent scaled indices meet at 12. The last range
                // starts at unscaled 5, not the preceding scaled 20.
                const output = wire(sum, end, 4 * (1 + 2 + 3 + 4) + 5 + 6);
                output.copy(expected, out);
                const call = () => probe.run(p, n, out);
                if (probe === scans && zero < 0) {
                    compare(probe.host, input, Buffer.alloc(0), 65);
                    assert.throws(call, WebAssembly.RuntimeError);
                    ++scanTraps;
                } else {
                    const result = end + (probe === scans ? zero : 0);
                    compare(probe.host, input, Buffer.concat([wire(result), output]));
                    assert.equal(call(), result);
                    ++scanCases;
                }
                assert.deepEqual(mem, expected, 'scan writes');
            }
        }
    }
}
const scanHex = readFileSync(join(dir, 'scans.wasm')).toString('hex');
execFileSync(validator, [join(dir, 'scans.wasm')]);
for (const [before, after] of [
    ['470d000b0b', '470d030b0b'], // branch beyond the shared guard and function
    ['470d000b0b', '920d000b0b'], // floating-point backedge comparison
    ['4f0440000b', '4f047f000b'], // result guard without an else
    ['410c490d000b0340', '410c490d000b037e'], // wrong loop result type
]) {
    assert.equal(scanHex.split(before).length, 2);
    const blob = Buffer.from(scanHex.replace(before, after), 'hex');
    assert.equal(WebAssembly.validate(blob), false, before);
    writeFileSync(moduleFile, blob);
    assert.equal(spawnSync(validator, [moduleFile]).status, 1, before);
}
assert.deepEqual([scanCases, scanTraps], [90, 18]);
console.log(JSON.stringify({scanCases, scanTraps, bytes: scans.bytes}));

// A helper returning zero from inside a loop can branch straight past a
// one-armed caller. A nonzero early return or a caller else must not.
const gateFile = fixture('gates.blade');
const gateSource = readFileSync(gateFile, 'utf8');
const gateVariants = [
    ['gates', gateSource],
    ['nonzero-exit', gateSource.replace('(return 0)', '(return 7)')
        .replace('(- a 8)', '(- a 0xffffffc0)')],
    ['caller-else', gateSource.replace('(when (accept x y)', '(if (accept x y) (body')
        .replace('(when (!= p 0)', '(body (set! value (+ value 17)))) (when (!= p 0)')],
];
let gateCases = 0, gateTraps = 0;
for (const [name, text] of gateVariants) {
    const path = join(dir, name + '.blade');
    writeFileSync(path, text);
    const {host, bytes, memory, run} = portable(path, name, false, true);
    if (name === 'gates') assert(bytes <= 353, 'inlined guard grew');
    const mem = Buffer.from(memory.buffer);
    for (const [p, out] of [[0, 32], [1023, 1023], [131063, 131056]]) {
        for (const x of edges) {
            for (const delta of [0, 1, 2]) {
                const y = (x + delta) >>> 0;
                for (const mask of [0, 1, 2, 0x80000000, 0xffffffff]) {
                    const ch = (x + delta + 48) & 255;
                    const data = wire(x, y, ch).subarray(0, 9);
                    mem.fill(0xa5);
                    data.copy(mem, p);
                    const expected = Buffer.from(mem);
                    const raw = Number(x === y) | mask;
                    const output = wire(Number(x <= y && y !== mask), raw ? 17 : 99, raw,
                        Number(ch >= 48 && ch <= 51));
                    output.copy(expected, out);
                    const input = Buffer.concat([wire(p, mask, out, 9, out, 16), data]);
                    const accept = x === 0 ? name === 'nonzero-exit' : delta === 2;
                    if (accept && mask === 0xffffffff) {
                        compare(host, input, Buffer.alloc(0), 65);
                        assert.throws(() => run(p, mask, out), WebAssembly.RuntimeError);
                        ++gateTraps;
                    } else {
                        const step = name === 'nonzero-exit' ? 64 : -8;
                        let value = y + (x <= mask ? step : 0) + x + Number(x === y) + ch;
                        if (accept) value ^= 0x80000000;
                        else if (name === 'caller-else') value += 17;
                        if (p) {
                            // The 0..2 induction slot exits as zero, not two.
                            for (const [base, lo, hi] of [[3,0,2], [5,2,4], [7,0,2], [11,1,2], [13,0,2]]) {
                                for (let i = lo; i < hi; ++i) value = Math.imul(value, base) + i;
                            }
                        }
                        compare(host, input, Buffer.concat([wire(value), output]));
                        assert.equal(run(p, mask, out) >>> 0, value >>> 0, name);
                        ++gateCases;
                    }
                    assert.deepEqual(mem, expected, name + ': writes up to trap');
                }
            }
        }
    }
}
assert.deepEqual([gateCases, gateTraps], [1008, 72]);
const gateHex = readFileSync(join(dir, 'gates.wasm')).toString('hex');
execFileSync(validator, [join(dir, 'gates.wasm')]);
for (const [before, after] of [
    ['460d01200d', '460d03200d'], // past loop, guard and function
    ['450d000340', '450d020340'], // past guard and function
    ['41786c2007', '4178922007'], // float operation on a word step
    ['45220d0d00', '45217e0d00'], // missing induction slot
]) {
    assert.equal(gateHex.split(before).length, 2);
    const blob = Buffer.from(gateHex.replace(before, after), 'hex');
    assert.equal(WebAssembly.validate(blob), false, before);
    writeFileSync(moduleFile, blob);
    assert.equal(spawnSync(validator, [moduleFile]).status, 1, before);
}
console.log(JSON.stringify({gateCases, gateTraps, gateRejections: 4}));

// A compact non-tail return branches to a typed block. Both validators
// must check the value at the actual branch, not just at the final end.
function resultBlock(body, valid, memory = false) {
    const exports = memory ? '0503010002071002066d656d6f727902000372756e0000' : '0707010372756e0000';
    const header = Buffer.from('0061736d010000000105016000017f03020100' + exports, 'hex');
    const ops = Buffer.from('00027f' + body + '0b0b', 'hex');
    const module = Buffer.concat([header, Buffer.from([10, ops.length + 2, 1, ops.length]), ops]);
    assert.equal(WebAssembly.validate(module), valid, body);
    writeFileSync(moduleFile, module);
    assert.equal(spawnSync(validator, [moduleFile]).status, valid ? 0 : 1, body);
}
resultBlock('41070c00', true);
for (const body of [
    '0c00',             // missing result
    '4107be0c00',       // f32 instead of i32
    '41070d00',         // condition consumes the only word
    '41070c02',         // no such label
    '410704400c010b4101', // nothing carried from the inner frame
    '41071a',           // empty fallthrough
]) resultBlock(body, false);

// The condition pops first. A taken br_if carries a word to the block
// or function, while fallthrough keeps the same word for the addition.
resultBlock('410741000d0041016a', true);
resultBlock('410741010d0141016a', true);
resultBlock('41070d00410d', false); // missing value, valid fallthrough
resultBlock('410741000d001a', false); // missing fallthrough result
resultBlock('41074101044041000d010b', false); // value below the inner frame

// Use a supported i64.load rather than an unsupported i64.const. The
// unbranched i64 comparison is valid; neither branch operand may be i64.
resultBlock('4100290000410029000054', true, true);
resultBlock('410029000041010d00410029000054', false, true);
resultBlock('410741002900000d00', false, true);

// i32.wrap_i64 consumes exactly one wide operand and produces one word.
resultBlock('4100290000a7', true, true);
resultBlock('41074100290000a76a', true, true);
resultBlock('a7', false);                   // missing wide operand
resultBlock('4107a7', false);               // narrow operand
resultBlock('4107bea7', false);             // floating operand
resultBlock('4100290000a7a7', false, true); // wrap twice
resultBlock('4100290000a71a', false, true); // drop the only result
resultBlock('4100290000027fa70b', false, true); // operand below the block frame

// The first function returns two words. One word remains after popping
// the condition; the second word on fallthrough arrives too late.
const shortPair = Buffer.from(pairModule.replace('0a0e0206004107410d',
    '0a12020a00410741010d00410d'), 'hex');
assert.equal(WebAssembly.validate(shortPair), false);
writeFileSync(moduleFile, shortPair);
assert.equal(spawnSync(validator, [moduleFile]).status, 1);

// Forward the copies through a commutative tree, never through subtraction
// or a tee which writes the other operand. record exits both from outside
// the loop and across the back edge after two nested guards are removed.
const relaySource = readFileSync(fixture('relays.blade'), 'utf8');
let relayCases = 0, relayTraps = 0;
for (const [name, source] of [
    ['relays', relaySource],
    ['subtract', relaySource.replace('(& (^ a b) c)', '(- (^ a b) c)')],
    ['clobber', relaySource.replace('(set! d c)', '(set! a c)').replace('(set! b a)', '(set! b d)')],
]) {
    if (name !== 'relays') assert.notEqual(source, relaySource);
    const file = join(dir, name + '.blade');
    writeFileSync(file, source);
    const {host, memory, run, bytes} = portable(file, name, false, true);
    if (name === 'relays') assert(bytes <= 245, 'copy chain or tail loop grew');
    const mem = Buffer.from(memory.buffer);
    for (const [p, out] of [[1, 32], [101, 104], [131056, 131052]]) {
        for (const x of edges) {
            for (const n of [0, 1, 2, 5, 7, 8, 0x80000000, 0xffffffff]) {
                let a = x, b = ~x + n, c = x ^ 0x5a5a5a5a, d = x + 13;
                const data = wire(a, b, c, d);
                const input = Buffer.concat([wire(p, n, out, 16, out, 20), data]);
                mem.fill(0xa5);
                data.copy(mem, p);
                const expected = Buffer.from(mem);
                let mark = n ? n + 10 : 0;
                if (n < 8) {
                    for (let j = n; j > 1 && j !== (x & 7); --j) mark = j;
                }
                if (n === 0xffffffff) {
                    wire(mark).copy(expected, out);
                    compare(host, input, Buffer.alloc(0), 65);
                    assert.throws(() => run(p, n, out), WebAssembly.RuntimeError);
                    ++relayTraps;
                } else {
                    for (let i = 0; i < 4; ++i) {
                        const v = name === 'subtract' ? (a ^ b) - c : (a ^ b) & c;
                        const next = (d + v) | 0;
                        if (name === 'clobber') [a, b, c] = [next, d, b];
                        else [a, b, c, d] = [next, a, b, c];
                    }
                    const output = wire(mark, a, b, c, d);
                    const answer = (a + b) ^ (c - d);
                    output.copy(expected, out);
                    compare(host, input, Buffer.concat([wire(answer), output]));
                    assert.equal(run(p, n, out), answer, name);
                    ++relayCases;
                }
                assert.deepEqual(mem, expected, name + ': partial writes and aliases');
            }
        }
    }
}
assert.deepEqual([relayCases, relayTraps], [504, 72]);
const relayHex = readFileSync(join(dir, 'relays.wasm')).toString('hex');
execFileSync(validator, [join(dir, 'relays.wasm')]);
for (const [before, after] of [
    ['450d002000', '450d012000'], // past the function return
    ['41014d0d01', '41014d0d02'], // beyond loop and enclosing function
    ['21010c000b', '21010c020b'], // stale depth on the back edge
    ['2004220520', '2004227e20'], // no such copy destination
    ['2001220373', '2001210373'], // set consumes the operand needed by xor
    ['220373716a', '2203737192'], // not an integer operation
]) {
    assert.equal(relayHex.split(before).length, 2);
    const blob = Buffer.from(relayHex.replace(before, after), 'hex');
    assert.equal(WebAssembly.validate(blob), false, before);
    writeFileSync(moduleFile, blob);
    assert.equal(spawnSync(validator, [moduleFile]).status, 1, before);
}
console.log(JSON.stringify({relayCases, relayTraps, relayRejections: 6}));

// Close over both base and index when moving an address expression. The
// second pair holds left under an independent load and total under a guard.
// Subtraction, an intervening store and a conditional reassignment are barriers.
const valueSource = readFileSync(fixture('values.blade'), 'utf8');
let valueCases = 0, valueTraps = 0;
for (const [name, source] of [
    ['values', valueSource],
    ['self-assignment', valueSource.replace('(let total (+ key left))',
        '(let (mut total) (type u32 (+ key left)))').replace('(store32 out 8 total)',
        '(set! total total) (store32 out 8 total)')],
    ['difference', valueSource.replace('(+ key left)', '(- key left)')],
    ['alias-store', valueSource.replace('(let x', '(store32 out 0 n) (let x')],
    ['update-total', valueSource.replace('(let total (+ key left))',
        '(let (mut total) (type u32 (+ key left)))').replace('(store32 out 4 right)',
        '(store32 out 4 right) (set! total (^ total n))')],
]) {
    if (name !== 'values') assert.notEqual(source, valueSource);
    const file = join(dir, name + '.blade');
    writeFileSync(file, source);
    const {host, memory, run, bytes} = portable(file, name, false, true);
    if (name === 'values') assert(bytes <= 219, 'scheduled expressions grew');
    if (name === 'self-assignment')
        assert.deepEqual(readFileSync(join(dir, name + '.wasm')), readFileSync(join(dir, 'values.wasm')));
    const mem = Buffer.from(memory.buffer);
    for (const [p, out] of [[5, 101], [127, 130], [1023, 1023], [131056, 131052]]) {
        for (const seed of edges) {
            for (const n of [0, 1, 2, 3, 9, 0x80000000, 0xffffffff]) {
                const data = wire(seed, ~seed, 17 + seed, n ^ seed);
                const input = Buffer.concat([wire(p, n, out, 16, out, 12), data]);
                mem.fill(0);
                data.copy(mem, p);
                const expected = Buffer.from(mem);
                const table = i => expected.readUInt32LE(p + (i & 3) * 4);
                const a = table(n + 1), b = table(n + 2);
                if (name === 'alias-store') expected.writeUInt32LE(n, out);
                const x = table(a), y = table(b);
                if (x !== (a & 1) && y !== (b & 1)) expected.writeUInt32LE((x + y) >>> 0, out);
                const key = table(0), left = table(key), right = table(1);
                let total = name === 'difference' ? key - left : key + left;
                if (left > 17) {
                    expected.writeUInt32LE(right, out + 4);
                    if (name === 'update-total') total ^= n;
                }
                if (left > 17 && n === 9) {
                    compare(host, input, Buffer.alloc(0), 65);
                    assert.throws(() => run(p, n, out), WebAssembly.RuntimeError);
                    ++valueTraps;
                } else {
                    expected.writeUInt32LE(total >>> 0, out + 8);
                    const answer = (total + right) ^ x ^ y;
                    compare(host, input, Buffer.concat([wire(answer), expected.subarray(out, out + 12)]));
                    assert.equal(run(p, n, out), answer, name);
                    ++valueCases;
                }
                assert.deepEqual(mem, expected, name + ': memory through guard');
            }
        }
    }
}
assert.deepEqual([valueCases, valueTraps], [983, 137]);
const valueHex = readFileSync(join(dir, 'values.wasm')).toString('hex');
execFileSync(validator, [join(dir, 'values.wasm')]);
for (const [before, after] of [
    ['2204410371', '2104410371'], // consume the table index before the mask
    ['2206200441', '227e200441'], // missing deferred destination
    ['210920076a', '2109200792'], // non-integer operation after the swapped operands
    ['220a200841', '210a200841'], // no value below the guard at the final add
    ['470d00000b', '470d02000b'], // skip beyond the guard and function
]) {
    assert.equal(valueHex.split(before).length, 2);
    const blob = Buffer.from(valueHex.replace(before, after), 'hex');
    assert.equal(WebAssembly.validate(blob), false, before);
    writeFileSync(moduleFile, blob);
    assert.equal(spawnSync(validator, [moduleFile]).status, 1, before);
}
console.log(JSON.stringify({valueCases, valueTraps, valueRejections: 5}));

// A store separates the retained right operand from a second, possibly
// overlapping load. Swapping the stack operands must preserve signedness.
const orderSource = readFileSync(fixture('orders.blade'), 'utf8');
let orderCases = 0, orderTraps = 0, orderFaults = 0, orderRejections = 0;
for (const [op, reversed, test] of [
    ['==', '46', (x, y) => x === y],
    ['!=', '47', (x, y) => x !== y],
    ['<', '4b', (x, y) => x < y],
    ['>', '49', (x, y) => x > y],
    ['<=', '4f', (x, y) => x <= y],
    ['>=', '4d', (x, y) => x >= y],
    ['signed-lt', '4a', (x, y) => (x | 0) < (y | 0)],
    ['signed-gt', '48', (x, y) => (x | 0) > (y | 0)],
]) {
    const name = 'orders-' + reversed;
    const file = join(dir, name + '.blade');
    writeFileSync(file, orderSource.replace('(< (load32', '(' + op + ' (load32'));
    const {host, memory, run, bytes} = portable(file, name, false, true);
    assert(bytes <= 97, name + ': reloaded comparison operand');
    const mem = Buffer.from(memory.buffer);
    for (const [p, out] of [[5, 101], [17, 17], [31, 33], [131060, 131064]]) {
        for (const key of edges) for (const other of edges) for (const n of [0xffffffff, 9]) {
            const data = wire(key, other);
            const input = Buffer.concat([wire(p, n, out, data.length, out, 8), data]);
            mem.fill(0);
            data.copy(mem, p);
            const expected = Buffer.from(mem);
            expected.writeUInt32LE(n, out);
            const take = test(expected.readUInt32LE(p + 4), key);
            if (take) expected.writeUInt32LE(key, out + 4);
            if (take && n === 9) {
                compare(host, input, Buffer.alloc(0), 65);
                assert.throws(() => run(p, n, out), WebAssembly.RuntimeError);
                ++orderTraps;
            } else {
                const answer = take ? key : n;
                compare(host, input, Buffer.concat([wire(answer), expected.subarray(out, out + 8)]));
                assert.equal(run(p, n, out) >>> 0, answer, name);
                ++orderCases;
            }
            assert.deepEqual(mem, expected, name + ': memory through comparison');
        }
    }
    // A fault on the first load or store leaves memory untouched. A fault
    // on the second load must expose the completed intervening store.
    const end = mem.length;
    for (const [p, out] of [[end - 3, 3], [5, end - 3], [end - 4, 7]]) {
        mem.fill(0xa5);
        const expected = Buffer.from(mem);
        if (p === end - 4) expected.writeUInt32LE(9, out);
        assert.throws(() => run(p, 9, out), WebAssembly.RuntimeError);
        assert.deepEqual(mem, expected, name + ': operand fault');
        ++orderFaults;
    }
    const path = join(dir, name + '.wasm');
    execFileSync(validator, [path]);
    const hex = readFileSync(path).toString('hex');
    for (const [before, after] of [
        ['22032002', '21032002'], // consume the retained operand
        ['22032002', '22042002'], // absent tee destination
        ['280004' + reversed, '28000454'], // i64 operands required
    ]) {
        assert.equal(hex.split(before).length, 2, name);
        const blob = Buffer.from(hex.replace(before, after), 'hex');
        assert.equal(WebAssembly.validate(blob), false, name);
        writeFileSync(moduleFile, blob);
        assert.equal(spawnSync(validator, [moduleFile]).status, 1, name);
        ++orderRejections;
    }
}
assert.deepEqual([orderCases, orderTraps, orderFaults, orderRejections], [3094, 1002, 24, 24]);
console.log(JSON.stringify({orderCases, orderTraps, orderFaults, orderRejections}));

// Inlining exposes a closed expression before the store. Its single use
// needs neither a reload nor a tee, even when the result is a right operand.
const scheduleSource = readFileSync(fixture('schedules.blade'), 'utf8');
let scheduled = 0, scheduleTraps = 0, scheduleFaults = 0, scheduleRejects = 0;
for (const [name, op, evaluate] of [
    ['sub', '-', (x, k) => x - k],
    ['left', '<<', (x, k) => x << k],
    ['right', '>>', (x, k) => x >>> k],
    ['rotate', 'rotr32', (x, k) => (x >>> k) | (x << -k)],
    ['quotient', '/', (x, k) => k ? Math.floor(x / k) : undefined],
    ['remainder', '%', (x, k) => k ? x % k : undefined],
    ['product', '*', Math.imul],
    ['less', '<', (x, k) => Number(x < k)],
]) {
    const stem = 'schedule-' + name;
    const file = join(dir, stem + '.blade');
    writeFileSync(file, scheduleSource.replace('(- (load32', '(' + op + ' (load32'));
    const {host, memory, run, bytes} = portable(file, stem, false, true);
    assert(bytes <= 72, stem + ': stale local after inlining');
    const mem = Buffer.from(memory.buffer);
    for (const [p, out] of [[5, 101], [17, 17], [31, 33], [130, 129], [131068, 131064]]) {
        for (const word of edges) for (const key of edges) {
            const n = ((p ^ key) - 17) >>> 0;
            const input = wire(p, n, out, 4, out, 4, word);
            mem.fill(0xa5);
            mem.writeUInt32LE(word, p);
            const expected = Buffer.from(mem);
            expected.writeUInt32LE(n, out);
            const result = evaluate(expected.readUInt32LE(p), key);
            if (result === undefined) {
                compare(host, input, Buffer.alloc(0), 65);
                assert.throws(() => run(p, n, out), WebAssembly.RuntimeError);
                ++scheduleTraps;
            } else {
                compare(host, input, wire(result, n));
                assert.equal(run(p, n, out) >>> 0, result >>> 0, stem);
                ++scheduled;
            }
            assert.deepEqual(mem, expected, stem + ': memory after store');
        }
    }
    for (const [p, out] of [[mem.length - 3, 7], [7, mem.length - 3]]) {
        mem.fill(0x5a);
        const expected = Buffer.from(mem);
        if (out === 7) expected.writeUInt32LE(11, out);
        assert.throws(() => run(p, 11, out), WebAssembly.RuntimeError);
        assert.deepEqual(mem, expected, stem + ': partial write on fault');
        ++scheduleFaults;
    }
    const path = join(dir, stem + '.wasm');
    execFileSync(validator, [path]);
    const hex = readFileSync(path).toString('hex');
    for (const [before, after] of [
        ['2002200136', '2003200136'], // reuse a removed local as the store address
        ['41116a73', '41116a92'], // wrong operand types after the add
        ['2000280000', '2100280000'], // consume the address instead of loading it
    ]) {
        assert.equal(hex.split(before).length, 2, stem);
        const blob = Buffer.from(hex.replace(before, after), 'hex');
        assert.equal(WebAssembly.validate(blob), false, stem);
        writeFileSync(moduleFile, blob);
        assert.equal(spawnSync(validator, [moduleFile]).status, 1, stem);
        ++scheduleRejects;
    }
}
assert.deepEqual([scheduled, scheduleTraps, scheduleFaults, scheduleRejects], [2480, 80, 16, 24]);
console.log(JSON.stringify({scheduled, scheduleTraps, scheduleFaults, scheduleRejects}));

// The last use of n precedes the first write to value. Reuse parameter 1
// for that tee, and drop only the result of the unused remainder. Its load
// can alias the store, and either operand or the arithmetic itself can trap.
{
    const {host, memory, run, bytes} = portable(fixture('slots.blade'), 'slots', false, true);
    assert(bytes <= 94, 'reused parameter and discarded remainder need no local group');
    const mem = Buffer.from(memory.buffer);
    let returns = 0, early = 0, late = 0;
    for (const [p, out] of [[5, 97], [17, 17], [31, 35], [31, 33], [131064, 131068]]) {
        for (const word of edges) for (const n of edges) for (const next of [0, 1, 0x80000000]) {
            const input = wire(p, n, out, 8, out, 4, word, next);
            mem.fill(0xa5);
            wire(word, next).copy(mem, p);
            const expected = Buffer.from(mem);
            const value = n ? Math.floor(word / n) : 0;
            if (n) expected.writeUInt32LE(value, out);
            if (!n || !expected.readUInt32LE(p + 4)) {
                compare(host, input, Buffer.alloc(0), 65);
                assert.throws(() => run(p, n, out), WebAssembly.RuntimeError);
                if (n) ++late; else ++early;
            } else {
                const answer = value < 32 ? 32 - value : value ^ 17;
                compare(host, input, wire(answer, value));
                assert.equal(run(p, n, out) >>> 0, answer >>> 0);
                ++returns;
            }
            assert.deepEqual(mem, expected, 'memory at remainder or return');
        }
    }
    for (const [p, out] of [[mem.length - 3, 5], [5, mem.length - 3], [mem.length - 4, 5]]) {
        mem.fill(0x5a);
        const expected = Buffer.from(mem);
        if (p === mem.length - 4) expected.writeUInt32LE(0x5a5a5a5a / 2, out);
        assert.throws(() => run(p, 2, out), WebAssembly.RuntimeError);
        assert.deepEqual(mem, expected, 'fault before or after store');
    }
    assert.deepEqual([returns, early, late], [472, 120, 368]);
    const path = join(dir, 'slots.wasm');
    const malformed = join(dir, 'slots-control.wasm');
    execFileSync(validator, [path]);
    const hex = readFileSync(path).toString('hex');
    for (const [before, after] of [
        ['220236', '220336'], // removed tee destination
        ['220236', '210236'], // consume the store operand
        ['701a2002', '701a2003'], // read a removed local
        ['701a2002', '706b2002'], // binary operation instead of drop
        ['701a2002', '70452002'], // leave an extra value on the stack
    ]) {
        assert.equal(hex.split(before).length, 2, before);
        const blob = Buffer.from(hex.replace(before, after), 'hex');
        assert.equal(WebAssembly.validate(blob), false, after);
        writeFileSync(malformed, blob);
        assert.equal(spawnSync(validator, [malformed]).status, 1, after);
    }
    console.log(JSON.stringify({slot_returns: returns, slot_early_traps: early,
        slot_late_traps: late, slot_faults: 3, slot_rejections: 5}));
}

// Both arms write memory before updating the same local. Factor matching
// additions only. A different source, subtraction or multi-byte constant
// must not be mistaken for the one-byte addition shared by the two arms.
{
    const driver = join(dir, 'steps-main.blade');
    writeFileSync(driver, `(module StepsMain
  (export main)
  (import Steps)
  (contract main (params) (returns u64)
    (uses linux)
    (bounds (stack 4096) (steps 65536)))
  (fn main ()
    (let (mut input) (type (array u32 4)))
    (let (mut output) (type (array u32 3)))
    (when (!= (read 0 (view-as u8 input)) 16) (return 1))
    (let answer (run input (at input 3) (window output 1 2)))
    (set! (at output 0) answer)
    (when (!= (write 1 (view-as u8 output)) 12) (return 2)) 0))`);
    const kernel = `(module Steps
  (export run)
  (import)
  (linear-memory)

  (contract run (params (src (slice u32)) (n u32) (dst (mut-slice u32))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 1024) (steps 4096)))
  (fn run (src n dst)
    (let choice (at src 1))
    (let (mut value) (type u32 (/ (at src 0) n)))
    (let ignored 65535)
    (if (== (& choice 1) 0)
      (body
        (set! (at dst 0) value)
        (set! value LEFT))
      (body
        (set! (at dst 0) (^ value choice))
        (set! value RIGHT)))
    (set! (at dst 1) value)
    (let late (% value (at src 2)))
    (let dead 0xffffffff)
    (return (^ value choice))))`;
    const variants = [
        ['join', '(+ value 63)', '(+ value 5)', (v, odd) => v + (odd ? 5 : 63)],
        ['subtract', '(- value 63)', '(- value 5)', (v, odd) => v - (odd ? 5 : 63)],
        ['source', '(+ value 63)', '(+ choice 5)', (v, odd, choice) => odd ? choice + 5 : v + 63],
        ['long', '(+ value 8193)', '(+ value 127)', (v, odd) => v + (odd ? 127 : 8193)],
    ];
    let returned = 0, early = 0, late = 0;
    for (const [suffix, left, right, update] of variants) {
        const name = 'steps-' + suffix;
        const file = join(dir, name + '.blade');
        writeFileSync(file, kernel.replace('LEFT', left).replace('RIGHT', right));
        const native = join(dir, name + '-x64');
        emit(compiler, ['build', '--nonfunc', file, driver], native);
        execFileSync(compiler, ['verify', native]);
        const {host, run, memory, bytes} = portable(file, name, false, true);
        execFileSync(validator, [join(dir, name + '.wasm')]);
        if (suffix === 'join') assert(bytes <= 123, 'dead constants or duplicate updates survived');
        const mem = Buffer.from(memory.buffer);
        const p = 7, out = mem.length - 8;
        for (const word of edges) for (const n of [0, 1, 3, 0xffffffff]) {
            for (const choice of [0, 1, 0x80000000, 0xffffffff]) for (const divisor of [0, 7]) {
                const data = wire(word, choice, divisor);
                mem.fill(0xa5);
                data.copy(mem, p);
                const expected = Buffer.from(mem);
                const value = n ? Math.floor(word / n) : 0;
                const first = choice & 1 ? value ^ choice : value;
                const second = update(value, choice & 1, choice) >>> 0;
                const result = (second ^ choice) >>> 0;
                if (n) wire(first, second).copy(expected, out);
                const trap = !n || !divisor;
                const response = trap ? Buffer.alloc(0) : wire(result, first, second);
                compare(native, wire(word, choice, divisor, n), response, trap ? 255 : 0);
                compare(host, Buffer.concat([wire(p, n, out, data.length, out, 8), data]),
                    response, trap ? 65 : 0);
                if (trap) {
                    assert.throws(() => run(p, n, out), WebAssembly.RuntimeError);
                    if (n) ++late; else ++early;
                } else {
                    assert.equal(run(p, n, out) >>> 0, result);
                    ++returned;
                }
                assert.deepEqual(mem, expected, name + ': stores at trap or return');
            }
        }
    }
    assert.deepEqual([returned, early, late], [384, 256, 384]);
    console.log(JSON.stringify({step_returns: returned, step_early_traps: early, step_late_traps: late}));

    // Exercise both affine update forms and near misses against the same
    // three targets. Iterate in JS instead of using the compiler's formula.
    // The last two cases must keep a loop: a self-dependent source and a
    // store that reads a different word are not invariant increments.
    const reductions = [
        ['add', 179, 0, 3, 'n', n => n],
        ['index', 171, 0, 1, '(u32 i)', (n, i) => i],
        ['decreasing', 185, 2, 11, '(- n (u32 i))', (n, i) => n - i],
        ['signed', 193, 0x7ffffffd, 0x80000004, '(+ n (u32 i))', (n, i) => n + i],
        ['wrap', 171, 0xfffffff8, 0xffffffff, '(u32 i)', (n, i) => i],
        ['empty', 233, 7, 7, 'n', n => n],
        ['dependent', 199, 3, 9, 'value', (n, i, v) => v],
        ['offset', 195, 2, 9, 'n', n => n],
    ];
    let returns = 0, divides = 0, remainders = 0, faults = 0;
    for (const [suffix, limit, start, stop, term, delta] of reductions) {
        const name = 'reduce-' + suffix;
        const file = join(dir, name + '.blade');
        writeFileSync(file, `(module Steps
  (export run)
  (import)
  (linear-memory)
  (contract accept (params (word u32) (key u32)) (returns bool)
    (uses)
    (bounds (stack 256) (steps 512)))
  (fn accept (word key)
    (when (< word 0x80000000) (return false))
    (when (== key 0) (return false))
    (return true))
  (contract roundtrip (params (word u32) (key u32)) (returns u32)
    (uses)
    (bounds (stack 256) (steps 512)))
  (fn roundtrip (word key)
    (let saved (+ word key))
    (return (- (+ key saved) saved)))
  (contract run (params (src (slice u32)) (n u32) (dst (mut-slice u32))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 1024) (steps 8192)))
  (fn run (src n dst)
    (let (mut zero) (type u32))
    (let key (+ n zero))
    (let word (at src 0))
    (let choice (at src 1))
    (let unused (+ (/ word n) (* (+ n 1) 7)))
    (let pure (+ n (* n 31)))
    (let (mut value) (type u32 (- (+ word key) choice)))
    (for i START STOP
      (set! value (- value TERM)))
    (set! (at dst 0) value)
    (set! (at dst 1) (roundtrip word choice))
    (for i START STOP
      (set! (at dst 1) (+ (at dst OFFSET) TERM)))
    (let late (% value (at src 2)))
    (when (accept word choice)
      (set! (at dst 0) (+ value 1)))
    (return (^ (at dst 0) (at dst 1)))))`.replaceAll('START', start)
            .replaceAll('STOP', stop).replaceAll('TERM', term)
            .replace('OFFSET', suffix === 'offset' ? 0 : 1));
        const native = join(dir, name + '-x64');
        emit(compiler, ['build', '--nonfunc', file, driver], native);
        execFileSync(compiler, ['verify', native]);
        const {host, run, memory, bytes} = portable(file, name, false, true);
        execFileSync(validator, [join(dir, name + '.wasm')]);
        assert(bytes <= limit, name + ': loop or unused arithmetic survived');
        const mem = Buffer.from(memory.buffer);
        const p = 5, out = mem.length - 8;
        for (const word of edges) for (const choice of [0, 1, 0x80000000, 0xffffffff]) {
            for (const n of [0, 1, 0x7fffffff, 0xffffffff]) for (const divisor of [0, 31]) {
                const data = wire(word, choice, divisor);
                mem.fill(0xa5);
                data.copy(mem, p);
                const expected = Buffer.from(mem);
                let value = (word + n - choice) >>> 0;
                for (let i = start; i < stop; ++i) value = (value - delta(n, i, value)) >>> 0;
                let sum = choice;
                for (let i = start; i < stop; ++i) {
                    const base = suffix === 'offset' ? value : sum;
                    sum = (base + delta(n, i, value)) >>> 0;
                }
                if (divisor && word >= 0x80000000 && choice) value = (value + 1) >>> 0;
                if (n) wire(value, sum).copy(expected, out);
                const trap = !n || !divisor;
                const response = trap ? Buffer.alloc(0) : wire(value ^ sum, value, sum);
                compare(native, wire(word, choice, divisor, n), response, trap ? 255 : 0);
                compare(host, Buffer.concat([wire(p, n, out, data.length, out, 8), data]),
                    response, trap ? 65 : 0);
                if (trap) {
                    assert.throws(() => run(p, n, out), WebAssembly.RuntimeError);
                    if (n) ++remainders; else ++divides;
                } else {
                    assert.equal(run(p, n, out) >>> 0, (value ^ sum) >>> 0);
                    ++returns;
                }
                assert.deepEqual(mem, expected, name + ': writes around a reduced loop');
            }
        }
        // The second store faults before the second loop can start.
        // The first stored value must survive exactly as it was reduced.
        mem.fill(0xa5);
        wire(0xffffffff, 0, 1).copy(mem, p);
        const expected = Buffer.from(mem);
        let value = 0;
        for (let i = start; i < stop; ++i) value = (value - delta(1, i, value)) >>> 0;
        expected.writeUInt32LE(value, out + 4);
        assert.throws(() => run(p, 1, out + 4), WebAssembly.RuntimeError);
        assert.deepEqual(mem, expected, name + ': partial destination');
        ++faults;
    }
    assert.deepEqual([returns, divides, remainders, faults], [768, 512, 768, 8]);
    console.log(JSON.stringify({reduce_returns: returns, reduce_early_traps: divides,
        reduce_late_traps: remainders, reduce_faults: faults}));

    // Check the store that seeds a reduction as well as its final value.
    // Vary the operand, address or bound, and check cancellation of a
    // shared XOR against short signed immediates and a wide literal.
    const seeded = [
        ['plus', 195, 0, 3, '+', 'seed', 0],
        ['minus', 195, 0, 4, '-', 'seed', 0],
        ['one', 195, 0, 1, '-', 'seed', 0],
        ['long', 197, 0, 130, '+', 'seed', 0],
        ['wrap', 209, 0xfffffffb, 0xffffffff, '-', 'seed', 0],
        ['empty', 234, 1, 1, '+', 'seed', 0],
        ['operand', 209, 0, 3, '+', 'choice', 0],
        ['address', 209, 0, 3, '-', 'seed', 1],
        ['dynamic', 225, 0, 3, '+', 'seed', 0],
        ['mutate', 200, 0, 3, '+', 'seed', 0],
        ['backedge', 220, 0, 3, '+', 'seed', 0],
        ['wide', 201, 0, 3, '+', 'seed', 0],
    ];
    let checks = 0, before = 0, after = 0;
    for (const [suffix, limit, first, end, op, term, slot] of seeded) {
        const name = 'seeded-' + suffix;
        const file = join(dir, name + '.blade');
        const bits = suffix === 'wide' ? 0x80000001 : suffix === 'minus' ? 0xffffffc0 : 63;
        const init = suffix === 'dynamic'
            ? `(let index (& choice 1))
    (set! (at dst 0) choice)
    (set! (at dst index) seed)`
            : '(set! (at dst 0) seed)';
        // A loop-carried write follows the XOR in source order but can
        // still change its left operand on the next iteration.
        const use = suffix === 'backedge'
            ? `(let (mut value) (type u32))
    (for i 0 2
      (set! value (^ seed mask))
      (set! seed (+ seed n)))`
            : (suffix === 'mutate' ? '(set! seed (+ seed n))\n    ' : '') + '(let value (^ seed mask))';
        writeFileSync(file, `(module Steps
  (export run)
  (import)
  (linear-memory)
  (contract biased (params (x u32)) (returns u32)
    (uses)
    (bounds (stack 128) (steps 256)))
  (fn biased (x)
    (return (^ x 0x80000000)))
  (contract pick (params (x u32) (y u32)) (returns u32)
    (uses)
    (bounds (stack 256) (steps 1024)))
  (fn pick (x y)
    (when (< (biased x) (biased y)) (return (- x y)))
    (return (+ x y)))
  (contract run (params (src (slice u32)) (n u32) (dst (mut-slice u32))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 1024) (steps 8192)))
  (fn run (src n dst)
    (let choice (at src 1))
    (let (mut seed) (type u32 (pick (/ (at src 0) n) choice)))
    (let mask (^ seed ${bits}))
    (set! (at dst 1) choice)
    ${init}
    (for i ${first} ${end}
      (set! (at dst ${slot}) (${op} (at dst ${slot}) ${term})))
    (let (mut sum) (type u32 (+ (at dst 0) n)))
    (for i 0 3
      (set! sum (- sum (+ choice (u32 i)))))
    (set! (at dst 1) (+ (+ sum mask) (at dst 1)))
    ${use}
    (return (% (^ value (^ (at dst 0) (at dst 1))) (at src 2)))))`);
        const exe = join(dir, name + '-x64');
        emit(compiler, ['build', '--nonfunc', file, driver], exe);
        execFileSync(compiler, ['verify', exe]);
        const {host, run, memory, bytes} = portable(file, name, false, true);
        execFileSync(validator, [join(dir, name + '.wasm')]);
        assert(bytes <= limit, name + ': reduction or redundant local survived');
        const heap = Buffer.from(memory.buffer);
        const p = 13, out = heap.length - 8;
        for (const word of edges) for (const choice of [0, 1, 0x80000000, 0xffffffff]) {
            for (const n of [0, 1, 0x7fffffff, 0xffffffff]) for (const d of [0, 31]) {
                const input = wire(word, choice, d);
                heap.fill(0xa5);
                input.copy(heap, p);
                const snapshot = Buffer.from(heap);
                const x = n ? Math.floor(word / n) : 0;
                const seed = ((x | 0) < (choice | 0) ? x - choice : x + choice) >>> 0;
                const result = [choice, choice];
                result[suffix === 'dynamic' ? choice & 1 : 0] = seed;
                const increment = term === 'seed' ? seed : choice;
                for (let i = first; i < end; ++i) {
                    result[slot] = (result[slot] + (op === '+' ? increment : -increment)) >>> 0;
                }
                let sum = (result[0] + n) >>> 0;
                for (let i = 0; i < 3; ++i) sum = (sum - choice - i) >>> 0;
                const mask = seed ^ bits;
                const changed = suffix === 'mutate' || suffix === 'backedge';
                const value = (changed ? seed + n : seed) ^ mask;
                result[1] = (result[1] + sum + mask) >>> 0;
                if (n) wire(...result).copy(snapshot, out);
                const trap = !n || !d;
                const answer = trap ? undefined : ((value ^ result[0] ^ result[1]) >>> 0) % d;
                const expected = trap ? Buffer.alloc(0) : wire(answer, ...result);
                compare(exe, wire(word, choice, d, n), expected, trap ? 255 : 0);
                compare(host, Buffer.concat([wire(p, n, out, input.length, out, 8), input]),
                    expected, trap ? 65 : 0);
                if (trap) {
                    assert.throws(() => run(p, n, out), WebAssembly.RuntimeError);
                    if (n) ++after; else ++before;
                } else {
                    assert.equal(run(p, n, out) >>> 0, answer);
                    ++checks;
                }
                assert.deepEqual(heap, snapshot, name + ': reduction side effects');
            }
        }
    }
    assert.deepEqual([checks, before, after], [1152, 768, 1152]);
    console.log(JSON.stringify({seeded_returns: checks, seeded_early: before, seeded_late: after}));

    // Dropping the unused arithmetic must keep its remainder trap between
    // the two stores. Only the taken arm may evaluate the later divisor.
    // Keep the local when the guard or the update itself reads it. Also
    // check a nonzero default and a body with two assignments.
    const initializers = [
        ['quotient', 110, '(/ word n)', (x, n) => Math.floor(x / n)],
        ['remainder', 110, '(% word n)', (x, n) => x % n],
        ['sum', 113, '(+ (/ word n) choice)', (x, n, y) => Math.floor(x / n) + y],
        ['diff', 113, '(- choice (% word n))', (x, n, y) => y - x % n],
        ['bias', 114, '(/ (+ word 128) n)', (x, n) => Math.floor(((x + 128) >>> 0) / n)],
        ['distance', 113, '(% (- word choice) n)', (x, n, y) => ((x - y) >>> 0) % n],
        ['shift', 113, '(>> (/ word n) 1)', (x, n) => Math.floor(x / n) >>> 1],
        ['product', 113, '(* (% word n) 7)', (x, n) => (x % n) * 7],
        ['nonzero', 118, '(+ value (/ word n))', (x, n) => 17 + Math.floor(x / n)],
        ['increment', 114, '(+ value (/ word n))', (x, n) => Math.floor(x / n)],
        ['check', 114, '(% word n)', (x, n) => x % n],
        ['twice', 114, '(/ word n)', (x, n) => Math.floor(x / n) ^ 63],
    ];
    let complete = 0, firstStore = 0, secondStore = 0;
    for (const [suffix, limit, rhs, compute] of initializers) {
        const name = 'guarded-' + suffix;
        const file = join(dir, name + '.blade');
        const initial = suffix === 'nonzero' ? 17 : 0;
        const test = suffix === 'check' ? '(^ choice value)' : 'choice';
        const extra = suffix === 'twice' ? ' (set! value (^ value 63))' : '';
        writeFileSync(file, `(module Steps
  (export run)
  (import)
  (linear-memory)
  (contract run (params (src (slice u32)) (n u32) (dst (mut-slice u32))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 1024) (steps 8192)))
  (fn run (src n dst)
    (let word (at src 0))
    (let choice (at src 1))
    (set! (at dst 0) word)
    (let ignored (+ (+ (% word (at src 2)) 17) (^ choice 5)))
    (set! (at dst 1) choice)
    (let (mut value) (type u32${initial ? ' ' + initial : ''}))
    (when (!= (& ${test} 1) 0) (set! value ${rhs})${extra})
    (return (^ value (at dst 0)))))`);
        const exe = join(dir, name + '-x64');
        emit(compiler, ['build', '--nonfunc', file, driver], exe);
        execFileSync(compiler, ['verify', exe]);
        const {host, run, memory, bytes} = portable(file, name, false, true);
        execFileSync(validator, [join(dir, name + '.wasm')]);
        assert(bytes <= limit, name + ': guarded initializer grew');
        const heap = Buffer.from(memory.buffer);
        const p = 65531, out = heap.length - 8;
        for (const word of edges) for (const choice of [0, 1, 0x80000000, 0xffffffff]) {
            for (const n of [0, 1, 31, 0xffffffff]) for (const d of [0, 7]) {
                const input = wire(word, choice, d);
                heap.fill(0xa5);
                input.copy(heap, p);
                const snapshot = Buffer.from(heap);
                snapshot.writeUInt32LE(word, out);
                if (d) snapshot.writeUInt32LE(choice, out + 4);
                const taken = (choice & 1) !== 0;
                const trap = !d || (taken && !n);
                const value = !trap && taken ? compute(word, n, choice) : initial;
                const answer = (value ^ word) >>> 0;
                const expected = trap ? Buffer.alloc(0) : wire(answer, word, choice);
                compare(exe, wire(word, choice, d, n), expected, trap ? 255 : 0);
                compare(host, Buffer.concat([wire(p, n, out, input.length, out, 8), input]),
                    expected, trap ? 65 : 0);
                if (trap) {
                    assert.throws(() => run(p, n, out), WebAssembly.RuntimeError);
                    if (d) ++secondStore; else ++firstStore;
                } else {
                    assert.equal(run(p, n, out) >>> 0, answer);
                    ++complete;
                }
                assert.deepEqual(heap, snapshot, name + ': effects before the trap');
            }
        }
        // A missing third word must still fault even when its only reader
        // is the divisor of the discarded expression.
        heap.fill(0xa5);
        wire(42, 0).copy(heap, out);
        const snapshot = Buffer.from(heap);
        snapshot.writeUInt32LE(42, p);
        assert.throws(() => run(out, 1, p), WebAssembly.RuntimeError);
        assert.deepEqual(heap, snapshot, name + ': short source');
    }
    assert.deepEqual([complete, firstStore, secondStore], [1344, 1536, 192]);
    console.log(JSON.stringify({guarded_returns: complete, guarded_first_store: firstStore,
        guarded_second_store: secondStore, guarded_short: initializers.length}));

    // For a write-only loop with no carried state, only the final value
    // reaches memory. A load from the destination or a possible arithmetic
    // trap inside the loop makes earlier iterations observable.
    const byteDriver = join(dir, 'overwrite-byte-main.blade');
    writeFileSync(byteDriver, readFileSync(driver, 'utf8').replace(
        '(window output 1 2)', '(view-as u8 (window output 1 2))'));
    const stores = [
        ['sum', 74, 3, 0, '(+ n (u32 i))', (n, i) => n + i],
        ['difference', 74, 9, 1, '(- (u32 i) n)', (n, i) => i - n],
        ['product', 74, 63, 1, '(* n (u32 i))', Math.imul],
        ['repeat', 77, 4, 0, '(^ (+ n (u32 i)) (u32 i))', (n, i) => (n + i) ^ i],
        ['constant', 75, 5, 0, '(+ n 8192)', n => n + 8192],
        ['shift', 74, 32, 1, '(>> n (u32 i))', (n, i) => n >>> i],
        ['temporary', 82, 6, 0, '(^ t (+ t 7))', (n, i) => (n ^ i) ^ ((n ^ i) + 7)],
        ['byte-xor', 78, 7, 3, '(^ n (u32 i))', (n, i) => n ^ i],
        ['byte-mask', 82, 18, 7, '(& n (+ (u32 i) 255))', (n, i) => n & (i + 255)],
        ['byte-or', 81, 25, 5, '(| n (* (u32 i) 7))', (n, i) => n | (i * 7)],
        ['carried', 95, 5, 0, '(* (+ (at dst 0) n) 3)', (n, i, x) => (n + x) * 3],
        ['quotient', 92, 6, 0, '(/ n (^ (u32 i) n))',
            (n, i) => i === n ? null : Math.floor(n / ((i ^ n) >>> 0))],
        ['remainder', 92, 4, 1, '(% n (- (u32 i) n))',
            (n, i) => i === n ? null : n % ((i - n) >>> 0)],
    ];
    let written = 0, interrupted = 0, lateFault = 0;
    for (const [suffix, limit, end, slot, rhs, step] of stores) {
        const name = 'overwrite-' + suffix;
        const file = join(dir, name + '.blade');
        const byte = suffix.startsWith('byte-');
        const width = byte ? 1 : 4;
        const setup = suffix === 'temporary' ? '(let t (^ n (u32 i))) ' : '';
        writeFileSync(file, `(module Steps
  (export run)
  (import)
  (linear-memory)
  (contract run (params (src (slice u32)) (n u32) (dst (mut-slice ${byte ? 'u8' : 'u32'}))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 1024) (steps 8192)))
  (fn run (src n dst)
    (for i 0 ${end}
      ${setup}(set! (at dst ${slot}) ${byte ? `(u8 ${rhs})` : rhs}))
    (return (% (u32 (at dst ${slot})) (at src 0)))))`);
        const exe = join(dir, name + '-x64');
        emit(compiler, ['build', '--nonfunc', file, byte ? byteDriver : driver], exe);
        execFileSync(compiler, ['verify', exe]);
        const {host, run, memory, bytes} = portable(file, name, false, true);
        execFileSync(validator, [join(dir, name + '.wasm')]);
        assert(bytes <= limit, name + ': overwrite loop grew');
        const heap = Buffer.from(memory.buffer);
        const p = 7, out = heap.length - 8;
        for (const word of edges) for (const mask of [0, 255, 0x55555555, 0xfffffffc]) {
            const n = (word ^ mask) >>> 0;
            for (const d of edges) {
                const input = wire(d, word, mask);
                heap.fill(0xa5);
                heap.fill(0, out);
                input.copy(heap, p);
                const snapshot = Buffer.from(heap);
                let value = 0, failed = false;
                for (let i = 0; i < end; ++i) {
                    const next = step(n, i, value);
                    if (next === null) { failed = true; break; }
                    value = byte ? next & 255 : next >>> 0;
                    snapshot.writeUIntLE(value, out + width * slot, width);
                }
                const trap = failed || !d;
                const response = trap ? Buffer.alloc(0)
                    : Buffer.concat([wire(value % d), snapshot.subarray(out)]);
                compare(exe, wire(d, word, mask, n), response, trap ? 255 : 0);
                compare(host, Buffer.concat([wire(p, n, out, input.length, out, 8), input]),
                    response, trap ? 65 : 0);
                if (trap) {
                    assert.throws(() => run(p, n, out), WebAssembly.RuntimeError);
                    if (failed) ++interrupted; else ++lateFault;
                } else {
                    assert.equal(run(p, n, out) >>> 0, value % d);
                    ++written;
                }
                assert.deepEqual(heap, snapshot, name + ': effects at loop exit');
            }
        }
        // A one-byte overrun must trap at the first access. No byte
        // of a partially in-bounds word may be modified.
        const before = Buffer.from(heap);
        const short = heap.length + 1 - width * (slot + 1);
        assert.throws(() => run(p, 42, short), WebAssembly.RuntimeError);
        assert.deepEqual(heap, before, name + ': short destination');
    }
    assert.deepEqual([written, interrupted, lateFault], [2870, 48, 410]);
    console.log(JSON.stringify({overwrite_returns: written, overwrite_mid: interrupted,
        overwrite_late: lateFault, overwrite_short: stores.length}));

    // Both candidate results may be computed eagerly only if neither can
    // fault. Cover every unsigned comparison, both short and longer arms,
    // and two controls that must still skip the untaken operation.
    const tails = [
        ['lt', '<', v => v < 31], ['gt', '>', v => v > 31],
        ['le', '<=', v => v <= 31], ['ge', '>=', v => v >= 31],
        ['eq', '==', v => v === 31], ['ne', '!=', v => v !== 31],
        ['load', '<', v => v < 31], ['div', '>=', v => v >= 31],
    ];
    let ready = 0, priorFault = 0, afterFault = 0, armFault = 0;
    function exerciseTail(suffix, limit, body, model, helper = '', nativeHelper = helper) {
        const name = 'tail-' + suffix;
        const file = join(dir, name + '.blade');
        const kernel = defs => `(module Steps
  (export run)
  (import)
  (linear-memory)
  ${defs}
  (contract run (params (src (slice u32)) (n u32) (dst (mut-slice u32))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 1024) (steps 8192)))
  (fn run (src n dst)
    ${body}))`;
        writeFileSync(file, kernel(helper));
        const native = nativeHelper === helper ? file : join(dir, name + '-native.blade');
        if (native !== file) writeFileSync(native, kernel(nativeHelper));
        const exe = join(dir, name + '-x64');
        emit(compiler, ['build', '--nonfunc', native, driver], exe);
        execFileSync(compiler, ['verify', exe]);
        const {host, run, memory, bytes} = portable(file, name, false, true);
        execFileSync(validator, [join(dir, name + '.wasm')]);
        assert(bytes <= limit, name + ': tail lowering grew');
        const heap = Buffer.from(memory.buffer);
        const p = 7, out = heap.length - 8;
        for (const word of edges) for (const n of [0, 1, 31, 0xffffffff]) {
            for (const d of edges) {
                const input = wire(word, d, n);
                heap.fill(0xa5);
                heap.fill(0, out);
                input.copy(heap, p);
                const snapshot = Buffer.from(heap);
                const answer = model(word, n, d, snapshot.subarray(out));
                const trap = answer === null;
                const response = trap ? Buffer.alloc(0)
                    : Buffer.concat([wire(answer), snapshot.subarray(out)]);
                compare(exe, wire(word, d, n, n), response, trap ? 255 : 0);
                compare(host, Buffer.concat([wire(p, n, out, input.length, out, 8), input]),
                    response, trap ? 65 : 0);
                if (trap) assert.throws(() => run(p, n, out), WebAssembly.RuntimeError);
                else {
                    assert.equal(run(p, n, out) >>> 0, answer >>> 0);
                    ++ready;
                }
                assert.deepEqual(heap, snapshot, name + ': exact memory at exit');
            }
        }
        return {run, heap};
    }
    for (const [suffix, op, take] of tails) {
        const load = suffix === 'load', div = suffix === 'div';
        const longer = suffix === 'eq' || suffix === 'ne';
        const yes = load ? '(at src 2)' : longer ? '(- n (+ v 7))' : '(- n v)';
        const no = div ? '(/ v n)' : '(^ v 17)';
        const {run, heap} = exerciseTail(suffix, longer || load || div ? 81 : 78,
            `(let v (^ (at src 0) (at src 1)))
    (when (${op} v 31) (return ${yes}))
    (return ${no})`, (word, n, d) => {
            const v = (word ^ d) >>> 0;
            if (take(v)) return load ? n : n - v - (longer ? 7 : 0);
            if (!div) return v ^ 17;
            if (n) return Math.floor(v / n);
            ++armFault;
            return null;
        });
        if (load) {
            // The third input word is out of bounds only on the taken arm.
            const short = heap.length - 8;
            wire(32, 0).copy(heap, short);
            assert.equal(run(short, 1, 5), 32 ^ 17);
            wire(30, 0).copy(heap, short);
            const snapshot = Buffer.from(heap);
            assert.throws(() => run(short, 1, 5), WebAssembly.RuntimeError);
            assert.deepEqual(heap, snapshot);
        }
    }

    // Even if a quotient or remainder dies, its divisor still has to be
    // evaluated and checked in order, including after the last loop store.
    for (const first of ['/', '%']) for (const last of ['/', '%']) {
        for (const live of first === last ? [false, true] : [false]) {
            const suffix = (first === '/' ? 'div' : 'rem') + (last === '/' ? '-div' : '-rem');
            const {run, heap} = exerciseTail(suffix + (live ? '-live' : ''), live ? 126 : 130,
                `(let x (^ (at src 0) n))
    (let early (${first} x n))
    (set! (at dst 0) x)
    (for i 0 3 (set! (at dst 1) (+ n (u32 i))))
    (let y (^ (at dst 1) n))
    (set! (at dst 1) y)
    (let late (${last} y (at src 1)))
    (return ${live ? '(+ early late)' : '(^ (at dst 0) (at dst 1))'})`,
                (word, n, d, dest) => {
                    if (!n) { ++priorFault; return null; }
                    const x = (word ^ n) >>> 0, y = ((n + 2) ^ n) >>> 0;
                    wire(x, y).copy(dest);
                    if (!d) { ++afterFault; return null; }
                    if (!live) return x ^ y;
                    return first === '/' ? Math.floor(x / n) + Math.floor(y / d) : x % n + y % d;
                });
            const short = heap.length - 7;
            wire(9, 5).copy(heap, 7);
            const snapshot = Buffer.from(heap);
            snapshot.writeUInt32LE(9 ^ 7, short);
            assert.throws(() => run(7, 7, short), WebAssembly.RuntimeError);
            assert.deepEqual(heap, snapshot, suffix + ': partial output');
        }
    }
    assert.deepEqual([ready, priorFault, afterFault, armFault], [3042, 384, 144, 14]);
    console.log(JSON.stringify({tail_returns: ready, tail_early: priorFault,
        tail_after_loop: afterFault, tail_arms: armFault}));

    // A successful store supplies a terminal reload only at the same
    // address. Force signed offset cancellation and two-byte constants,
    // then change the read address to keep the subtraction after the store.
    const priorReady = ready;
    let beforeWrites = 0, midWrites = 0, afterWrites = 0;
    for (const [tag, lhs, outer, rhs, delta] of [
        ['cancel', '+', '+', '-', 0], ['wide', '+', '-', '-', 126],
        ['negative', '-', '+', '-', -126], ['difference', '-', '-', '+', -126],
    ]) {
        exerciseTail('offset-' + tag, delta === 0 ? 68 : 72,
            `(set! (at dst 1) (${outer} (${lhs} (at src 0) 63) (${rhs} n 63)))
    (return (at dst 1))`, (word, n, d, dest) => {
                const answer = ((outer === '+' ? word + n : word - n) + delta) >>> 0;
                dest.writeUInt32LE(answer, 4);
                return answer;
            });
    }
    for (const op of ['+', '-']) {
        const tag = op === '+' ? 'plus' : 'minus';
        const {run, heap} = exerciseTail('reverse-' + tag, 75,
            `(let v (${op} (at src 0) n))
    (set! (at dst 0) 19)
    (return (- (at src 1) v))`, (word, n, d, dest) => {
                dest.writeUInt32LE(19);
                return d - (op === '+' ? word + n : word - n);
            });
        // The second read can alias the store or fail after it.
        wire(9, 4).copy(heap, 11);
        assert.equal(run(11, 3, 15), 19 - (op === '+' ? 12 : 6));
        const short = heap.length - 4;
        const snapshot = Buffer.from(heap);
        snapshot.writeUInt32LE(19, 11);
        assert.throws(() => run(short, 3, 11), WebAssembly.RuntimeError);
        assert.deepEqual(heap, snapshot);

        // Only the second actual is a direct local. Its read-only binding
        // may be shared with the caller without leaving a spare tee.
        exerciseTail('argument-' + tag, 66,
            `(set! (at dst 0) n)
    (return (mix (at src 0) n))`, (word, n, d, dest) => {
                dest.writeUInt32LE(n);
                return op === '+' ? word + n : word - n;
            }, `(contract mix (params (x u32) (k u32)) (returns u32)
    (uses)
    (bounds (stack 64) (steps 64)))
  (fn mix (x k)
    (return (${op} x k)))`);
    }
    // A comparison produces zero or one. The upper limit of one must
    // still keep the false arm, whereas two makes that arm unreachable.
    for (const limit of [1, 2]) {
        exerciseTail('boolean-' + limit, limit === 1 ? 75 : 66,
            `(let v (u32 (< (at src 0) n)))
    (when (< v ${limit}) (return (- n v)))
    (return (^ v 29))`, (word, n) => {
                const v = Number(word < n);
                return v < limit ? n - v : v ^ 29;
            });
    }
    // An invariant divisor can trap on the first iteration. An index-
    // dependent one can instead trap halfway through the stores; when
    // a load supplies the dividend, an alias changes the next iteration.
    for (const op of ['/', '%']) for (const mode of ['fixed', 'index', 'load']) {
        const name = (op === '/' ? 'div-' : 'rem-') + mode;
        const dividend = mode === 'load' ? '(at src 0)' : '(^ n 13)';
        const divisor = mode === 'index' ? '(- n (u32 i))' : 'n';
        const divide = (x, y) => op === '/' ? Math.floor(x / y) : x % y;
        const step = (i, v) => (i + (v ^ (v + 5))) >>> 0;
        const {run, heap} = exerciseTail('carry-' + name, {fixed: 79, index: 109, load: 96}[mode],
            `(for i 0 4
      (let v (${op} ${dividend} ${divisor}))
      (set! (at dst 0) (+ (u32 i) (^ v (+ v 5)))))
    ${mode === 'index' ? '(let late (' + op + ' n (at src 1)))' : ''}
    (return (at dst 0))`, (word, n, d, dest) => {
                for (let i = 0; i < 4; ++i) {
                    const divisor = (mode === 'index' ? n - i : n) >>> 0;
                    if (!divisor) {
                        if (i) ++midWrites; else ++beforeWrites;
                        return null;
                    }
                    const v = divide(mode === 'load' ? word : (n ^ 13) >>> 0, divisor);
                    dest.writeUInt32LE(step(i, v));
                }
                if (mode === 'index' && !d) { ++afterWrites; return null; }
                return dest.readUInt32LE();
            });
        if (mode === 'load') {
            heap.fill(0x5a);
            const snapshot = Buffer.from(heap);
            for (let i = 0; i < 4; ++i) {
                snapshot.writeUInt32LE(step(i, divide(snapshot.readUInt32LE(7), 3)), 9);
            }
            assert.equal(run(7, 3, 9) >>> 0, snapshot.readUInt32LE(9));
            assert.deepEqual(heap, snapshot);
        }
    }
    assert.deepEqual([ready - priorReady, beforeWrites, midWrites, afterWrites], [3552, 384, 128, 32]);
    console.log(JSON.stringify({carry_returns: ready - priorReady, carry_early: beforeWrites,
        carry_during: midWrites, carry_after: afterWrites}));

    // A word divided by its successor is zero except at UINT32_MAX.
    // A discarded load between those uses must still fault. A boolean
    // numerator cannot wrap its successor, even if that load faults.
    const beforeScalar = ready;
    let scalarEarly = 0, scalarLate = 0;
    for (const [tag, op, value] of [
        ['sum', '+', (x, y) => x + y], ['diff', '-', (x, y) => x - y],
        ['xor', '^', (x, y) => x ^ y], ['test', '<', (x, y) => Number(x < y)],
    ]) {
        const {run, heap} = exerciseTail('next-' + tag, op === '<' ? 68 : 71,
            `(let v (u32 (${op} (at src 0) n)))
    (let ignored (at dst 1))
    (return (/ v (+ v 1)))`, (word, n) => {
                if ((value(word, n) >>> 0) !== 0xffffffff) return 0;
                ++scalarEarly;
                return null;
            });
        heap.fill(0);
        assert.throws(() => run(7, 0, heap.length - 7), WebAssembly.RuntimeError);
        assert.deepEqual(heap, Buffer.alloc(heap.length));
    }

    // A positive effective shift erases the high copy of a comparison.
    // A shift by zero, or a wider input, must still combine both copies.
    for (const [tag, op, count, combine] of [
        ['xor', '^', 31, (x, y) => x ^ y], ['minus', '-', 1, (x, y) => x - y],
        ['or', '|', 7, (x, y) => x | y], ['plus', '+', 2, (x, y) => x + y],
        ['zero', '^', 0, (x, y) => x ^ y], ['word', '^', 3, (x, y) => x ^ y],
    ]) {
        const op1 = tag === 'word' ? '+' : '<=';
        exerciseTail('narrow-' + tag, tag === 'zero' || tag === 'word' ? 74 : 68,
            `(let v (u32 (${op1} (at src 0) n)))
    (set! (at dst 1) v)
    (return (${op} v (>> v ${count})))`, (word, n, d, dest) => {
                const v = tag === 'word' ? (word + n) >>> 0 : Number(word <= n);
                dest.writeUInt32LE(v, 4);
                return combine(v, v >>> count);
            });
    }

    // The explicit trap intrinsic belongs to the linear-memory targets.
    // Only a comparison is known to be one after its zero guard passes.
    let kept = 0, rejected = 0;
    for (const [tag, op, mask] of [['odd', '<', 13], ['even', '<', 42], ['word', '^', 13]]) {
        const name = 'predicate-' + tag, file = join(dir, name + '.blade');
        writeFileSync(file, `(module Predicate
  (export run)
  (import)
  (linear-memory)
  (contract run (params (p u32) (n u32) (out u32)) (returns u32)
    (uses)
    (bounds (stack 256) (steps 8192)))
  (fn run (p n out)
    (let v (u32 (${op} (load32 p 0) n)))
    (when (== v 0) (trap))
    (store32 out 4 7)
    (return (+ v (^ v ${mask})))))`);
        const {host, bytes, run, memory} = portable(file, name, false, true);
        execFileSync(validator, [join(dir, name + '.wasm')]);
        assert(bytes <= (op === '<' ? 73 : 81), name + ': guard grew');
        const heap = Buffer.from(memory.buffer);
        for (const x of edges) for (const y of edges) {
            const v = op === '<' ? Number(x < y) : (x ^ y) >>> 0;
            heap.fill(0xa5);
            heap.writeUInt32LE(x, 7);
            const after = Buffer.from(heap);
            const input = wire(7, y, 17, 4, 21, 4, x);
            if (!v) {
                compare(host, input, Buffer.alloc(0), 65);
                assert.throws(() => run(7, y, 17), WebAssembly.RuntimeError);
                ++rejected;
            } else {
                const answer = (v + (v ^ mask)) >>> 0;
                compare(host, input, wire(answer, 7));
                assert.equal(run(7, y, 17) >>> 0, answer);
                after.writeUInt32LE(7, 21);
                ++kept;
            }
            assert.deepEqual(heap, after);
        }
    }
    assert.deepEqual([kept, rejected], [112, 80]);

    // A pure arm can be evaluated eagerly. Division on the untaken
    // path cannot. A taken arm with a zero divisor traps before writing.
    for (const [tag, op, evalArm] of [
        ['mask', '^', (x, n) => x ^ n], ['sum', '+', (x, n) => x + n],
        ['ratio', '/', (x, n) => Math.floor(x / n)],
    ]) {
        exerciseTail('conditional-' + tag, op === '/' ? 84 : 77,
            `(let (mut v) (type u32))
    (when (< (at src 1) 31) (set! v (${op} 37 n)))
    (set! (at dst 0) v)
    (return (- v 7))`, (word, n, d, dest) => {
                if (d < 31 && op === '/' && !n) { ++scalarEarly; return null; }
                const v = d < 31 ? evalArm(37, n) >>> 0 : 0;
                dest.writeUInt32LE(v);
                return v - 7;
            });
    }
    for (const [tag, op] of [['sum', '+'], ['diff', '-']]) {
        exerciseTail('late-next-' + tag, 98,
            `(for i 0 2 (set! (at dst i) (+ (at src 0) (u32 i))))
    (let v (${op} (at src 1) n))
    (return (/ v (+ v 1)))`, (word, n, d, dest) => {
                wire(word, word + 1).copy(dest);
                if (((op === '+' ? d + n : d - n) >>> 0) !== 0xffffffff) return 0;
                ++scalarLate;
                return null;
            });
    }
    assert.deepEqual([ready - beforeScalar, scalarEarly, scalarLate], [3744, 64, 32]);
    console.log(JSON.stringify({scalar_returns: ready - beforeScalar, scalar_early: scalarEarly,
        scalar_after: scalarLate, guarded_pairs: kept, guarded_traps: rejected}));

    // Keep the repeated local live on both sides of a scaled difference.
    // Include cancellation, a negative bias and a two-byte coefficient.
    const beforeTerms = ready;
    let termEarly = 0, termLate = 0;
    for (const [tag, outer, inner, count, bias, limit] of [
        ['cancel', '+', '-', 3, 4, 62], ['negative', '-', '+', 2, 63, 65],
        ['wide', '-', '-', 63, 7, 66], ['unit', '+', '+', 1, 17, 65],
    ]) {
        exerciseTail('term-' + tag, limit,
            `(let v (${outer} (+ (at src 0) 7) (${inner} n 3)))
    (return (- v (+ (* n ${count}) ${bias})))`, (word, n) => {
                const rhs = inner === '+' ? n + 3 : n - 3;
                const v = word + 7 + (outer === '+' ? rhs : -rhs);
                return v - Math.imul(n, count) - bias;
            });
    }

    // Neither the comparison's bit nor the input local needs a spill.
    // A subtraction detects an accidental swap of the two stack operands.
    for (const op of ['-', '^']) {
        exerciseTail('bit-' + (op === '-' ? 'minus' : 'xor'), 62,
            `(let v (u32 (>= (at src 0) n)))
    (when (< v 7) (return (${op} n v)))
    (return (+ v 31))`, (word, n) => {
                const v = Number(word >= n);
                return op === '-' ? n - v : n ^ v;
            });
    }

    // The value of a discarded dividend is irrelevant. Its load and
    // the divisor are not: a late fault keeps both completed stores.
    for (const op of ['/', '%']) for (const late of [false, true]) {
        const name = (op === '/' ? 'div' : 'rem') + (late ? '-late' : '-early');
        const {run, heap} = exerciseTail('unused-' + name, late ? 103 : 72,
            `${late ? '(for i 0 2 (set! (at dst i) (+ n (u32 i))))' : ''}
    (let ignored (${op} (^ (at src 0) 7) ${late ? '(- n 1)' : 'n'}))
    (set! (at dst 1) 23)
    (return (at src 1))`, (word, n, d, dest) => {
                if (late) wire(n, n + 1).copy(dest);
                if (n === Number(late)) {
                    if (late) ++termLate; else ++termEarly;
                    return null;
                }
                dest.writeUInt32LE(23, 4);
                return d;
            });
        heap.fill(0x5a);
        const after = Buffer.from(heap);
        if (late) wire(3, 4).copy(after, 11);
        assert.throws(() => run(heap.length - 3, 3, 11), WebAssembly.RuntimeError);
        assert.deepEqual(heap, after, name + ': missing dividend load');
    }

    // Remainders cannot reach all ones. Sums and differences can, so
    // adding one to a folded offset must preserve the wrapping divisor.
    for (const [tag, expr, value] of [
        ['rem', '(% (at src 0) n)', (x, n) => n ? x % n : null],
        ['masked', '(& (% (at src 0) n) 31)', (x, n) => n ? (x % n) & 31 : null],
        ['sum', '(+ (at src 0) (- n 1))', (x, n) => x + n - 1],
        ['diff', '(- (at src 0) (+ n 1))', (x, n) => x - n - 1],
    ]) {
        const {run, heap} = exerciseTail('quotient-' + tag, tag === 'rem' || tag === 'masked' ? 68 : 71,
            `(let v ${expr})
    (let ignored (at dst 1))
    (return (/ v (+ v 1)))`, (word, n) => {
                const v = value(word, n);
                if (v !== null && (v >>> 0) !== 0xffffffff) return 0;
                ++termEarly;
                return null;
            });
        heap.fill(0);
        assert.throws(() => run(7, 3, heap.length - 7), WebAssembly.RuntimeError);
        assert.deepEqual(heap, Buffer.alloc(heap.length));
    }
    assert.deepEqual([ready - beforeTerms, termEarly, termLate], [3144, 312, 128]);
    console.log(JSON.stringify({term_returns: ready - beforeTerms, term_early: termEarly,
        term_after: termLate}));

    // A false comparison returns the signed bias alone. Only the other
    // path may touch the divisor. Check every comparison and both signs,
    // including the one-byte boundary and two-byte near misses.
    const beforeBias = ready;
    let biasEarly = 0, biasLate = 0;
    for (const [tag, op, take] of tails.slice(0, 6)) {
        for (const [sign, bias] of [['+', 1], ['-', 63]]) {
            const plus = sign === '+';
            const name = 'bias-' + tag + (plus ? '-div' : '-rem');
            const {run, heap} = exerciseTail(name, 72,
                `(let (mut v) (type u32))
    (when (${op} n 31) (set! v (${plus ? '/' : '%'} (at src 0) (at src 1))))
    (return (${sign} v ${bias}))`, (word, n, d) => {
                    if (!take(n)) return plus ? bias : -bias;
                    if (!d) { ++biasEarly; return null; }
                    return plus ? Math.floor(word / d) + bias : word % d - bias;
                });
            const short = heap.length - 4;
            const snapshot = Buffer.from(heap);
            assert.equal(run(short, edges.find(n => !take(n)), 7), plus ? bias : -bias);
            assert.throws(() => run(short, edges.find(take), 7), /memory access out of bounds/);
            assert.deepEqual(heap, snapshot);
        }
    }
    for (const sign of ['+', '-']) for (const late of [false, true]) {
        const name = 'bias-' + (sign === '+' ? 'sum' : 'diff') + (late ? '-loop' : '-wide');
        const bias = late ? 63 : 65;
        exerciseTail(name, late ? 104 : 77,
            `${late ? '(for i 0 2 (set! (at dst i) (+ n (u32 i))))' : ''}
    (let (mut v) (type u32))
    (when (< n 31) (set! v (/ (at src 0) (at src 1))))
    (return (${sign} v ${bias}))`, (word, n, d, dest) => {
                if (late) wire(n, n + 1).copy(dest);
                if (n < 31 && !d) {
                    if (late) ++biasLate; else ++biasEarly;
                    return null;
                }
                return (n < 31 ? Math.floor(word / d) : 0) + (sign === '+' ? bias : -bias);
            });
    }
    assert.deepEqual([ready - beforeBias, biasEarly, biasLate], [3840, 224, 32]);
    console.log(JSON.stringify({bias_returns: ready - beforeBias, bias_early: biasEarly,
        bias_after: biasLate}));

    // Complex arguments still arrive in parameter order. Check both the
    // standalone helper and a discarded word following a live word. Only
    // total arithmetic may move across the discarded read.
    const beforePairs = ready;
    let shortPairs = 0;
    for (const [name, op, apply] of [
        ['add', '+', (a, b) => a + b], ['sub', '-', (a, b) => a - b],
        ['mul', '*', Math.imul], ['xor', '^', (a, b) => a ^ b],
        ['shl', '<<', (a, b) => a << b], ['shr', '>>', (a, b) => a >>> b],
    ]) {
        exerciseTail('args-' + name, 78,
            `(let v (combine (^ n 3) (& (+ n 11) 31)))
    (set! (at dst 0) 8)
    (return (- (at src 0) v))`, (word, n, d, dest) => {
                wire(8).copy(dest);
                return word - apply(n ^ 3, (n + 11) & 31);
            }, `(contract combine (params (a u32) (b u32)) (returns u32)
    (uses)
    (bounds (stack 64) (steps 64)))
  (fn combine (a b)
    (return (${op} a b)))`);

        const {run, heap} = exerciseTail('pair-' + name, 81,
            `(let v (${op} (at src 0) (& (+ n 5) 31)))
    (let y (^ v 29))
    (let ignored (at src 1))
    (set! (at dst 0) (- y v))
    (return (^ v y))`, (word, n, d, dest) => {
                const v = apply(word, (n + 5) & 31) >>> 0, y = v ^ 29;
                wire(y - v).copy(dest);
                return v ^ y;
            });
        const before = Buffer.from(heap);
        for (let short = 1; short <= 7; ++short) {
            assert.throws(() => run(heap.length - short, 7, 5), /memory access out of bounds/);
            ++shortPairs;
            assert.deepEqual(heap, before);
        }
    }

    // An intervening arithmetic trap wins over the second memory fault.
    // The late arithmetic uses a fresh read after both stores.
    let pairEarly = 0, pairLate = 0;
    for (const first of ['/', '%']) for (const last of ['/', '%']) {
        const suffix = (first === '/' ? 'div' : 'rem') + (last === '/' ? '-div' : '-rem');
        const {run, heap} = exerciseTail('order-' + suffix, 103,
            `(let v (${first} (at src 0) n))
    (let ignored (at src 1))
    (for i 0 2 (set! (at dst i) (+ v (u32 i))))
    (return (${last} v (at src 1)))`, (word, n, d, dest) => {
                if (!n) { ++pairEarly; return null; }
                const v = first === '/' ? Math.floor(word / n) : word % n;
                wire(v, v + 1).copy(dest);
                if (!d) { ++pairLate; return null; }
                return last === '/' ? Math.floor(v / d) : v % d;
            });
        const short = heap.length - 4;
        const before = Buffer.from(heap);
        assert.throws(() => run(short, 0, 7), first === '/' ? /divide by zero/ : /remainder by zero/);
        assert.deepEqual(heap, before);
        assert.throws(() => run(short, 1, 7), /memory access out of bounds/);
        shortPairs += 2;
        assert.deepEqual(heap, before);
    }
    assert.deepEqual([ready - beforePairs, pairEarly, pairLate, shortPairs], [3744, 256, 96, 50]);
    console.log(JSON.stringify({pair_returns: ready - beforePairs, pair_early: pairEarly,
        pair_after: pairLate, pair_short: shortPairs}));

    // A comparison may feed an early return, or survive two loop writes
    // before a fault. Check odd and even masks and both paths at 31.
    const beforeGuards = ready;
    let guardEarly = 0, guardLate = 0;
    for (const [tag, op, take] of tails.slice(0, 6)) {
        for (const loop of [false, true]) {
            const name = 'guard-' + tag + (loop ? '-loop' : '-early');
            const mask = loop ? 62 : 29;
            exerciseTail(name, loop ? 119 : 91,
                `(let v (u32 (${op} (at src 0) 31)))
    ${loop ? '(for i 0 2 (set! (at dst i) (+ n (u32 i))))' : ''}
    (when (== v 0) (return (${loop ? '%' : '/'} n (at src 1))))
    (set! (at dst 0) v)
    (return (+ v (^ v ${mask})))`, (word, n, d, dest) => {
                    if (loop) wire(n, n + 1).copy(dest);
                    if (take(word)) {
                        wire(1).copy(dest);
                        return 1 + (1 ^ mask);
                    }
                    if (d) return loop ? n % d : Math.floor(n / d);
                    if (loop) ++guardLate; else ++guardEarly;
                    return null;
                });
        }
    }

    // The first comparison lowers to eqz. Keep a second test when its
    // input is an arbitrary word, even when both paths return a tiny sum.
    for (const [tag, op, apply] of [
        ['zero', '==', x => Number(!x)], ['nonzero', '!=', x => Number(!!x)],
        ['sum', '+', x => x], ['difference', '-', x => x],
    ]) {
        exerciseTail('guard-' + tag, 91,
            `(let v (u32 (${op} (at src 0) 0)))
    (when (== v 0) (return (- (at src 1) n)))
    (set! (at dst 1) v)
    (return (+ v (^ v 25)))`, (word, n, d, dest) => {
                const v = apply(word);
                if (!v) return d - n;
                wire(v).copy(dest, 4);
                return v + (v ^ 25);
            });
    }
    assert.deepEqual([ready - beforeGuards, guardEarly, guardLate], [3904, 96, 96]);
    console.log(JSON.stringify({guard_returns: ready - beforeGuards, guard_early: guardEarly,
        guard_late: guardLate}));

    // The quotient is zero for every bounded dividend here. Its two
    // intermediate words are dead, but a failed remainder must still
    // precede a short second read. Full-width values can wrap to zero.
    const beforeDead = ready;
    let discardTraps = 0, discardShort = 0;
    for (const [tag, expr, apply, limit] of [
        ['remainder', '(% (at src 0) n)', (x, n) => n ? x % n : null, 67],
        ['test', '(u32 (<= (at src 0) n))', (x, n) => Number(x <= n), 60],
        ['shift', '(>> (at src 0) (& n 31))', (x, n) => x >>> n, 69],
        ['word', '(^ (at src 0) n)', (x, n) => (x ^ n) >>> 0, 66],
    ]) {
        const {run, heap} = exerciseTail('discard-' + tag, limit,
            `(let v ${expr})
    (let ignored (at src 1))
    (return (/ v (+ v 1)))`, (word, n) => {
                const v = apply(word, n);
                if (v !== null && v !== 0xffffffff) return 0;
                ++discardTraps;
                return null;
            });
        const p = heap.length - 4;
        heap.writeUInt32LE(0xffffffff, p);
        const before = Buffer.from(heap);
        for (const n of [0, 1, 31, 0xffffffff]) {
            const first = tag === 'remainder' && !n;
            assert.throws(() => run(p, n, 7), first ? /remainder by zero/ : /out of bounds/);
            assert.deepEqual(heap, before);
            ++discardShort;
        }
    }
    assert.deepEqual([ready - beforeDead, discardTraps, discardShort], [936, 88, 16]);
    console.log(JSON.stringify({discard_returns: ready - beforeDead,
        discard_traps: discardTraps, discard_short: discardShort}));

    // Only an all-ones test may replace XOR with a sum. A live remainder
    // needs the actual bits. The intervening read must still fault first.
    const beforeComplement = ready;
    let wrapped = 0, afterStore = 0, exact = 0;
    for (const offset of [1, 31, 62, 63]) {
        const extra = offset === 63 ? 3 : 0;
        for (const [label, op, rhs, bias, limit] of [
            ['literal', '^', String(offset), () => offset, 63 + extra],
            ['sum', '^', `(+ n ${offset})`, n => n + offset, 66 + extra],
            ['difference', '^', `(- n ${offset})`, n => n - offset, 66 + extra],
            ['union', '|', `(+ n ${offset})`, n => n + offset, 69],
            ['live', '^', `(+ n ${offset})`, n => n + offset, 71],
            ['stored', '^', `(- n ${offset})`, n => n - offset, 83],
        ]) {
            const name = 'complement-' + label + '-' + offset;
            const store = label === 'stored', live = label === 'live';
            const {run, heap} = exerciseTail(name, limit,
                `(let v (${op} (at src 0) ${rhs}))
    ${store ? '(set! (at dst 0) v)' : ''}
    (let ignored (at src 1))
    (return (${live ? '%' : '/'} v (+ v 1)))`, (word, n, d, dest) => {
                    const y = bias(n);
                    const v = (op === '|' ? word | y : word ^ y) >>> 0;
                    if (store) dest.writeUInt32LE(v);
                    if (v !== 0xffffffff) return live ? v : 0;
                    if (store) ++afterStore; else ++wrapped;
                    return null;
                });
            // Force a wrapping successor even when the two complementary
            // operands are absent from the ordinary edge set.
            for (const n of edges) {
                heap.fill(0xa5);
                const ptr = heap.length - 8;
                wire(~bias(n)).copy(heap, ptr);
                const after = Buffer.from(heap);
                if (store) wire(0xffffffff).copy(after, 17);
                assert.throws(() => run(ptr, n, 17), live ? /remainder by zero/ : /divide by zero/);
                assert.deepEqual(heap, after);
                heap.fill(0xa5);
                wire(~bias(n)).copy(heap, ptr + 1);
                const short = Buffer.from(heap);
                if (store) wire(0xffffffff).copy(short, 17);
                assert.throws(() => run(ptr + 1, n, 17), /out of bounds/);
                assert.deepEqual(heap, short);
                exact += 2;
            }
        }
    }
    assert.deepEqual([ready - beforeComplement, wrapped, afterStore, exact], [5904, 192, 48, 384]);
    console.log(JSON.stringify({complement_returns: ready - beforeComplement, complement_wraps: wrapped,
        complement_late: afterStore, complement_priority: exact}));

    // Both sides of the XOR carry offsets. Check cancellation, a signed
    // one-byte immediate at either limit, and sums that need two bytes.
    const beforeBiasPairs = ready;
    let biasWraps = 0, biasPriority = 0;
    for (const left of [0, 1, 7, 63]) for (const sign of ['+', '-']) {
        for (const right of [62, 63, 64, 0xffffffff]) {
            const delta = sign === '+' ? right : -right;
            const label = 'bias-pair-' + left + (sign === '+' ? '-add-' : '-sub-') + right;
            const bias = (left + delta + 1) | 0;
            // n + 64 is encoded as n - (-64). Subtracting one more
            // from that immediate would change its sign on truncation.
            const limit = delta === 64 ? 75 : !bias ? 68 : bias < -64 || bias > 63 ? 72 : 71;
            const {run, heap} = exerciseTail(label, limit,
                `(let v (^ (+ (at src 0) ${left}) (${sign} n ${right})))
    (let ignored (at dst 1))
    (return (/ v (+ v 1)))`, (word, n) => {
                    if (((word + left) ^ (n + delta)) !== -1) return 0;
                    ++biasWraps;
                    return null;
                });
            for (const n of edges) {
                const wrap = ~((n + delta) >>> 0) - left;
                wire(wrap).copy(heap, 7);
                const snapshot = Buffer.from(heap);
                assert.throws(() => run(7, n, heap.length - 8), /divide by zero/);
                assert.throws(() => run(7, n, heap.length - 7), /out of bounds/);
                assert.deepEqual(heap, snapshot);
                wire(wrap + 1).copy(heap, 7);
                assert.equal(run(7, n, heap.length - 8), 0);
                ++biasPriority;
            }
        }
    }
    assert.deepEqual([ready - beforeBiasPairs, biasWraps, biasPriority], [8072, 120, 256]);
    console.log(JSON.stringify({bias_pair_returns: ready - beforeBiasPairs,
        bias_pair_wraps: biasWraps, bias_pair_priority: biasPriority}));

    // Rotation preserves the all-ones test, not the stored value. A
    // fault in the count must still precede the unused destination load.
    // rotr32 is a portable intrinsic. Supply the same operation to the
    // native driver using shifts, keeping the run body identical.
    const nativeRotate = `(contract rotr32 (params (x u32) (n u32)) (returns u32)
    (uses) (bounds (stack 128) (steps 256)))
  (fn rotr32 (x n)
    (return (| (>> x (& n 31)) (<< x (& (- 0 n) 31)))))`;
    const beforeRotated = ready;
    let countTraps = 0, rotatedWraps = 0, rotatedPriority = 0;
    for (const k of [1, 7, 31, 62, 63, 64, 0xffffffc0, 0xffffffff]) {
        // A one-byte signed bias can absorb the successor through +63
        // (flip to subtract -64), but not through +64.
        const wide = Number(k === 64);
        for (const [name, op, count, limit] of [
            ['add', '+', '(+ n 11)', wide ? 71 : 68],
            ['sub', '-', '(- n 3)', k === 0xffffffc0 ? 71 : 68],
            ['xor', '^', '(^ n 17)', wide ? 72 : 68],
            ['fault', '+', '(/ 9 n)', 77],
            ['store', '^', 'n', 83 + wide],
        ]) {
            const stored = name === 'store', checked = name === 'fault';
            const {run, heap} = exerciseTail('rotated-' + name + '-' + k, limit,
                `(let v (rotr32 (${op} (at src 0) ${k}) ${count}))
    ${stored ? '(set! (at dst 0) v)' : ''}
    (let ignored (at dst 1))
    (return (/ v (+ v 1)))`, (word, n, d, dest) => {
                    if (checked && !n) {
                        ++countTraps;
                        return null;
                    }
                    const x = (op === '+' ? word + k : op === '-' ? word - k : word ^ k) >>> 0;
                    if (stored) dest.writeUInt32LE(((x >>> n) | (x << -n)) >>> 0);
                    if (x !== 0xffffffff) return 0;
                    ++rotatedWraps;
                    return null;
                }, '', nativeRotate);
            for (const n of edges) for (const short of [false, true]) {
                const out = heap.length - (short ? 7 : 8);
                heap.fill(0xa5);
                wire(op === '-' ? k - 1 : ~k).copy(heap, 7);
                const snapshot = Buffer.from(heap);
                if (stored) snapshot.writeUInt32LE(0xffffffff, out);
                const early = checked && !n;
                assert.throws(() => run(7, n, out), short && !early ? /out of bounds/ : /divide by zero/);
                assert.deepEqual(heap, snapshot);
                ++rotatedPriority;
            }
        }
    }
    assert.deepEqual([ready - beforeRotated, countTraps, rotatedWraps, rotatedPriority],
        [9576, 512, 152, 640]);
    console.log(JSON.stringify({rotated_returns: ready - beforeRotated, count_traps: countTraps,
        rotated_wraps: rotatedWraps, rotated_priority: rotatedPriority}));

    // v % d cannot reach UINT32_MAX, so the successor quotient is
    // zero. Only the arithmetic on the dividend can disappear: the
    // source load, remainder trap and destination load stay in order.
    const beforeNumerators = ready;
    let zeroDivisors = 0, numeratorPriority = 0;
    for (const [name, op] of [['add', '+'], ['sub', '-'], ['xor', '^'], ['mul', '*']]) {
        for (const k of [1, 7, 31, 63]) for (const shift of [0, 1]) {
            const divisor = shift ? '(- n 1)' : 'n';
            const label = 'dead-numerator-' + name + '-' + k + '-' + shift;
            const {run, heap} = exerciseTail(label, shift ? 70 : 67,
                `(let v (% (${op} (at src 0) ${k}) ${divisor}))
    (let ignored (at dst 1))
    (return (/ v (+ v 1)))`, (word, n) => {
                    if (n !== shift) return 0;
                    ++zeroDivisors;
                    return null;
                });
            for (const word of edges) {
                wire(word).copy(heap, 7);
                const snapshot = Buffer.from(heap);
                const bad = heap.length - 3;
                assert.throws(() => run(bad, shift, bad), /out of bounds/);
                assert.throws(() => run(7, shift, bad), /remainder by zero/);
                assert.throws(() => run(7, shift + 1, bad), /out of bounds/);
                assert.equal(run(7, shift + 1, heap.length - 8), 0);
                assert.deepEqual(heap, snapshot);
                ++numeratorPriority;
            }
        }
    }
    assert.deepEqual([ready - beforeNumerators, zeroDivisors, numeratorPriority], [6144, 2048, 256]);
    console.log(JSON.stringify({numerator_returns: ready - beforeNumerators,
        numerator_traps: zeroDivisors, numerator_priority: numeratorPriority}));

    // A signed LEB grows at 2^6, 2^13, 2^20 and 2^27. Only at the
    // boundary is the preceding integer a mask for this remainder.
    const beforeMasks = ready;
    let maskEarly = 0, maskLate = 0, maskPriority = 0, maskWrap = 0;
    for (const [width, divisor] of [64, 8192, 1048576, 134217728].entries()) {
        for (const delta of [-1, 0, 1]) {
            const d = divisor + delta;
            const {run, heap} = exerciseTail('mask-rem-' + d, 59 + width + Number(delta > 0),
                `(return (% (at src 0) ${d}))`, word => word % d);
            for (const word of [d - 1, d, d + 1, d * 2, d * 2 + 1]) {
                heap.writeUInt32LE(word, 7);
                assert.equal(run(7, 1, 17) >>> 0, word % d);
            }
        }
        const {run, heap} = exerciseTail('mask-store-' + divisor, 77 + width,
            `(let v (% (/ (at src 0) n) ${divisor}))
    (set! (at dst 0) v)
    (return (/ v (at src 1)))`, (word, n, d, dest) => {
                if (!n) { ++maskEarly; return null; }
                const v = Math.floor(word / n) % divisor;
                dest.writeUInt32LE(v);
                if (!d) { ++maskLate; return null; }
                return Math.floor(v / d);
            });
        // With the second input word inaccessible, only a successful
        // dividend may reach the store before the later load traps.
        const short = heap.length - 4;
        for (const n of [0, 1, 31]) {
            heap.fill(0xa5);
            heap.writeUInt32LE(0xffffffff, short);
            const expected = Buffer.from(heap);
            if (n) expected.writeUInt32LE(Math.floor(0xffffffff / n) % divisor, 17);
            assert.throws(() => run(short, n, 17), n ? /out of bounds/ : /divide by zero/);
            assert.deepEqual(heap, expected);
            ++maskPriority;
        }
        // A remainder cannot reach all ones; the successor quotient is
        // zero, but neither the dividend nor the intervening read is dead.
        for (const early of [false, true]) {
            const x = early ? '(% (at src 0) n)' : '(at src 0)';
            const result = exerciseTail('mask-tail-' + divisor + '-' + early, early ? 67 : 60,
                `(let v (% ${x} ${divisor}))
    (let ignored (at src 1))
    (return (/ v (+ v 1)))`, (word, n) => {
                    if (early && !n) { ++maskEarly; return null; }
                    return 0;
                });
            for (const n of [0, 1]) {
                assert.throws(() => result.run(short, n, 17),
                    early && !n ? /remainder by zero/ : /out of bounds/);
                ++maskPriority;
            }
        }
    }
    // Neither -1 nor a multi-instruction expression starting with a
    // constant proves the high bits clear. Both can leave all bits set.
    for (const constant of [false, true]) {
        const mask = constant ? '4294967295' : '(+ 4294967294 n)';
        exerciseTail('mask-wrap-' + constant, constant ? 66 : 69,
            `(let v (& (at src 0) ${mask}))
    (let ignored (at src 1))
    (return (/ v (+ v 1)))`, (word, n) => {
                const v = (word & (constant ? 0xffffffff : 0xfffffffe + n)) >>> 0;
                if (v === 0xffffffff) { ++maskWrap; return null; }
                return 0;
            });
    }
assert.deepEqual([ready - beforeMasks, maskEarly, maskLate, maskWrap, maskPriority], [6008, 512, 96, 40, 28]);
    console.log(JSON.stringify({mask_returns: ready - beforeMasks, mask_early: maskEarly,
        mask_late: maskLate, mask_wrap: maskWrap, mask_priority: maskPriority}));

    // The explicit linear-memory trap has no x86 intrinsic. Exercise the
    // complementary guard directly on ARM and V8, including a double eqz.
    let inversePassed = 0, inverseFailed = 0;
    for (const [tag, op, take] of [...tails.slice(0, 6), ['zero', '==', x => !x]]) {
        const name = 'inverse-' + tag, file = join(dir, name + '.blade');
        const zero = tag === 'zero';
        writeFileSync(file, `(module Inverse
  (export run)
  (import)
  (linear-memory)
  (contract run (params (p u32) (n u32) (out u32)) (returns u32)
    (uses)
    (bounds (stack 256) (steps 8192)))
  (fn run (p n out)
    (let v (u32 (${op} (load32 p 0) ${zero ? 0 : 'n'})))
    (when (== v 0) (trap))
    (store32 out 0 41)
    (return (+ v (^ v 60)))))`);
        const {host, bytes, run, memory} = portable(file, name, false, true);
        execFileSync(validator, [join(dir, name + '.wasm')]);
        assert(bytes <= (zero ? 69 : 72), name + ': redundant zero test');
        const heap = Buffer.from(memory.buffer);
        for (const word of edges) {
            const input = wire(7, 31, 19, 4, 19, 4, word);
            heap.fill(0xa5);
            heap.writeUInt32LE(word, 7);
            const after = Buffer.from(heap);
            if (take(word)) {
                compare(host, input, wire(62, 41));
                assert.equal(run(7, 31, 19), 62);
                wire(41).copy(after, 19);
                ++inversePassed;
            } else {
                compare(host, input, Buffer.alloc(0), 65);
                assert.throws(() => run(7, 31, 19), /unreachable/);
                ++inverseFailed;
            }
            assert.deepEqual(heap, after);
            const shortOut = heap.length - 3;
            assert.throws(() => run(7, 31, shortOut), take(word) ? /out of bounds/ : /unreachable/);
            assert.deepEqual(heap, after);
        }
    }
    assert.deepEqual([inversePassed, inverseFailed], [25, 31]);
    console.log(JSON.stringify({inverse_returns: inversePassed, inverse_traps: inverseFailed,
        inverse_short: inversePassed + inverseFailed}));
}

// Use checked slices to force the same out-of-range access on all three
// backends. An untaken arm must not read past the view, and a late fault
// keeps the first store while a bad destination must leave it untouched.
{
    const prior = windowCases, traps = windowTraps;
    const name = 'tail-bounds';
    const file = join(dir, name + '.blade');
    writeFileSync(file, `(module ReturnedWindows
  (export run)
  (import)
  (checked-slices)
  (contract run (params (src (slice u32)) (dst (mut-slice u32))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 1024) (steps 8192)))
  (fn run (src dst)
    (let data (window src 4 16))
    (let v (^ (at data 0) (at src 0)))
    (set! (at dst (at src 2)) v)
    (when (< v 31) (return (at data (at src 1))))
    (return (^ v 17))))`);
    const exe = join(dir, name + '-x64');
    emit(compiler, ['build', '--nonfunc', file, fixture('native/returned_windows_main.blade')], exe);
    execFileSync(compiler, ['verify', exe]);
    const probe = probeWindows(name, 274, exe, file);
    execFileSync(validator, [join(dir, name + '.wasm')]);
    for (const word of edges) for (const index of [0, 1, 15, 16, 0xffffffff]) {
        for (const slot of [0, 15, 16]) {
            const input = wire(word, index, slot, 0, ...lanes);
            const output = Buffer.alloc(64);
            const v = (word ^ lanes[0]) >>> 0;
            let answer;
            if (slot < 16) {
                output.writeUInt32LE(v, slot * 4);
                answer = v < 31 ? lanes[index] : (v ^ 17) >>> 0;
            }
            probe(input, 20, 16, output, answer);
        }
    }
    assert.deepEqual([windowCases - prior, windowTraps - traps], [72, 48]);
    console.log(JSON.stringify({tail_bounds_returns: 72, tail_bounds_faults: 48}));
}

// Nested returned views must preserve their narrowed bounds. A bad input
// span precedes both stores, while a bad output index follows the first.
{
    const prior = windowCases, traps = windowTraps;
    for (const [op, offset, combine] of [
        ['+', 0, (x, y) => x + y], ['-', 3, (x, y) => x - y],
        ['^', 7, (x, y) => x ^ y], ['*', 14, Math.imul],
    ]) {
        const name = 'nested-span-' + offset;
        const file = join(dir, name + '.blade');
        writeFileSync(file, `(module ReturnedWindows
  (export run)
  (import)
  (checked-slices)
  (contract pair (params (src (slice u32)) (pos u32)) (returns (slice u32))
    (uses (read src))
    (bounds (stack 256) (steps 1024)))
  (fn pair (src pos)
    (return (window src pos 2)))
  (contract target (params (dst (mut-slice u32))) (returns (mut-slice u32))
    (uses (write dst))
    (bounds (stack 256) (steps 1024)))
  (fn target (dst)
    (return (window dst 0 2)))
  (contract run (params (src (slice u32)) (dst (mut-slice u32))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 2048) (steps 65536)))
  (fn run (src dst)
    (let left (pair (window src 4 16) (at src 0)))
    (let right (target (window dst ${offset} ${16 - offset})))
    (let x (at left 0))
    (let y (at left 1))
    (set! (at right 0) (${op} x y))
    (set! (at right (at src 1)) (${op} y x))
    (return (+ (at right 0) (at right 1)))))`);
        const exe = join(dir, name + '-x64');
        emit(compiler, ['build', '--nonfunc', file, fixture('native/returned_windows_main.blade')], exe);
        execFileSync(compiler, ['verify', exe]);
        const probe = probeWindows(name, 512, exe, file);
        execFileSync(validator, [join(dir, name + '.wasm')]);
        for (const x of edges) for (const y of [0, 1, 0x80000000, 0xffffffff]) {
            for (const start of [0, 1, 14, 0xffffffff]) for (const index of [1, 2]) {
                const input = wire(start, index, 0, 0, ...lanes);
                const output = Buffer.alloc(64);
                let answer;
                if (start <= 14) {
                    wire(x, y).copy(input, 16 + 4 * start);
                    wire(combine(x, y)).copy(output, 4 * offset);
                    if (index === 1) {
                        wire(combine(y, x)).copy(output, 4 * (offset + 1));
                        answer = (combine(x, y) + combine(y, x)) >>> 0;
                    }
                }
                probe(input, 20, 16, output, answer);
            }
        }
    }
    assert.deepEqual([windowCases - prior, windowTraps - traps], [384, 640]);
    console.log(JSON.stringify({span_returns: windowCases - prior, span_faults: windowTraps - traps}));
}

// Exercise the same late bounds faults on x86, ARM and Wasm. A trap on
// either the source read or the final store preserves all loop writes.
{
    const prior = windowCases, traps = windowTraps;
    const name = 'carry-bounds';
    const file = join(dir, name + '.blade');
    writeFileSync(file, `(module ReturnedWindows
  (export run)
  (import)
  (checked-slices)
  (contract run (params (src (slice u32)) (dst (mut-slice u32))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 1024) (steps 8192)))
  (fn run (src dst)
    (for i 0 3 (set! (at dst i) (+ (at src 2) (u32 i))))
    (let slot (at src 1))
    (set! (at dst slot) (at src (at src 0)))
    (return (at dst slot))))`);
    const exe = join(dir, name + '-x64');
    emit(compiler, ['build', '--nonfunc', file, fixture('native/returned_windows_main.blade')], exe);
    execFileSync(compiler, ['verify', exe]);
    const probe = probeWindows(name, 258, exe, file);
    execFileSync(validator, [join(dir, name + '.wasm')]);
    for (const word of edges) for (const index of [0, 2, 19, 20, 0xffffffff]) {
        for (const slot of [0, 1, 15, 16, 0xffffffff]) {
            const input = wire(index, slot, word, 0, ...lanes);
            const output = Buffer.alloc(64);
            wire(word, word + 1, word + 2).copy(output);
            let answer;
            if (slot < 16 && index < 20) {
                answer = input.readUInt32LE(index * 4);
                output.writeUInt32LE(answer, slot * 4);
            }
            probe(input, 20, 16, output, answer);
        }
    }
    assert.deepEqual([windowCases - prior, windowTraps - traps], [72, 128]);
    console.log(JSON.stringify({carry_bounds_returns: 72, carry_bounds_faults: 128}));
}

// The successor is a checked index here, not just a divisor. Preserve
// both loop stores at a source fault and the third store at a late trap.
{
    const prior = windowCases, traps = windowTraps;
    const name = 'successor-bounds';
    const file = join(dir, name + '.blade');
    writeFileSync(file, `(module ReturnedWindows
  (export run)
  (import)
  (checked-slices)
  (contract run (params (src (slice u32)) (dst (mut-slice u32))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 1024) (steps 8192)))
  (fn run (src dst)
    (for i 0 2 (set! (at dst i) (^ (at src 2) (u32 i))))
    (let v (+ 1 (at src 0)))
    (set! (at dst 2) (at src v))
    (return (at dst (+ 1 (at src 1))))))`);
    const exe = join(dir, name + '-x64');
    emit(compiler, ['build', '--nonfunc', file, fixture('native/returned_windows_main.blade')], exe);
    execFileSync(compiler, ['verify', exe]);
    const probe = probeWindows(name, 258, exe, file);
    execFileSync(validator, [join(dir, name + '.wasm')]);
    for (const word of edges) for (const base of [0, 18, 19, 0xffffffff]) {
        for (const slot of [0, 1, 14, 15, 0xffffffff]) {
            const input = wire(base, slot, word, 0, ...lanes);
            const output = Buffer.alloc(64);
            wire(word, word ^ 1).copy(output);
            const index = (base + 1) >>> 0, at = (slot + 1) >>> 0;
            let answer;
            if (index < 20) {
                output.writeUInt32LE(input.readUInt32LE(index * 4), 8);
                if (at < 16) answer = output.readUInt32LE(at * 4);
            }
            probe(input, 20, 16, output, answer);
        }
    }
    assert.deepEqual([windowCases - prior, windowTraps - traps], [96, 64]);
    console.log(JSON.stringify({successor_bounds_returns: 96, successor_bounds_faults: 64}));
}

// A scaled difference can wrap before a checked source or destination
// index. Distinguish a fault before the loop from one after its stores.
{
    const prior = windowCases, traps = windowTraps;
    const name = 'term-bounds';
    const file = join(dir, name + '.blade');
    writeFileSync(file, `(module ReturnedWindows
  (export run)
  (import)
  (checked-slices)
  (contract run (params (src (slice u32)) (dst (mut-slice u32))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 1024) (steps 8192)))
  (fn run (src dst)
    (let n (at src 0))
    (let k (at src 1))
    (let v (at src (- (+ 10 n) (+ (* n 3) 2))))
    (for i 0 2 (set! (at dst i) (^ v (u32 i))))
    (set! (at dst (- (+ 14 k) (+ (* k 2) 1))) v)
    (return v)))`);
    const exe = join(dir, name + '-x64');
    emit(compiler, ['build', '--nonfunc', file, fixture('native/returned_windows_main.blade')], exe);
    execFileSync(compiler, ['verify', exe]);
    const probe = probeWindows(name, 258, exe, file);
    execFileSync(validator, [join(dir, name + '.wasm')]);
    for (const word of edges) for (const n of [0, 1, 4, 5, 0x80000000, 0xffffffff]) {
        for (const k of [0, 1, 12, 13, 14, 0xfffffffd]) {
            const input = wire(n, k, 0, 0, ...lanes);
            input.writeUInt32LE(word, 32);
            const output = Buffer.alloc(64);
            const index = (8 - 2 * n) >>> 0, slot = (13 - k) >>> 0;
            let answer;
            if (index < 20) {
                const v = input.readUInt32LE(index * 4);
                wire(v, v ^ 1).copy(output);
                if (slot < 16) {
                    output.writeUInt32LE(v, slot * 4);
                    answer = v;
                }
            }
            probe(input, 20, 16, output, answer);
        }
    }
    assert.deepEqual([windowCases - prior, windowTraps - traps], [160, 128]);
    console.log(JSON.stringify({term_bounds_returns: 160, term_bounds_faults: 128}));
}

// In a checked view an invalid index is harmless on the untaken arm.
// A taken out-of-range read must leave exactly the preceding store.
{
    const prior = windowCases, traps = windowTraps;
    const name = 'bias-bounds';
    const file = join(dir, name + '.blade');
    writeFileSync(file, `(module ReturnedWindows
  (export run)
  (import)
  (checked-slices)
  (contract run (params (src (slice u32)) (dst (mut-slice u32))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 1024) (steps 8192)))
  (fn run (src dst)
    (let n (at src 0))
    (set! (at dst (at src 2)) n)
    (let (mut v) (type u32))
    (when (<= n 31) (set! v (at (window src 4 8) (at src 1))))
    (return (- v 63))))`);
    const exe = join(dir, name + '-x64');
    emit(compiler, ['build', '--nonfunc', file, fixture('native/returned_windows_main.blade')], exe);
    execFileSync(compiler, ['verify', exe]);
    const probe = probeWindows(name, 260, exe, file);
    execFileSync(validator, [join(dir, name + '.wasm')]);
    for (const word of edges) for (const index of [0, 2, 7, 8, 0xffffffff]) {
        for (const slot of [0, 7, 15, 16, 0xffffffff]) {
            const input = wire(word, index, slot, 0, ...lanes);
            const output = Buffer.alloc(64);
            let answer;
            if (slot < 16) {
                output.writeUInt32LE(word, slot * 4);
                if (word > 31 || index < 8) answer = ((word > 31 ? 0 : lanes[index]) - 63) >>> 0;
            }
            probe(input, 20, 16, output, answer);
        }
    }
    assert.deepEqual([windowCases - prior, windowTraps - traps], [102, 98]);
    console.log(JSON.stringify({bias_bounds_returns: 102, bias_bounds_faults: 98}));
}

// Raw addresses belong to the linear-memory targets. A wide load may
// supply the low byte only when the dropped word load is inevitable.
// A store or remainder in between must still happen before a late fault.
{
    let completed = 0, trapped = 0;
    for (const [tag, middle, limit] of [
        ['plain', '', 75], ['store', '(store32 out 4 v)', 84], ['rem', '(let d (% n v))', 83],
    ]) {
        const name = 'width-' + tag, file = join(dir, name + '.blade');
        writeFileSync(file, `(module Width
  (export run)
  (import)
  (linear-memory)
  (contract run (params (p u32) (n u32) (out u32)) (returns u32)
    (uses)
    (bounds (stack 1024) (steps 8192)))
  (fn run (p n out)
    (let v (+ (load8 p 4) n))
    ${middle}
    (let ignored (load32 p 4))
    (store32 out 0 v)
    (return (^ v 13))))`);
        const {host, bytes, run, memory} = portable(file, name, false, true);
        execFileSync(validator, [join(dir, name + '.wasm')]);
        assert(bytes <= limit, name + ': redundant word load');
        const heap = Buffer.from(memory.buffer);
        for (const x of edges) for (const n of edges) {
            const v = ((x & 255) + n) >>> 0;
            const input = wire(7, n, 17, 8, 17, 8, 0, x);
            heap.fill(0);
            heap.writeUInt32LE(x, 11);
            const after = Buffer.from(heap);
            if (tag === 'rem' && !v) {
                compare(host, input, Buffer.alloc(0), 65);
                assert.throws(() => run(7, n, 17), /remainder by zero/);
                ++trapped;
            } else {
                const output = wire(v, tag === 'store' ? v : 0);
                output.copy(after, 17);
                compare(host, input, Buffer.concat([wire(v ^ 13), output]));
                assert.equal(run(7, n, 17), v ^ 13);
                ++completed;
            }
            assert.deepEqual(heap, after);
        }
        for (const available of [0, 1, 2, 3]) for (const n of [0, 7]) {
            heap.fill(0);
            const after = Buffer.from(heap);
            if (available && tag === 'store') after.writeUInt32LE(n, 21);
            const divide = available && tag === 'rem' && !n;
            assert.throws(() => run(heap.length - 4 - available, n, 17),
                divide ? /remainder by zero/ : /memory access out of bounds/);
            assert.deepEqual(heap, after);
        }
    }
    assert.deepEqual([completed, trapped], [189, 3]);
    console.log(JSON.stringify({width_returns: completed, width_early: trapped, width_short: 24}));
}

// Two checked reads around a store loop must stay distinct. Probe the
// last valid index of each view and one past it on all three backends.
{
    const prior = windowCases, traps = windowTraps;
    const name = 'pair-bounds';
    const file = join(dir, name + '.blade');
    writeFileSync(file, `(module ReturnedWindows
  (export run)
  (import)
  (checked-slices)
  (contract run (params (src (slice u32)) (dst (mut-slice u32))) (returns u32)
    (uses (read src) (write dst))
    (bounds (stack 1024) (steps 8192)))
  (fn run (src dst)
    (let j (at src 1))
    (let k (at src 2))
    (let v (- (at src 0) (at (window src 4 16) j)))
    (for i 0 2 (set! (at dst (+ k (u32 i))) (+ v (u32 i))))
    (let ignored (at (window src 4 16) (+ j 1)))
    (return v)))`);
    const exe = join(dir, name + '-x64');
    emit(compiler, ['build', '--nonfunc', file, fixture('native/returned_windows_main.blade')], exe);
    execFileSync(compiler, ['verify', exe]);
    const probe = probeWindows(name, 347, exe, file);
    execFileSync(validator, [join(dir, name + '.wasm')]);
    const indices = [0, 1, 14, 15, 16, 0xffffffff];
    for (const word of edges) for (const j of indices) for (const k of indices) {
        const input = wire(word, j, k, 0, ...lanes), output = Buffer.alloc(64);
        let answer;
        if (j < 16 && k < 16) {
            const v = (word - lanes[j]) >>> 0;
            wire(v, v + 1).copy(output, k * 4);
            if (j < 15 && k < 15) answer = v;
        }
        probe(input, 20, 16, output, answer);
    }
    assert.deepEqual([windowCases - prior, windowTraps - traps], [72, 216]);
    console.log(JSON.stringify({pair_bounds_returns: 72, pair_bounds_faults: 216}));
}

// A low-bit difference may drop the byte mask, but a later use of v
// needs the full value. The word cases straddle a two-byte memarg.
{
    let pairs = 0, faults = 0;
    for (const [tag, byte, offset, mask, limit] of [
        ['short', true, 4, 63, 74], ['long', true, 4, 64, 86],
        ['live', true, 4, 31, 78], ['last', false, 123, 7, 75],
        ['next', false, 124, 7, 81],
    ]) {
        const live = tag === 'live', width = byte ? 4 : 8;
        const name = 'delta-' + tag, file = join(dir, name + '.blade');
        writeFileSync(file, `(module Delta
  (export run)
  (import)
  (linear-memory)
  (contract run (params (p u32) (n u32) (out u32)) (returns u32)
    (uses)
    (bounds (stack 1024) (steps 8192)))
  (fn run (p n out)
    (let v (+ (${byte ? 'load8' : 'load32'} p ${offset}) n))
    (let y (^ v ${mask}))
    (let ignored (load32 p ${offset + width - 4}))
    (store32 out 0 (- y v))
    (return ${live ? 'v' : '(^ v y)'})))`);
        const {host, bytes, run, memory} = portable(file, name, false, true);
        execFileSync(validator, [join(dir, name + '.wasm')]);
        assert(bytes <= limit, name + ': load difference grew');
        const heap = Buffer.from(memory.buffer);
        for (const word of edges) for (const n of edges) {
            const v = ((byte ? word & 255 : word) + n) >>> 0;
            const output = wire((v ^ mask) - v), result = live ? v : mask;
            const input = Buffer.alloc(offset + width, 0xa5);
            input.writeUInt32LE(word, offset);
            compare(host, Buffer.concat([wire(7, n, 201, input.length, 201, 4), input]),
                Buffer.concat([wire(result), output]));
            heap.fill(0);
            input.copy(heap, 7);
            const after = Buffer.from(heap);
            output.copy(after, 201);
            assert.equal(run(7, n, 201) >>> 0, result);
            assert.deepEqual(heap, after);
            ++pairs;
        }
        const before = Buffer.from(heap);
        for (let remaining = 0; remaining < width; ++remaining) {
            const p = heap.length - offset - remaining;
            assert.throws(() => run(p, 31, 201), /memory access out of bounds/);
            assert.deepEqual(heap, before);
            ++faults;
        }
    }
    assert.deepEqual([pairs, faults], [320, 28]);
    console.log(JSON.stringify({delta_returns: pairs, delta_short: faults}));
}
