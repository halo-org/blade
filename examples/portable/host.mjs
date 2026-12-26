import {readFileSync, readSync, writeSync} from 'node:fs';

const wasm = new WebAssembly.Module(readFileSync(process.argv[2]));
const {memory, run} = new WebAssembly.Instance(wasm).exports;
const bytes = new Uint8Array(memory.buffer);

// Each successful read supplies one independent block to the filter.
for (;;) {
    const n = readSync(process.stdin.fd, bytes, 32768, 32768);
    if (!n) break;
    const used = run(32768, n, 65536);
    if (used < 0 || used > 65536) throw new Error('invalid result length');
    if (writeSync(process.stdout.fd, bytes, 65536, used) !== used) throw new Error('short write');
}
