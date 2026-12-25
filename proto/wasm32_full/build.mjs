import {execFileSync} from 'node:child_process';
import {closeSync, mkdirSync, openSync, writeFileSync} from 'node:fs';
import {fileURLToPath} from 'node:url';
import {join,resolve} from 'node:path';
import {emit} from './emit.mjs';
import {programs} from './algorithms.mjs';
import {clang} from './clang.mjs';
import {rust} from './rust.mjs';

const dir = fileURLToPath(new URL('.',import.meta.url));
const build = resolve(process.argv[2] ?? '../../build/wasm32_full');
mkdirSync(build,{recursive:true});
const cmd = (exe,...args) => execFileSync(exe,args,{cwd:build,encoding:'utf8'}).trim();
const rustroot = cmd('rustc','--print','sysroot');
const host = cmd('rustc','-vV').match(/host: (.*)/)[1];
const lld = join(rustroot,'lib','rustlib',host,'bin','rust-lld');
const target = '--target=wasm32-unknown-unknown';
const macros = {quicksort:'SORT',sha256:'SHA',byte_scan:'SCAN',sexpr_parse:'PARSE',btree_ops:'TREE',simd_dot:'DOT',sat_tiny:'SAT',mini_compile:'MINI'};
const link = (obj,file) => cmd(lld,'-flavor','wasm','--no-entry','--strip-all','--gc-sections','--compress-relocations',
  '--export-memory','--export=run','--global-base=65536','-z','stack-size=32768',obj,'-o',file);
for (const name of process.argv.length>3 ? process.argv.slice(3) : Object.keys(programs)) {
  const program = programs[name];
  const path = ext => join(build,name+ext);
  const bytes = emit(program);
  new WebAssembly.Module(bytes);
  writeFileSync(path('.blade.wasm'),bytes);
  writeFileSync(path('.c'),clang(name));
  for (const mode of ['Oz','O3']) {
    cmd('clang',target,'-'+mode,'-msimd128','-mbulk-memory','-ffreestanding','-ffunction-sections',
      '-fdata-sections','-c',name+'.c','-o',name+'.o');
    link(name+'.o',name+'.'+mode+'.wasm');
  }
  writeFileSync(path('.rs'),rust(program));
  cmd('rustc',target,'--crate-type=lib','--edition=2021','--emit=obj','-Awarnings','-Copt-level=z',
    '-Ctarget-feature=+simd128,+bulk-memory','-Ccodegen-units=1','-Cpanic=abort',name+'.rs','-o',name+'.o');
  link(name+'.o',name+'.rust.wasm');
  const source = resolve(dir,'../../bench/ref_c/'+name+'.c');
  cmd('cc','-std=c11','-O3','-D'+macros[name],'-DSOURCE="'+source+'"',join(dir,'oracle.c'),'-o',name+'.oracle');
  const fd = openSync(path('.bin'),'w');
  try { execFileSync(path('.oracle'),[],{stdio:['ignore',fd,'inherit']}); }
  finally { closeSync(fd); }
  console.log('built',name);
}
