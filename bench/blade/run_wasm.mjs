// Match ref_c/main.c: one warmup, five samples, check every result.
import {readFileSync} from 'node:fs';
const [path, expected] = process.argv.slice(2);
const {instance} = await WebAssembly.instantiate(readFileSync(path));
const {prepare, run, checksum} = instance.exports;
const samples = [];
for (let i=-1; i<5; i++) {
  prepare();
  const start = process.hrtime.bigint();
  run();
  const elapsed = process.hrtime.bigint() - start;
  const actual = BigInt.asUintN(64, checksum()).toString(16).padStart(16, '0');
  if (actual !== expected) throw new Error(path + ': unexpected checksum ' + actual);
  if (i >= 0) samples.push(Number(elapsed)/1e6);
}
console.log(samples.sort((a,b) => a-b)[2]);
