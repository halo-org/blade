import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {join} from 'node:path';
import {createHash} from 'node:crypto';
import {performance} from 'node:perf_hooks';

const dir = process.argv[2], bench = process.argv[3] === 'bench';
const names = ['fib', 'qsort', 'sha256', 'byte_scan', 'simd_dot'];
const src = 70000, rhs = 94000, out = 128000;
function load(name, prefix) {
  const bytes = readFileSync(join(dir, prefix + name + '.wasm'));
  assert(WebAssembly.validate(bytes));
  const module = new WebAssembly.Module(bytes);
  if (!prefix && (name === 'byte_scan' || name === 'simd_dot')) {
    assert(bytes.includes(Buffer.from([0xfd,0,4])), 'missing SIMD128 load');
  }
  assert.deepEqual(WebAssembly.Module.imports(module), []);
  const exports = new WebAssembly.Instance(module).exports;
  assert.deepEqual(Object.keys(exports).sort(), [name,'memory'].sort());
  if (exports.memory.buffer.byteLength < 131072) exports.memory.grow(1);
  const memory = exports.memory.buffer;
  return {fn: exports[name], bytes: bytes.length, u8: new Uint8Array(memory), u32: new Uint32Array(memory)};
}
function words(n) {
  const values = new Uint32Array(n);
  let x = 0x346aed;
  for (let i = 0; i < n; ++i) {
    x ^= x << 13; x ^= x >>> 17; x ^= x << 5; values[i] = x;
  }
  return values;
}
const a = words(16384), b = words(17421).slice(1037), bytes = new Uint8Array(a.buffer);
function check(name, {fn, u8, u32}) {
  let passed = 0;
  if (name === 'fib') {
    let x = 0, y = 1;
    for (let n = 0; n <= 23; ++n) {
      assert.equal(fn(n), x); [x,y] = [y,x+y]; ++passed;
    }
  } else if (name === 'qsort') {
    for (const v of [[], [5], [5,3], [0xffffffff,0,2,2,3], Array(64).fill(5),
        Array.from({length:128}, (_,i) => i), ...Array.from({length:32}, (_,i) => a.slice(0,17*i))]) {
      const expected = Uint32Array.from(v).sort();
      u32.set([33, ...v, 77], src/4);
      assert.equal(fn(src,1,v.length+1), 0);
      assert.deepEqual(u32.slice(src/4,src/4+v.length+2), Uint32Array.of(33,...expected,77));
      ++passed;
    }
  } else if (name === 'sha256') {
    for (const msg of [Buffer.from('abc'), ...[0,1,54,55,56,57,63,64,65,119,120,128,257,1024,8192,32768].map(n => bytes.slice(0,n))]) {
      u8.fill(0xa5,src,src+msg.length+80); u8.set(msg,src);
      u8.fill(0x55,out-1,out+33);
      assert.equal(fn(src,msg.length,out),0);
      assert.equal(u8[out-1],0x55);
      assert.equal(u8[out+32],0x55);
      assert.deepEqual(u8.slice(src,src+msg.length), Uint8Array.from(msg));
      assert.equal(Buffer.from(u8.slice(out,out+32)).toString('hex'),createHash('sha256').update(msg).digest('hex'));
      ++passed;
    }
  } else if (name === 'byte_scan') {
    u8.set(bytes.slice(0,33000),src+3);
    for (const n of [...Array.from({length:65}, (_,i) => i), 250, 1023, 32769]) {
      for (const key of [0,bytes[0],255,0x201]) {
        let count = 0;
        for (let i = 0; i < n; ++i) count += bytes[i] === (key & 255);
        assert.equal(fn(src+3,n,key),count); ++passed;
      }
    }
  } else {
    u32.set(a.slice(0,5000),src/4); u32.set(b.slice(0,5000),rhs/4);
    for (const n of [...Array.from({length:66},(_,i) => i), 255, 1027, 4096]) {
      let sum = 0;
      for (let i = 0; i < n; ++i) sum = (sum + Math.imul(a[i],b[i])) | 0;
      assert.equal(fn(src,rhs,n),sum); ++passed;
    }
  }
  return passed;
}
function time(name, {fn,u8,u32}) {
  let run, reps;
  if (name === 'fib') { run = () => fn(21); reps = 200; }
  if (name === 'qsort') {
    const unsorted = a.slice(0,1024);
    run = () => { u32.set(unsorted,src/4); fn(src,0,1024); return u32[src/4+511]; };
    reps = 500;
  }
  if (name === 'sha256') {
    u8.set(bytes.slice(0,8192),src);
    run = () => { fn(src,8192,out); return u32[out/4]; }; reps = 200;
  }
  if (name === 'byte_scan') {
    u8.set(bytes.slice(0,32768),src); run = () => fn(src,32768,42); reps = 4000;
  }
  if (name === 'simd_dot') {
    u32.set(a.slice(0,4096),src/4); u32.set(b.slice(0,4096),rhs/4);
    run = () => fn(src,rhs,4096); reps = 8000;
  }
  const expected = run();
  for (let i = 0; i < reps; ++i) assert.equal(run(), expected);
  const samples = [];
  for (let s = 0; s < 7; ++s) {
    let acc = 0;
    const start = performance.now();
    for (let i = 0; i < reps; ++i) acc = (acc + run()) | 0;
    samples.push((performance.now() - start)*1e6/reps);
    assert.equal(acc,Math.imul(expected,reps));
  }
  return {ns: +samples.sort((x,y) => x-y)[3].toFixed(2), expected};
}
{
  const {fn,u8} = load('wide','');
  const data = new BigUint64Array(u8.buffer,src,8);
  data.set([2n ** 63n,2n ** 63n - 1n,3n,7n]);
  assert.equal(fn(BigInt(src),4n,4n),9n);
  assert.deepEqual([...data.slice(0,4)],[2n ** 63n,2n ** 64n-1n,2n,9n]);
  assert.throws(() => fn(BigInt(src),3n,2n),WebAssembly.RuntimeError);
  assert.throws(() => fn(BigInt(src),0n,-1n),WebAssembly.RuntimeError);
}
const budgets = {fib:87, qsort:238, sha256:1129, byte_scan:186, simd_dot:228};
let tests = 0, ratios = 0;
for (const name of names) {
  const blade = load(name,''), clang = load(name,'clang_');
  assert(blade.bytes <= budgets[name], name+' exceeded byte budget');
  assert(blade.bytes <= clang.bytes, name+' larger than clang -Oz');
  const count = check(name,blade);
  assert.equal(check(name,clang),count); tests += count;
  const report = {name, blade:blade.bytes, clang:clang.bytes, checks:count};
  ratios += blade.bytes/clang.bytes;
  if (bench) {
    const x = time(name,blade), y = time(name,clang);
    assert.equal(x.expected,y.expected);
    Object.assign(report,{blade_ns:x.ns,clang_ns:y.ns,checksum:x.expected});
  }
  console.log(JSON.stringify(report));
}
assert.equal(tests,420);
console.log(JSON.stringify({v8_checks_passed:tests,avg_size_ratio_vs_clang_oz:+(ratios/names.length).toFixed(6)}));
