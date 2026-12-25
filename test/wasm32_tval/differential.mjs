// Separate execution oracle, not used by the C proof checker.
import {readFileSync} from 'node:fs';
import {strictEqual, deepStrictEqual} from 'node:assert';

let seed = 0x811c9dc5;
function word() {
  seed ^= seed << 13; seed ^= seed >>> 17; seed ^= seed << 5;
  return seed >>> 0;
}
const rotr = (x,n) => (x >>> n) | (x << (32-n));
function unsigned64() { return (BigInt(word()) << 32n) + BigInt(word()); }
const unsigned = x => BigInt.asUintN(64,x);
let count = 0;
for (const name of ['fib','partition','sha256_mix','strlen64','add4','divs32',
                    'divs64','divu32','divu64','swap','guarded','masked']) {
  const bin = readFileSync(name+'.wasm');
  const {instance} = await WebAssembly.instantiate(bin);
  const {memory,run} = instance.exports;
  const bytes = new Uint8Array(memory.buffer);
  const w = new Uint32Array(memory.buffer);
  const view = new DataView(memory.buffer);
  for (let k=0; k<512; k++) {
    const x = word(), y = word();
    for (let j=0; j<64; j++) w[j] = word();
    switch (name) {
    case 'fib': {
      const n = k%47;
      let a=0, b=1;
      for (let j=0; j<n; j++) [a,b]=[b,a+b];
      strictEqual(run(n),a); break;
    }
    case 'partition': {
      let split=0;
      const a=w.slice();
      for (let j=0; j<8; j++) if (a[j]<x) {
        [a[j],a[split]]=[a[split],a[j]];
        ++split;
      }
      strictEqual(run(x),split); deepStrictEqual(w,a); break;
    }
    case 'sha256_mix':
      strictEqual(run(x),rotr(x,2)^rotr(x,13)^rotr(x,22)); break;
    case 'strlen64': {
      const start=k%2 ? 65536-64 : x%32;
      bytes.fill(97,start,start+64);
      if (k%65<64) bytes[start+k%65]=0;
      strictEqual(run(start),k%65); break;
    }
    case 'add4': {
      const dest=[65536-16,0,8,4,1,15,65536-17][k%7];
      const a=bytes.slice(), mirror=new DataView(a.buffer);
      // Both source vectors load before the possibly overlapping store.
      for (let j=0; j<4; j++) mirror.setUint32(dest+4*j,w[j]+w[j+4],true);
      strictEqual(run(dest,0,16),dest); deepStrictEqual(bytes,a); break;
    }
    case 'divs32': {
      const a=x>>>1, b=k%3 ? y|0 : 0;
      strictEqual(run(a,b),b ? (a/b)|0 : 0); break;
    }
    case 'divu32': strictEqual(run(x,y||1)>>>0,Math.floor(x/(y||1))); break;
    case 'divs64': {
      const a=BigInt.asIntN(64,unsigned64()), b=(unsigned64()>>1n)||1n;
      strictEqual(run(a,b),a/b); break;
    }
    case 'divu64': {
      const a=unsigned64(), b=unsigned64()||1n;
      strictEqual(unsigned(run(a,b)),a/b); break;
    }
    case 'swap': {
      const i=k%8===0 ? 65532 : x%128;
      const j=k%8===1 ? i : k%8===2 ? i+1 : y%128;
      const a=bytes.slice(), mirror=new DataView(a.buffer);
      const left=view.getUint32(i,true), right=view.getUint32(j,true);
      mirror.setUint32(i,right,true); mirror.setUint32(j,left,true);
      strictEqual(run(i,j)>>>0,mirror.getUint32(i,true)); deepStrictEqual(bytes,a); break;
    }
    case 'guarded': {
      const addr=[x,65532,65533,0xffffffff,k%128][k%5];
      strictEqual(run(addr)>>>0,addr>65532 ? 0 : view.getUint32(addr,true)); break;
    }
    case 'masked': strictEqual(run(x)>>>0,w[32+(x&15)]); break;
    default: throw new Error(name);
    }
    ++count;
  }
}
strictEqual(count,12*512);
console.log('v8_diff_calls='+count);
