import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {readFileSync, rmSync} from 'node:fs';
import {join} from 'node:path';

export const build = (source, dest) => ['build', '--target=wasm32', source, '-o', dest];

export function compile(dir, source, name) {
    const dest = join(dir, name + '.wasm');
    function encode(stage) {
        // A missing output must not silently reuse another stage's bytes.
        rmSync(dest, {force: true});
        execFileSync(join(dir, stage), build(source, dest));
        return readFileSync(dest);
    }
    const stage0 = encode('blade0'), dev = encode('blade1'), release = encode('blade_rel');
    assert.deepEqual(dev, stage0, name + ': Dev differs from stage 0');
    assert.deepEqual(release, dev, name + ': Release differs from Dev');
    assert.deepEqual(release, stage0, name + ': Release differs from stage 0');
    return release;
}

export function load(bytes) {
    assert(WebAssembly.validate(bytes));
    const module = new WebAssembly.Module(bytes);
    assert.deepEqual(WebAssembly.Module.imports(module), []);
    return new WebAssembly.Instance(module).exports;
}
