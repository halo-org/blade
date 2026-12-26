import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {execFileSync} from 'node:child_process';
import {readFileSync, rmSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {fileURLToPath} from 'node:url';

const here = fileURLToPath(new URL('.', import.meta.url));
export const dir = resolve(process.argv[2] ?? join(here, '../../build'));
export const target = source => ['build', '--target=wasm32', resolve(here, source)];

// A successful exit is not enough. In particular, never reuse a previous
// stage's output or a stale clang object when a tool writes nothing.
export function emit(tool, args, dest, {input, samples} = {}) {
    rmSync(dest, {force: true});
    const start = performance.now();
    execFileSync(tool, [...args, '-o', dest], {input});
    if (samples) samples.push((performance.now() - start) * 1000);
    const bytes = readFileSync(dest);
    assert(bytes.length, 'empty output: ' + dest);
    return bytes;
}

export function compile(source, name) {
    const encode = stage => emit(join(dir, stage), target(source), join(dir, name + '.wasm'));
    const stage0 = encode('blade0'), dev = encode('blade1'), release = encode('blade_rel');
    assert.deepEqual(dev, stage0, name + ': Dev differs from stage 0');
    assert.deepEqual(release, dev, name + ': Release differs from Dev');
    assert.deepEqual(release, stage0, name + ': Release differs from stage 0');
    return release;
}

// Compile once, instantiate independently for the oracle and timed runs.
export function factory(bytes, names, end = 0) {
    assert(WebAssembly.validate(bytes));
    const module = new WebAssembly.Module(bytes);
    assert.deepEqual(WebAssembly.Module.imports(module), []);
    return () => {
        const {exports} = new WebAssembly.Instance(module);
        if (names) assert.deepEqual(Object.keys(exports).sort(), names);
        if (end) {
            const {memory} = exports;
            assert(memory instanceof WebAssembly.Memory);
            const pages = Math.ceil((end - memory.buffer.byteLength) / 65536);
            if (pages > 0) memory.grow(pages);
        }
        return exports;
    };
}

export function checkBytes(data, pos, expected, label) {
    const actual = data.subarray(pos, pos + expected.length);
    assert.equal(Buffer.compare(actual, expected), 0, label);
}

export const sha256 = message => createHash('sha256').update(message).digest();
export const sizes = (blade, oz, o3) => ({bytes: blade.length,
    clang_Oz_bytes: oz?.length, clang_O3_bytes: o3?.length});
export const median = xs => xs.sort((a, b) => a - b)[xs.length >> 1];
