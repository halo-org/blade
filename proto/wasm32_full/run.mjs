import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {closeSync,openSync,readFileSync,readSync,statSync,unlinkSync,writeFileSync} from 'node:fs';
import {performance} from 'node:perf_hooks';
import {gzipSync} from 'node:zlib';

// Output capacity includes scratch space; the oracle reads only live results.
const cases = {
  quicksort:[1000000,0], sha256:[67108864,32], byte_scan:[67108864,67108864],
  sexpr_parse:[10485760,16*10485761], btree_ops:[500000,12000000],
  simd_dot:[1000000,4000000], sat_tiny:[8,8*804], mini_compile:[50000,300000]
};
const [name,mode,reps] = process.argv.slice(2);
const [count,space] = cases[name];
const raw = readFileSync(name+'.'+mode+'.wasm');
assert(WebAssembly.validate(raw));
const module = new WebAssembly.Module(raw);
assert.deepEqual(WebAssembly.Module.imports(module),[]);
const {memory,run} = new WebAssembly.Instance(module).exports;
const path = name+'.bin', fd = openSync(path,'r'), dot = name==='simd_dot';
const size = dot ? 8000000 : statSync(path).size;
const src = 131072, out = src+(dot ? 4000000 : size+128);
const pages = Math.ceil((out+space)/65536);
if (pages*65536 > memory.buffer.byteLength) memory.grow(pages-memory.buffer.byteLength/65536);
const data = new Uint8Array(memory.buffer);
const samples = [];
let ret, previous;
for (let rep=0; rep <= +reps; ++rep) {
  let elapsed = 0;
  if (dot) data.fill(0,src-128,src);
  for (let chunk=0; chunk<(dot ? 100 : 1); ++chunk) {
    let got=0;
    while (got < size) {
      const n=readSync(fd,data,src+got,size-got,chunk*size+got);
      assert(n>0); got+=n;
    }
    const start=performance.now();
    ret=run(src,count,out)>>>0;
    elapsed+=performance.now()-start;
  }
  if (rep) { assert.equal(ret,previous); samples.push(elapsed); }
  previous=ret;
}
closeSync(fd);
const lengths={quicksort:size,sha256:32,byte_scan:space,sexpr_parse:16*(ret+1),
  btree_ops:4*count,sat_tiny:space,mini_compile:ret,simd_dot:0};
const base=name==='quicksort'?src:out;
const result=name+'.'+mode+'.result';
writeFileSync(result,data.subarray(base,base+lengths[name]));
const stream=openSync(result,'r');
let checksum;
try {
  checksum=execFileSync('./'+name+'.oracle',[String(ret)],{encoding:'utf8',stdio:[stream,'pipe','inherit']}).trim();
} finally { closeSync(stream); unlinkSync(result); }
samples.sort((a,b)=>a-b);
console.log(JSON.stringify({name,mode,bytes:raw.length,gzip:gzipSync(raw,{level:9}).length,
  ms:+samples[samples.length>>1].toFixed(4),checksum}));
