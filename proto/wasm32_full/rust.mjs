// Generate no_std Rust source for the same stack IR, not a Wasm object.
// Each stack push binds an SSA temporary so calls and loads stay in order.
import {live,mem,simd} from './emit.mjs';
const types = {i:'u32',q:'u64',v:'v128',f:'f32'};
function lower(name, f, program) {
  let seq = 0;
  const lines = [], stack = [], control = [];
  const write = s => lines.push(s);
  function push(expr) {
    const tmp = 't' + seq++;
    write('let '+tmp+' = '+expr+';'); stack.push(tmp);
  }
  function pop() {
    if (!stack.length) throw Error(name + ': empty stack');
    return stack.pop();
  }
  const locals = f.types.map((t,i) => 'mut l'+i+':'+types[t]);
  if (name === 'run') write('#[no_mangle] pub');
  write('unsafe fn '+name+'('+locals.slice(0,f.n).join(',')+')'+(f.result?' -> u32':'')+' {');
  for (const l of locals.slice(f.n)) write('let '+l+'=core::mem::zeroed();');
  for (const word of f.code) {
    const [op,arg] = word.split(':');
    if (word === 'if') { write('if '+pop()+'!=0 {'); control.push({}); }
    else if (word === 'else') write('} else {');
    else if (word === 'end') { if (control.pop().branch === 'continue') write('break;'); write('}'); }
    else if (word === 'loop' || word === 'block') {
      const label = "'b" + seq++;
      write(label+': '+(word === 'loop'?'loop ':'')+'{');
      control.push({label,branch:word === 'loop'?'continue':'break'});
    } else if (op === 'br' || op === 'brif') {
      const dst = control.at(-1-Number(arg));
      if (!dst?.label) throw Error('bad branch ' + word);
      const branch = dst.branch+' '+dst.label+';';
      write(op === 'br' ? branch : 'if '+pop()+'!=0 {'+branch+'}');
    } else if (word === 'ret') write('return '+(f.result ? pop() : '')+';');
    else if (word === 'trap') write('unreachable();');
    else if (word === 'drop') pop();
    else if (word === 'copy' || word === 'fill') {
      const len=pop(), val=pop(), dst=pop();
      write(word === 'copy' ? 'core::ptr::copy('+val+' as *const u8,'+dst+' as *mut u8,'+len+' as usize);'
        : 'core::ptr::write_bytes('+dst+' as *mut u8,'+val+' as u8,'+len+' as usize);');
    } else if (Object.hasOwn(mem,op)) {
      const t = mem[op][2], v = op[0] === 'S' ? pop() : null;
      const addr = '(('+pop()+'+'+(arg ?? 0)+') as *mut '+t+')';
      if (v) write(addr+'.write_unaligned('+v+(t === 'u8'?' as u8':'')+');');
      else push(addr+'.read_unaligned()'+(t === 'u8'?' as u32':''));
    } else if (word[0] === '@' || Object.hasOwn(simd,word)) {
      const def = program[word.slice(1)];
      const [,func,n] = simd[word] ?? [0,word.slice(1),def.n];
      const args = stack.splice(stack.length-n,n);
      const call = func+'('+args.join(',')+(word==='splat'?' as u8':'')+')';
      if (word[0] === '@' && !def.result) write(call+';'); else push(call);
    } else if (word === 'table') push('TABLE.as_ptr() as u32');
    else if (Number.isInteger(+word)) push((+word>>>0)+'u32');
    else if (arg) write('l'+f.names.indexOf(arg)+'='+pop()+';');
    else if (f.names.includes(word)) push('l'+f.names.indexOf(word));
    else if (word === 'select') { const c=pop(), y=pop(); push('if '+c+'!=0 {'+pop()+'}else{'+y+'}'); }
    else if (word === '!') push('('+pop()+'==0) as u32');
    else if (word === 'bits') push(pop()+'.to_bits()');
    else {
      let b=pop(), a=pop();
      if (word.endsWith('s')) { a='('+a+' as i32)'; b='('+b+' as i32)'; }
      const op = word.replace(/[sqf]/g,'');
      if (word === 'ror') push(a+'.rotate_right('+b+')');
      else push('('+a+op+b+')'+(['==','!=','<=','>=','>','<'].includes(op)?' as u32':''));
    }
  }
  if (f.result && stack.length) write(pop());
  if (stack.length || control.length) throw Error(name+': unbalanced Rust lowering');
  write('}');
  return lines.join('\n');
}
export function rust(program) {
  const src = ['#![no_std]', 'use core::arch::wasm32::*;'];
  if (program.table) src.push('static TABLE:[u32;'+program.table.length+']=['+program.table.join(',')+'];');
  for (const name of live(program)) src.push(lower(name,program[name],program));
  return src.join('\n');
}
