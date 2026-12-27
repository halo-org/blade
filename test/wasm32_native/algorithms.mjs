import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {fileURLToPath} from 'node:url';

// Command = {kind, argument}; run also writes its return value over argument.
// Rows pin kind | argument | payload | result or trap | final payload (= unchanged).
// The x86 library oracle and ARM64 simulator consume exactly the same records.
const vectors = new URL('../arm64/algorithms.cases', import.meta.url);
export function algorithms(bytes) {
    assert(WebAssembly.validate(bytes));
    const module = new WebAssembly.Module(bytes);
    assert.deepEqual(WebAssembly.Module.imports(module), []);
    const {memory, run} = new WebAssembly.Instance(module).exports;
    const ram = Buffer.from(memory.buffer);
    const lines = readFileSync(vectors, 'utf8').trimEnd().split('\n');
    let bounds = 0, overflow = 0;
    for (const line of lines) {
        const fields = line.split('|');
        assert.equal(fields.length, 5, line);
        const [kind, arg, hex, result, changed] = fields;
        const input = Buffer.from(hex, 'hex');
        assert.equal(input.toString('hex'), hex);
        assert(Number(kind) >= 1 && Number(kind) <= 8 && input.length <= 64, line);
        const output = changed === '=' ? input : Buffer.from(changed, 'hex');
        if (changed !== '=') assert.equal(output.toString('hex'), changed);
        assert.equal(output.length, input.length, line);
        // Include an aligned request at the upper boundary of linear memory.
        for (const base of [32768, (ram.length - 8 - input.length) & ~3]) {
            ram.writeUInt32LE(Number(kind), base);
            ram.writeUInt32LE(Number(arg), base + 4);
            input.copy(ram, base + 8);
            const expected = Buffer.from(ram);
            const execute = () => run(base, base + 8, input.length) >>> 0;
            if (result === 'bounds' || result === 'overflow') {
                assert.throws(execute, WebAssembly.RuntimeError, line);
            } else {
                const value = Number(result);
                assert.equal(execute(), value, line);
                expected.writeUInt32LE(value, base + 4);
                output.copy(expected, base + 8);
            }
            assert(ram.equals(expected), 'unintended memory effects: ' + line);
        }
        if (result === 'bounds') {
            assert(Number(kind) === 7 && Number(arg) >= input.length, line);
            ++bounds;
        }
        if (result === 'overflow') {
            assert(Number(kind) === 8 && Number(arg) + input[0] > 0xffffffff, line);
            ++overflow;
        }
    }
    assert.deepEqual([lines.length, bounds, overflow], [55, 3, 2]);
    return 'algorithm_cases=' + lines.length + ' bounds=' + bounds + ' overflow=' + overflow;
}

if (process.argv[1] === fileURLToPath(import.meta.url))
    process.stdout.write(algorithms(readFileSync(process.argv[2])));
