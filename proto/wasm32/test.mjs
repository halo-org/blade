// node test.mjs runs the zero-dependency suite. node compare.mjs additionally
// builds and runs the freestanding clang/rustc counterparts.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {emit, fn, ins, live, sleb, uleb} from './emit.mjs';
import {benchmarks, suite} from './programs.mjs';
import {check, instantiate} from './cases.mjs';
import {Machine} from './step.mjs';

const one = (...body) => ({functions: {f: fn(0, 0, true, body)}, exports: ['f']});

async function encoding() {
  for (const [n, bytes] of [
    [0, [0]], [127, [127]], [128, [128, 1]], [624485, [0xe5, 0x8e, 0x26]],
    [0xffffffff, [255, 255, 255, 255, 15]],
  ]) assert.deepEqual(uleb(n), bytes);
  for (const [n, bytes] of [
    [-64, [64]], [63, [63]], [-65, [191, 127]], [64, [192, 0]],
    [-624485, [0x9b, 0xf1, 0x59]], [-2147483648, [128, 128, 128, 128, 120]],
    [2147483647, [255, 255, 255, 255, 7]],
  ]) {
    assert.deepEqual(sleb(n), bytes);
    const {f} = await instantiate(emit(one(ins('const', n))));
    assert.equal(f(), n);
  }
  for (const bad of [-1, 0x100000000, NaN, 1.25]) assert.throws(() => uleb(bad));
  for (const bad of [-2147483649, 0x80000000, Infinity, 1.25]) assert.throws(() => sleb(bad));
  for (const bad of ['else', 'end', 'loop', 'missing', ins('br', 0), ins('call', 'missing'),
                     ins('get', 0), ins('addr', 'missing'), 'load', ins('const', 0x100000000)])
    assert.throws(() => emit(one(bad)));
  assert.throws(() => emit(suite('fib', 'fib')), /duplicate/);
  const large = {functions: {}, exports: ['λ']};
  large.functions['λ'] = fn(0, 130, true, ins('call', 'f0'), ins('set', 129), ins('get', 129));
  for (let i = 0; i < 130; ++i)
    large.functions['f' + i] = fn(0, 0, true, i === 129 ? ins('const', 777) : ins('call', 'f' + (i+1)));
  const x = await instantiate(emit(large));
  assert.equal(x['λ'](), 777);
}

async function shaking() {
  const empty = emit(suite());
  assert.equal(empty.length, 8);
  await instantiate(empty);
  const tree = suite('qsort');
  assert.deepEqual(live(tree).names, ['qsort', 'swap']);
  const pruned = emit(tree);
  tree.functions = {...tree.functions,
    cold: fn(0, 0, true, ins('addr', 'extra'), 'drop', ins('call', 'cycle')),
    cycle: fn(0, 0, true, ins('call', 'cold'))};
  tree.data = {...tree.data, extra: {offset: 800, bytes: new Uint8Array(300)}};
  assert.deepEqual(emit(tree), pruned);
  tree.exports.push('cold');
  assert.deepEqual(live(tree).segments, ['extra']);
  assert(emit(tree).length > pruned.length + 300);
  await instantiate(emit(tree));
  assert.deepEqual(live(suite('fib')), {names: ['fib'], segments: [], needsMemory: false});
  assert.deepEqual(live(suite('sha256')).segments.sort(), ['iv', 'k']);
  const startup = {functions: {}, exports: [], memory: {pages: 1, export: 'm'},
    data: {x: {public: true, offset: 65535, bytes: Uint8Array.of(7)}}};
  const {m} = await instantiate(emit(startup));
  assert.equal(new Uint8Array(m.buffer)[65535], 7);
  startup.data.x.offset++;
  assert.throws(() => emit(startup), /range/);
}

async function differential() {
  const program = suite(...benchmarks, 'add4');
  const native = await instantiate(emit(program));
  const reference = new Machine(program);
  const mem = new Uint8Array(native.memory.buffer);
  function run(name, args) {
    reference.memory.set(mem);
    assert.equal(reference.run(name, args), native[name](...args));
    assert.deepEqual(reference.memory, mem);
  }
  for (let n = 0; n <= 12; ++n) run('fib', [n]);
  new Int32Array(mem.buffer, 1024, 6).set([2,-8,9,2,0,4]);
  run('qsort', [1024, 6]);
  mem.set([97,98,99,0], 1024);
  run('strlen', [1024]);
  run('sha256', [1024, 3, 800]);
  run('sha256', [1024, 130, 800]);
  // Unaligned vector memory, signed overflow and lane order.
  const view = new DataView(mem.buffer);
  [1, -9, 2147483647, -2147483648].forEach((x,i) => view.setInt32(601 + 4*i, x, true));
  [4, -4, 1, -1].forEach((x,i) => view.setInt32(623 + 4*i, x, true));
  run('add4', [643, 601, 623]);
  assert.deepEqual([0,4,8,12].map(i => view.getInt32(643+i, true)), [5,-13,-2147483648,2147483647]);
  const before = mem.slice();
  assert.throws(() => native.add4(65521, 601, 623), WebAssembly.RuntimeError);
  assert.throws(() => reference.run('add4', [65521,601,623]), /bounds/);
  assert.deepEqual(mem, before);
  assert.deepEqual(reference.memory, before);
}

await encoding();
await shaking();
await differential();
const source = readFileSync(new URL('./emit.mjs', import.meta.url), 'utf8');
const metrics = {emitter_loc: source.split('\n').filter(s => s.trim() && !s.trim().startsWith('//')).length};
for (const name of benchmarks) {
  const binary = emit(suite(name));
  await check(name, binary);
  assert(binary.length < (name === 'fib' || name === 'strlen' ? 500 : 2048));
  metrics[name + '_wasm_bytes'] = binary.length;
}
metrics.add4_wasm_bytes = emit(suite('add4')).length;
metrics.combined_wasm_bytes = emit(suite(...benchmarks, 'add4')).length;
metrics.node_exec_pass = 1;
console.log(JSON.stringify(metrics));
