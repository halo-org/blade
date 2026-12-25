import {readFileSync, readSync, writeSync} from 'node:fs';

const wasm = new WebAssembly.Module(readFileSync(process.argv[2]));
const {memory, run} = new WebAssembly.Instance(wasm).exports;
const bytes = new Uint8Array(memory.buffer);

// Match the ARM64 Linux shim: one independent block per successful read.
for (;;) {
    const n = readSync(0, bytes, 32768, 32768);
    if (!n) break;
    const used = run(32768, n, 65536);
    if (used < 0 || used > 65536) throw new Error('invalid result length');
    if (writeSync(1, bytes, 65536, used) !== used) throw new Error('short write');
}
