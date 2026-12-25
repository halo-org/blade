// Stack IR: words are local reads, :name sets a local, @name calls a
// function. Typed locals name/q, name/f and name/v denote i64, f32, v128.
const list = s => s.trim() ? s.trim().split(/\s+/) : [];
export function fn(args, locals, code, result = 1) {
  const ns = list(args).concat(list(locals));
  const types = ns.map(x => x.split('/')[1] ?? 'i');
  const names = ns.map(x => x.split('/')[0]);
  if (new Set(names).size !== names.length) throw Error('duplicate local');
  return {n:list(args).length,names,types,code:list(code),result};
}
export const proc = (...args) => fn(...args,0);
export function live(program) {
  const names = new Set(['run']);
  for (const name of names) {
    if (!program[name]?.code) throw Error('no definition: ' + name);
    for (const word of program[name].code) if (word.startsWith('@')) names.add(word.slice(1));
  }
  return [...names];
}
export function uleb(n) {
  if (!Number.isInteger(n) || n < 0 || n > 0xffffffff) throw RangeError('non-u32');
  const out = [];
  while (n >= 128) { out.push((n & 127)|128); n >>>= 7; }
  return [...out,n];
}
export function sleb(n) {
  if (!Number.isInteger(n) || n < -2147483648 || n > 4294967295) throw RangeError('non-i32');
  n |= 0;
  const out = [];
  while (n < -64 || n > 63) { out.push((n & 127)|128); n >>= 7; }
  return [...out,n&127];
}
const plain = {
  'trap':0, else:5, end:11, ret:15, drop:26, select:27,
  '!':0x45, '==':0x46, '!=':0x47, '<s':0x48, '<':0x49, '>s':0x4a, '>':0x4b,
  '<=':0x4d, '>=s':0x4e, '>=':0x4f, 'q<':0x54, 'q>':0x56,
  '+':0x6a, '-':0x6b, '*':0x6c, '/':0x6e, '%':0x70, '&':0x71, '|':0x72, '^':0x73,
  '<<':0x74, '>>':0x76, ror:0x78, 'f+':0x92, bits:0xbc,
};
export const mem = {B:[0x2d,0,'u8'],L:[0x28,2,'u32'],Q:[0x29,3,'u64'],F:[0x2a,2,'f32'],V:[0xfd,4,'v128'],
  SB:[0x3a,0,'u8'],S:[0x36,2,'u32'],SQ:[0x37,3,'u64'],SV:[0xfd,4,'v128']};
export const simd = {
  swizzle:[14,'i8x16_swizzle',2], vshr:[109,'u8x16_shr',2],
  splat:[15,'u8x16_splat',1], veq:[35,'i8x16_eq',2], vle:[42,'u8x16_le',2],
  vand:[78,'v128_and',2], vor:[80,'v128_or',2], vsub:[113,'i8x16_sub',2],
  vadd:[228,'f32x4_add',2], vmul:[230,'f32x4_mul',2],
};
const type = {i:127,q:126,f:125,v:123};
const vec = xs => [...uleb(xs.length),...xs.flat()];
const sec = (id,bytes) => [id,...uleb(bytes.length),...bytes];
const str = s => vec([...new TextEncoder().encode(s)]);
function body(f, names) {
  const groups = [];
  for (const t of f.types.slice(f.n)) {
    if (groups.at(-1)?.[1] === type[t]) groups.at(-1)[0]++;
    else groups.push([1,type[t]]);
  }
  const bytes = vec(groups.map(([n,t]) => [...uleb(n),t]));
  for (let j = 0; j < f.code.length; ++j) {
    const word = f.code[j], [op,arg] = word.split(':');
    if (Object.hasOwn(plain,word)) bytes.push(plain[word]);
    else if (['loop','block','if'].includes(word)) bytes.push({block:2,loop:3,if:4}[word],64);
    else if (op === 'br' || op === 'brif') bytes.push(op === 'br' ? 12 : 13,...uleb(+arg));
    else if (word === 'copy') bytes.push(252,10,0,0);
    else if (word === 'fill') bytes.push(252,11,0);
    else if (Object.hasOwn(mem,op)) {
      const [code,align] = mem[op]; bytes.push(code);
      if (code === 253) bytes.push(op === 'V' ? 0 : 11);
      bytes.push(align,...uleb(+(arg ?? 0)));
    } else if (Object.hasOwn(simd,word)) bytes.push(253,...uleb(simd[word][0]));
    else if (word[0] === '@') bytes.push(16,...uleb(names.indexOf(word.slice(1))));
    else if (word === 'table') bytes.push(65,...sleb(0));
    else if (Number.isInteger(+word)) bytes.push(65,...sleb(+word));
    else {
      const id = f.names.indexOf(arg ?? word);
      if (id < 0) throw Error('bad word: ' + word);
      let code = arg ? 33 : 32;
      if (arg && arg === f.code[j+1]) { code = 34; ++j; }
      bytes.push(code,...uleb(id));
    }
  }
  bytes.push(11);
  return [...uleb(bytes.length),...bytes];
}
export function emit(program) {
  const names = live(program), sigs = [], indices = new Map();
  const funcs = names.map(name => {
    const f = program[name], args = f.types.slice(0,f.n).map(t => type[t]);
    const sig = [96,...vec(args),...vec(f.result ? [127] : [])];
    if (!indices.has(String(sig))) { indices.set(String(sig),sigs.length); sigs.push(sig); }
    return uleb(indices.get(String(sig)));
  });
  const out = [0,97,115,109,1,0,0,0,...sec(1,vec(sigs)),...sec(3,vec(funcs)),
    ...sec(5,[1,0,2]),...sec(7,vec([[...str('run'),0,0],[...str('memory'),2,0]])),
    ...sec(10,vec(names.map(name => body(program[name],names))))];
  if (names.some(name => program[name].code.includes('table'))) {
    const data = new Uint8Array(Uint32Array.from(program.table).buffer);
    out.push(...sec(11,[1,0,65,0,11,...vec([...data])]));
  }
  return Uint8Array.from(out);
}
