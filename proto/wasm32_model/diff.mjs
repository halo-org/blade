// Binary modules cross the model boundary, not predecoded instructions.
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';

let seed = 0x120012;
const rand = () => (seed = (Math.imul(seed,1664525) + 1013904223) >>> 0);
const range = n => Math.floor(rand() / 2**32 * n);
const pick = xs => xs[range(xs.length)];
const I32=127, I64=126, VOID=64, end=11;
const data = (...args) => args.flat(Infinity);
function leb(n, signed=false) {
  const bytes = [];
  let x = BigInt(n);
  for (;;) {
    const b = Number(x & 127n);
    x >>= 7n;
    if (signed ? (x === ((b & 64) ? -1n : 0n)) : !x) return [...bytes,b];
    bytes.push(b | 128);
  }
}
function sized(items) {
  const bytes = data(items);
  return [...leb(bytes.length), ...bytes];
}
const section = (id,body) => [id,sized(body)];
const simd = op => [253,leb(op)];
const i = n => [65,leb(BigInt.asIntN(32, BigInt(n)),true)];
const l = n => [66,leb(BigInt.asIntN(64, BigInt(n)),true)];
const lanes = () => [simd(12), Array.from({length:16}, () => range(256))];
const u64 = () => (BigInt(rand()) << 32n) | BigInt(rand());
const sig = (params,result) => [96,params.length,params,1,result];
const fn = (code,locals=0) => sized([locals ? [1,locals,I32] : 0,code,end]);
function program(code, result=I32, {locals=0, helper, pages}={}) {
  const n = helper ? 2 : 1;
  return Buffer.from(data([0,97,115,109,1,0,0,0],
    section(1,[n,sig([],result),helper ? sig([I32,I32],I32) : []]),
    section(3,[n,0,helper ? 1 : []]),
    pages === undefined ? [] : section(5,[1,1,pages,1]),
    section(7,[1,3,114,117,110,0,0]),
    section(10,[n,fn(code,locals),helper ? fn(helper) : []])));
}

const modules = [], oracle = [], sources = new Set(), counts = {};
function add(bytes, group, invalid=false) {
  const id = bytes.toString('hex');
  assert.ok(!sources.has(id),'duplicate module');
  sources.add(id);
  let expected;
  try {
    const instance = new WebAssembly.Instance(new WebAssembly.Module(bytes));
    const value = instance.exports.run();
    expected = BigInt.asUintN(typeof value === 'number' ? 32 : 64, BigInt(value)).toString();
  } catch (e) {
    if (e instanceof WebAssembly.CompileError && invalid) expected = 'invalid';
    else if (e instanceof WebAssembly.RuntimeError) {
      if (/by zero/.test(e.message)) expected = 'zero';
      else if (/unrepresentable|overflow/.test(e.message)) expected = 'overflow';
      else if (/bounds/.test(e.message)) expected = 'bounds';
      else if (/unreachable/.test(e.message)) expected = 'unreachable';
      else throw e;
    } else throw e;
  }
  assert.equal(expected === 'invalid', invalid, id);
  counts[group] = (counts[group] ?? 0) + 1;
  if (!/^\d/.test(expected)) counts[expected] = (counts[expected] ?? 0) + 1;
  const length = Buffer.alloc(4);
  length.writeUInt32LE(bytes.length);
  modules.push(length,bytes);
  oracle.push(expected);
}

for (const t of [I32,I64]) {
  const c = t===I32 ? i : l, first = t===I32 ? 0x67 : 0x79, cmp = t===I32 ? 0x45 : 0x50;
  const sign = 1n << (t===I32 ? 31n : 63n);
  const edges = [0n,1n,-1n,sign,sign-1n,sign+1n,31n,32n,63n,64n];
  for (const a of edges) {
    for (let op=0; op<3; ++op) add(program([c(a),first+op],t),'integer');
    add(program([c(a),cmp]),'integer');
    for (const b of edges) {
      for (let op=3; op<=17; ++op) add(program([c(a),c(b),first+op],t),'integer');
      for (let op=1; op<=10; ++op) add(program([c(a),c(b),cmp+op]),'integer');
    }
  }
  for (let j=0; j<1600; ++j) {
    const expr = [c(u64())];
    for (let k=0; k<6; ++k) {
      const op = range(18);
      if (op>=3) expr.push(c(range(2) ? u64() : pick(edges)));
      expr.push(first+op);
    }
    expr.push(c(u64()),i(range(2)),27);
    if (t===I32) expr.push(pick([0xac,0xad]));
    else expr.push(0xa7);
    add(program(expr,t===I32 ? I64 : I32),'expression');
  }
}

