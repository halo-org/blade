import {readFileSync, writeFileSync} from 'node:fs';

// Concatenated target requests. Share only the compiled code, never memory
// or globals. Each reply starts with the single-request host's exit status.
const code = new WebAssembly.Module(readFileSync(process.argv[2]));
const input = readFileSync(0);
const replies = [];
for (let pos = 0; pos < input.length;) {
    const header = Array.from({length: 6}, (_, i) => input.readUInt32LE(pos + 4 * i));
    const [a, b, c, size, start, count] = header;
    const {memory, run} = new WebAssembly.Instance(code).exports;
    const bytes = Buffer.from(memory.buffer);
    pos += 24;
    if (pos + size > input.length || a + size > bytes.length || start + count > bytes.length) {
        throw new Error('bad target request');
    }
    input.copy(bytes, a, pos, pos + size);
    pos += size;
    const reply = Buffer.alloc(5 + count);
    try {
        reply.writeUInt32LE(run(a, b, c) >>> 0, 1);
    } catch (error) {
        if (!(error instanceof WebAssembly.RuntimeError)) throw error;
        replies.push(Buffer.from([67]));
        continue;
    }
    bytes.copy(reply, 5, start, start + count);
    replies.push(reply);
}
writeFileSync(1, Buffer.concat(replies));
