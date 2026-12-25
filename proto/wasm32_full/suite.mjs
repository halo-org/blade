import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {writeFileSync} from 'node:fs';
import {join,resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {programs} from './algorithms.mjs';
import {emit,fn,sleb,uleb} from './emit.mjs';

const cwd = resolve(process.argv[2] ?? '../../build/wasm32_full');
const samples = +(process.argv[3] ?? 3);
assert(Number.isInteger(samples) && samples>0 && samples%2===1);
const run = fileURLToPath(new URL('./run.mjs',import.meta.url));
const modes=['blade','Oz','O3','rust'];
const totals=Object.fromEntries(modes.map(k=>[k,{bytes:0,gzip:0,wins:0,ratio:0}]));
const rows=[];
for (const name of Object.keys(programs)) {
  const group = {};
  for (const mode of modes) {
    const report = JSON.parse(execFileSync(process.execPath,[run,name,mode,String(samples)],
      {cwd,encoding:'utf8',timeout:120000}));
    group[mode]=report;
    assert.equal(report.checksum,group.blade.checksum);
    const total=totals[mode];
    total.bytes+=report.bytes; total.gzip+=report.gzip;
    total.wins+=group.blade.bytes < report.bytes;
    total.ratio+=group.blade.bytes/report.bytes;
    rows.push(report);
  }
  console.log(name, group.blade.checksum,...modes.map(k=>{
    const r=group[k]; return k+':'+r.bytes+'/'+r.gzip+'/'+r.ms+'ms';
  }));
}
for (const k of modes) totals[k].ratio=+(totals[k].ratio/8).toFixed(6);
console.log(JSON.stringify({samples,v8_checksums_passed:rows.length/modes.length,totals}));
writeFileSync(join(cwd,'results.json'),JSON.stringify({rows,totals,samples},null,2));

// Dead functions and unused tables must leave no signatures or bytes behind.
const base=programs.quicksort;
assert.deepEqual(emit({...base,unused:fn('','','table L'),table:[17]}),emit(base));
assert.throws(()=>emit({run:fn('','','@missing')}));
assert.deepEqual(uleb(128),[128,1]);
assert.deepEqual(sleb(-65),[191,127]);
assert.deepEqual(sleb(0xffffffff),[127]);
function instantiate(program) {
  return new WebAssembly.Instance(new WebAssembly.Module(emit(program))).exports;
}
// The canonical byte corpus does not contain all 256 possible input values.
const scan=instantiate(programs.byte_scan), bytes=new Uint8Array(scan.memory.buffer);
for(let i=0;i<256;++i) bytes[101+i]=i;
scan.run(101,256,501);
for(let i=0;i<256;++i) {
  const ch=String.fromCharCode(i);
  const want=(i===32 || (9<=i && i<=13)) | ('()[]{}'.includes(ch)<<1)
    | (',:;'.includes(ch)<<2) | ((i===34)<<3);
  assert.equal(bytes[501+i],want);
}
const sort=instantiate(programs.quicksort), keys=new BigUint64Array(sort.memory.buffer);
for (const n of [0,1,2,19,20,21,29,1000]) {
  for(let i=0;i<n;++i) keys[i]=(BigInt(i%7)<<62n)|BigInt(i%3);
  const sorted=keys.slice(0,n).sort();
  sort.run(0,n,0); assert.deepEqual(keys.slice(0,n),sorted);
}
