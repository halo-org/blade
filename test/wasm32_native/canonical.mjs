import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {createHash} from 'node:crypto';
import {readFileSync} from 'node:fs';
import {join} from 'node:path';
import {performance} from 'node:perf_hooks';
import {baseline} from './clang.mjs';
import {workloads, satisfied} from './inputs.mjs';

const [dir, ...only] = process.argv.slice(2);
const expected = new Map(readFileSync('../../bench/blade/checksums.txt', 'utf8')
    .trim().split('\n').map(line => line.split(' ')));
assert.deepEqual([...expected.keys()], Object.keys(workloads));
const src = 131072;
const fold = (h, x) => BigInt.asUintN(64, (h ^ BigInt(x)) * 1099511628211n);

function compile(name) {
    const path = join(dir, name + '.blade.wasm');
    let bytes;
    for (const stage of ['blade0', 'blade1', 'blade_rel']) {
        execFileSync(join(dir, stage), ['build', '--target=wasm32',
            'canonical/' + name + '.blade', '-o', path]);
        const next = readFileSync(path);
        if (bytes) assert.deepEqual(next, bytes, stage + ': different encoding of ' + name);
        bytes = next;
    }
    return bytes;
}

function load(bytes, end) {
    const module = new WebAssembly.Module(bytes);
    assert.deepEqual(WebAssembly.Module.imports(module), []);
    const exports = new WebAssembly.Instance(module).exports;
    assert.deepEqual(Object.keys(exports).sort(), ['memory', 'run']);
    const {memory, run} = exports;
    assert.equal(run.length, 3);
    const growth = Math.ceil((end - memory.buffer.byteLength) / 65536);
    if (growth > 0) memory.grow(growth);
    return {run, data:Buffer.from(memory.buffer)};
}

function digest(name, data, out, input, n, ret) {
    let h = 0n;
    switch (name) {
    case 'quicksort': {
        const words = new BigUint64Array(data.buffer, src, n);
        for (let i = 0; i < n; ++i) {
            if (i && words[i-1] > words[i]) throw Error('not sorted');
            h = fold(h, words[i]);
        }
        break;
    }
    case 'sha256':
        assert.deepEqual(data.subarray(out, out+32), createHash('sha256').update(input).digest());
        h = data.readBigUInt64BE(out);
        break;
    case 'byte_scan':
        for (let i = 0; i < n; ++i) h = fold(h, data[out+i]);
        break;
    case 'sexpr_parse':
        assert(ret <= n);
        h = BigInt(ret);
        for (let addr = out+16; addr <= out+ret*16; addr += 16) {
            h = fold(h, BigInt(data.readUInt32LE(addr)) << 32n | BigInt(data.readUInt32LE(addr+4)));
            h = fold(h, BigInt(data.readUInt32LE(addr+8)) << 32n | BigInt(data.readUInt32LE(addr+12)));
        }
        break;
    case 'btree_ops':
        assert.equal(ret, 0, 'nonempty tree');
        assert.equal(data.compare(input, n*4, n*8, out, out+n*4), 0, 'wrong lookup');
        for (let i = 0; i < n; ++i) h = fold(h, data.readUInt32LE(out+i*4));
        break;
    case 'sat_tiny': {
        const literals = new Uint32Array(input.buffer, input.byteOffset, n*2250);
        for (let i = 0; i < n; ++i) {
            const addr = out+i*804, sat = data.readUInt32LE(addr);
            assert.equal(sat, Number(i%4 !== 3));
            h = fold(h, sat);
            if (!sat) continue;
            const model = new Uint32Array(data.buffer, addr+4, 200);
            for (let j = i*2250; j < (i+1)*2250; j += 3)
                assert(satisfied(model, literals.subarray(j,j+3)), 'invalid SAT model');
            for (const x of model) h = fold(h, x);
        }
        break;
    }
    case 'mini_compile':
        assert(ret <= 6*n);
        h = BigInt(ret);
        for (let i = 0; i < ret; ++i) h = fold(h, data[out+i]);
        break;
    case 'simd_dot':
        h = BigInt(ret);
        break;
    default: throw Error(name);
    }
    return h.toString(16).padStart(16, '0');
}

