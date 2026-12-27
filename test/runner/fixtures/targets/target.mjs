import {readFileSync, writeFileSync} from 'node:fs';

// Same six little-endian header words and result prefix as the ARM64 simulator.
const code = new WebAssembly.Module(readFileSync(process.argv[2]));
const {memory, run} = new WebAssembly.Instance(code).exports;
const input = readFileSync(0);
const [a, b, c, size, start, count] = Array.from({length: 6}, (_, i) => input.readUInt32LE(i * 4));
if (input.length !== size + 24) throw new Error('bad target request');
const bytes = Buffer.from(memory.buffer);
input.copy(bytes, a, 24);
const result = Buffer.alloc(4);
try {
    result.writeUInt32LE(run(a, b, c) >>> 0);
} catch (error) {
    if (!(error instanceof WebAssembly.RuntimeError)) throw error;
    process.exit(67);
}
writeFileSync(1, Buffer.concat([result, bytes.subarray(start, start + count)]));