for (let j=0; j<1800; ++j) {
  const [store,c] = pick([[54,i],[55,l],[58,i],[59,i],[60,l],[61,l],[62,l]]);
  const load = pick([40,41,44,45,46,47,48,49,50,51,52,53]);
  const t = load===41 || load>=48 ? I64 : I32;
  const address = pick([0,1,7,65528,65529,65532,65535,65536,-1,range(65536)]);
  const offset = pick([0,0,0,1,5,0xffffffff]);
  add(program([i(address), c(u64()),store,0,leb(offset),i(address),load,0,leb(offset)],
              t,{pages: range(10) ? 1 : 0}),'memory');
}

for (let j=0; j<600; ++j) {
  // Sum into local 1; forward br_if exits the block, br restarts the loop.
  add(program([i(range(25)),33,0,i(rand()),33,1, 2,VOID,3,VOID,
    32,0,69,13,1, 32,1,32,0,106,33,1, 32,0,i(1),107,33,0,12,0,
    end,end,32,1],I32,{locals:2}), 'loop');
  // Three branch depths all carry i32. An extra value must be discarded.
  add(program([2,I32,2,I32,2,I32,i(999),i(rand()),i(pick([0,1,2,-1])),
    14,2,0,1,2,end,i(1),106,end,i(2),106,end]), 'table');
  add(program([i(rand()),34,0,32,0,i(rand()),0x49,4,I32,i(3),5,i(7),end,
    16,1],I32,{locals:1,helper:[32,0,32,1,pick([106,107,108,109,115]),15,0]}), 'call');
  add(program([2,I32,i(rand()),i(range(2)),13,0,i(13),106,end]), 'br_if');
}
for (let j=0; j<1500; ++j) {
  const addr = pick([0,3,65520,65521,-1]);
  const rhs = range(2) ? lanes() : [i(rand()),simd(17)];
  add(program([i(addr),lanes(),rhs,simd(pick([78,80,81,174,177,181])),simd(77),
    simd(11),0,0,i(addr),simd(0),0,0,simd(27),range(4)],I32,{pages:1}), 'simd');
}
for (let j=0; j<64; ++j) {
  // Call frames have distinct locals, but all calls operate on one memory.
  add(program([i(range(24)),i(rand()),16,1],I32,{helper:[32,0,69,4,I32,32,1,
    5,32,0,i(1),107,32,1,32,0,106,16,1,end]}),'recursion');
  add(program([i(7),i(rand()),16,1,26,i(8),45,0,0],I32,
      {pages:1,helper:[32,0,32,1,54,2,0,i(0)]}), 'shared_memory');
}
add(program([0]),'dead');
add(program([0,106]),'dead');
add(program([65,255,255,255,255,127]),'padded');
add(program([65,128,0]),'padded');
add(program([i(0),i(0),32,0,26,106],I32,{locals:1}),'local');
add(program([i(4),2,VOID,i(1),4,VOID,1,end,end]),'nested');
add(program([2,I32,3,I32,i(9),12,1,end,end]),'nested');
add(program([i(98),12,0,0]),'return');
const valid = program([i(0)]);
for (const k of [0,1,2,3,4,5,6,7,9,10,valid.length-1]) add(valid.subarray(0,k),'malformed',true);
for (const bad of [[], [i(0),i(1)], [l(3)], [l(3),i(2),106], [i(1),106],
    [32,0], [16,2], [i(0),4,I32,i(1),end], [12,1], [5], [i(7),26],
    [2,VOID,i(2),end,i(1)], [2,VOID,i(1),i(2),14,1,0,1,end,i(3)],
    [65,128,128,128,128,128,0], [65,128,128,128,128,8],
    [66,128,128,128,128,128,128,128,128,128,1,167],
    [lanes(),simd(27),4], [i(0),40,3,0], [i(0),40,0,0]]) {
  const pages = bad[1]===40 && bad[2]===3 ? 1 : undefined;
  add(program(bad,I32,{pages}),'malformed',true);
}
// Test boundary checking on well-typed prefixes with malformed framing.
add(Buffer.concat([valid,Buffer.from([10,1,0])]),'malformed',true);
add(Buffer.concat([valid,Buffer.from([0xff])]),'malformed',true);
add(program([i(1),16,1],I32,{helper:[32,0]}),'malformed',true);
add(program([i(0),i(1),16,1],I32,{helper:[l(0)]}),'malformed',true);
const proc = spawnSync(process.argv[2] ?? './runner',[],{input:Buffer.concat(modules),encoding:'utf8'});
if (proc.error) throw proc.error;
assert.equal(proc.status,0,proc.stderr);
const actual = proc.stdout.trimEnd().split('\n');
assert.equal(actual.length,oracle.length);
let errors = 0;
for (let j=0; j<oracle.length; ++j) {
  if (actual[j] !== oracle[j] && ++errors <= 5)
    console.error({j,wasm:modules[2*j+1].toString('hex'),expected:oracle[j],actual:actual[j]});
}
const run = oracle.length - counts.malformed;
console.log(JSON.stringify(counts));
console.log('diff_programs_run='+run+' diff_mismatches='+errors);
assert.ok(run >= 10000);
assert.equal(errors,0);
