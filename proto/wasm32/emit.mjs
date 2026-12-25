// Direct Wasm32 encoding. All function parameters and locals are i32;
// structured blocks are void. Vectors may flow directly on the stack.
function uint(n) {
  if (!Number.isInteger(n) || n < 0 || n > 0xffffffff) throw RangeError('expected u32');
  return n;
}

export function uleb(n) {
  uint(n);
  const bytes = [];
  while (n >= 128) {
    bytes.push((n & 127) | 128);
    n >>>= 7;
  }
  return [...bytes, n];
}

export function sleb(n) {
  if (!Number.isInteger(n) || n < -2147483648 || n > 2147483647) throw RangeError('expected i32');
  const bytes = [];
  while (n < -64 || n > 63) {
    bytes.push((n & 127) | 128);
    n >>= 7;
  }
  return [...bytes, n & 127];
}

export const ins = (op, arg = 0) => ({op, arg});
export function fn(params, locals, result, ...body) {
  if (typeof result !== 'boolean') throw TypeError('expected result flag');
  const code = body.flat(Infinity).map(i => typeof i === 'string' ? ins(i) : i);
  return {params: uint(params), locals: uint(locals), result, code};
}

const plain = new Map(Object.entries({
  unreachable: 0x00, else: 0x05, end: 0x0b, return: 0x0f, drop: 0x1a,
  eqz: 0x45, eq: 0x46, ne: 0x47, lt_s: 0x48, lt_u: 0x49, gt_s: 0x4a,
  gt_u: 0x4b, le_s: 0x4c, le_u: 0x4d, ge_s: 0x4e, ge_u: 0x4f,
  add: 0x6a, sub: 0x6b, mul: 0x6c, and: 0x71, or: 0x72, xor: 0x73,
  shl: 0x74, shr_u: 0x76, rotr: 0x78,
}));
const memoryOps = new Map(Object.entries({
  load: [0x28, 2], load8: [0x2d, 0], store: [0x36, 2], store8: [0x3a, 0],
  'v128.load': [0xfd, 0, 4], 'v128.store': [0xfd, 11, 4],
}));
const localOps = new Map([['get', 0x20], ['set', 0x21], ['tee', 0x22]]);
const blocks = new Map([['block', 2], ['loop', 3], ['if', 4]]);
const vec = entries => [...uleb(entries.length), ...entries.flat()];
const section = (id, payload) => [id, ...uleb(payload.length), ...payload];
const str = s => vec([...new TextEncoder().encode(s)]);
const constant = n => [0x41, ...sleb(n | 0)];

// Exports root a direct-call graph. Private data has symbolic addresses and
// is live only through addr relocations; externally visible data is a root.
export function live(program) {
  const {functions, exports, data = {}, memory} = program;
  const names = new Set(exports);
  if (names.size !== exports.length || names.has(memory?.export)) throw Error('duplicate export');
  const segments = new Set(Object.keys(data).filter(k => data[k].public));
  let needsMemory = !!memory?.export;
  for (const name of names) {
    if (!Object.hasOwn(functions, name)) throw Error('undefined function: ' + name);
    for (const {op, arg} of functions[name].code) {
      if (op === 'call') names.add(arg);
      if (op === 'addr') segments.add(arg);
      if (memoryOps.has(op)) needsMemory = true;
    }
  }
  needsMemory ||= !!segments.size;
  if (needsMemory && (!memory || uint(memory.pages) > 65536)) throw Error('invalid memory');
  for (const name of segments) {
    if (!Object.hasOwn(data, name)) throw Error('undefined data: ' + name);
    const {offset, bytes} = data[name];
    if (!(bytes instanceof Uint8Array) || uint(offset) + bytes.length > memory.pages * 65536)
      throw Error('invalid data range');
  }
  return {names: [...names], segments: [...segments], needsMemory};
}

function body({locals, params, code}, indices, data) {
  const bytes = locals ? [1, ...uleb(locals), 0x7f] : [0];
  const controls = [];
  for (const {op, arg} of code) {
    if (op === 'end' && !controls.pop()) throw Error('unmatched end');
    if (op === 'else') {
      if (controls.pop() !== 'if') throw Error('unmatched else');
      controls.push('else');
    }
    if (plain.has(op)) bytes.push(plain.get(op));
    else if (localOps.has(op)) {
      if (uint(arg) >= locals + params) throw Error('bad local');
      bytes.push(localOps.get(op), ...uleb(arg));
    } else if (op === 'const') {
      if (!Number.isInteger(arg) || arg < -2147483648 || arg > 0xffffffff) throw RangeError('bad word');
      bytes.push(...constant(arg));
    } else if (op === 'addr') bytes.push(...constant(data[arg].offset));
    else if (op === 'call') bytes.push(0x10, ...uleb(indices.get(arg)));
    else if (blocks.has(op)) {
      controls.push(op);
      bytes.push(blocks.get(op), 0x40);
    } else if (op === 'br' || op === 'br_if') {
      if (uint(arg) >= controls.length) throw Error('bad branch');
      bytes.push(op === 'br' ? 0x0c : 0x0d, ...uleb(arg));
    } else if (memoryOps.has(op)) bytes.push(...memoryOps.get(op), ...uleb(arg));
    else if (op === 'i32x4.add') bytes.push(0xfd, ...uleb(174));
    else throw Error('unknown instruction: ' + op);
  }
  if (controls.length) throw Error('unterminated block');
  bytes.push(0x0b);
  return [...uleb(bytes.length), ...bytes];
}

export function emit(program) {
  const {functions, exports, data, memory} = program;
  const {names, segments, needsMemory} = live(program);
  const indices = new Map(names.map((name, i) => [name, i]));
  const signatures = new Map();
  const types = [];
  const funcs = names.map(name => {
    const {params, result} = functions[name];
    const key = params * 2 + Number(result);
    if (!signatures.has(key)) {
      signatures.set(key, types.length);
      types.push([0x60, ...vec(Array(params).fill(0x7f)), ...(result ? [1, 0x7f] : [0])]);
    }
    return uleb(signatures.get(key));
  });
  const roots = exports.map(name => [...str(name), 0, ...uleb(indices.get(name))]);
  if (memory?.export) roots.push([...str(memory.export), 2, 0]);
  const sections = [[0, 97, 115, 109, 1, 0, 0, 0]];
  if (names.length) sections.push(section(1, vec(types)), section(3, vec(funcs)));
  if (needsMemory) sections.push(section(5, [1, 0, ...uleb(memory.pages)]));
  if (roots.length) sections.push(section(7, vec(roots)));
  if (names.length) sections.push(section(10, vec(names.map(name => body(functions[name], indices, data)))));
  if (segments.length) sections.push(section(11, vec(segments.map(name => {
    const {offset, bytes} = data[name];
    return [0, ...constant(offset), 0x0b, ...uleb(bytes.length), ...bytes];
  }))));
  return Uint8Array.from(sections.flat());
}