// Inputs deliberately unlike the benchmark distributions. Keep the reference
// comparison separate: these tests probe the Blade implementation on its own.
function edges(name, wasm) {
    const p = src + 1, q = p + 1024;
    if (name === 'quicksort') {
        const high = (1n << 64n) - 1n;
        for (const keys of [[], [7n], [high, 0n], [3n, 9n, 3n, high, 5n, 3n],
                            Array(85).fill(high), Array.from({length:100}, (_, i) => BigInt(100-i))]) {
            keys.forEach((x, i) => wasm.data.writeBigUInt64LE(x, p+8*i));
            wasm.run(p, keys.length, q);
            const expected = BigUint64Array.from(keys).sort();
            expected.forEach((x, i) => assert.equal(wasm.data.readBigUInt64LE(p+8*i), x));
        }
    } else if (name === 'byte_scan') {
        for (let i = 0; i < 256; ++i) wasm.data[p+i] = i;
        wasm.run(p, 256, q);
        for (let i = 0; i < 256; ++i) {
            const ch = String.fromCharCode(i);
            const flags = (i === 32 || (i >= 9 && i <= 13)) | ('()[]{}'.includes(ch) << 1)
                | (',:;'.includes(ch) << 2) | ((i === 34) << 3);
            assert.equal(wasm.data[q+i], flags);
        }
    } else if (name === 'sha256') {
        for (const n of [0, 1, 55, 56, 63, 64, 65, 119, 120, 128]) {
            wasm.data.fill(42, p, p+n);
            const hash = createHash('sha256').update(wasm.data.subarray(p, p+n)).digest();
            wasm.run(p, n, q);
            assert.deepEqual(wasm.data.subarray(q, q+32), hash);
        }
    }
}

function check(name) {
    const blade = compile(name), clang = baseline(dir, name);
    const [n, capacity, prepare] = workloads[name];
    const dot = name === 'simd_dot';
    const input = dot ? undefined : prepare(n);
    const out = src + (dot ? n*4 : input.length+128);
    const a = load(blade, out+capacity), b = load(clang, out+capacity);
    // Time only run(), not generation, copies or checksum checks. Use a separate
    // instance to keep the full-output comparison independent of timing.
    const timed = load(blade, out+capacity);
    const samples = Array(5).fill(0);
    let result;
    for (const part of dot ? prepare(n) : [input]) {
        const lanes = dot && Buffer.from(a.data.subarray(src-128, src));
        a.data.set(part, src); b.data.set(part, src);
        result = a.run(src, n, out) >>> 0;
        assert.equal(result, b.run(src, n, out) >>> 0, name + ': return value');
        for (let j = 0; j < samples.length; ++j) {
            timed.data.set(part, src);
            // Each dot chunk continues from the previous chunk's 32 lanes.
            if (dot) timed.data.set(lanes, src-128);
            const start = performance.now();
            const ret = timed.run(src, n, out) >>> 0;
            samples[j] += performance.now()-start;
            assert.equal(ret, result);
        }
    }
    // Compare the actual live bytes, not just the folded 64-bit oracle.
    const base = name === 'quicksort' ? src : dot ? src-128 : out;
    const length = {quicksort:n*8, sexpr_parse:(result+1)*16, btree_ops:n*4,
                    simd_dot:128, mini_compile:result}[name] ?? capacity;
    assert.equal(a.data.compare(b.data, base, base+length, base, base+length), 0, name + ': output');
    const checksum = digest(name, a.data, out, input, n, result);
    assert.equal(checksum, expected.get(name), name);
    edges(name, a);
    const median_ms = Number(samples.sort((x,y) => x-y)[2].toFixed(3));
    console.log(JSON.stringify({name, checksum, bytes:blade.length, clang_Oz_bytes:clang.length,
        median_ms}));
    assert(blade.length < clang.length, name + ': no size win');
    return [blade.length, clang.length];
}

const names = only.length ? only : Object.keys(workloads);
let total = 0, baselineBytes = 0;
for (const name of names) {
    const [size, ref] = check(name);
    total += size; baselineBytes += ref;
}
console.log(JSON.stringify({v8_checksums:names.length, smaller_than_Oz:names.length,
    stage0_dev_release_equal:true, bytes:total, clang_Oz_bytes:baselineBytes}));
