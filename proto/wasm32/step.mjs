// Executable small-step rules on the emitter's well-typed instruction subset.
// State = (linear memory, frame*, final result). Each frame owns a pc,
// zero-extended locals, operand stack and stack of void control labels.
// Words use JS signed i32 bit patterns; only addresses/comparisons use u32.
import {live} from './emit.mjs';

const binary = new Map(Object.entries({
  add: (a,b) => a+b, sub: (a,b) => a-b, mul: Math.imul,
  xor: (a,b) => a^b, and: (a,b) => a&b, or: (a,b) => a|b,
  shl: (a,b) => a<<b, shr_u: (a,b) => a>>>b, rotr: (a,b) => (a>>>b) | (a<<(-b)),
  eq: (a,b) => a===b, ne: (a,b) => a!==b,
  lt_s: (a,b) => a<b, gt_s: (a,b) => a>b, le_s: (a,b) => a<=b, ge_s: (a,b) => a>=b,
  lt_u: (a,b) => (a>>>0)<(b>>>0), gt_u: (a,b) => (a>>>0)>(b>>>0),
  le_u: (a,b) => (a>>>0)<=(b>>>0), ge_u: (a,b) => (a>>>0)>=(b>>>0),
}));

// Resolve lexical delimiters once. Branches target the loop header or
// block continuation, never the middle of an operand-producing instruction.
function delimiters(code) {
  const jumps = new Map(), open = [];
  code.forEach(({op}, pc) => {
    if (['if', 'block', 'loop'].includes(op)) {
      const label = {op, start: pc};
      jumps.set(pc, label);
      open.push(label);
    } else if (op === 'else') open.at(-1).alternative = pc + 1;
    else if (op === 'end') open.pop().end = pc;
  });
  return jumps;
}

export class Machine {
  constructor(program) {
    const {names, segments, needsMemory} = live(program);
    this.memory = new Uint8Array(needsMemory ? program.memory.pages * 65536 : 0);
    this.view = new DataView(this.memory.buffer);
    this.defs = new Map();
    this.data = program.data;
    for (const key of segments) this.memory.set(program.data[key].bytes, program.data[key].offset);
    for (const name of names) {
      const def = program.functions[name];
      this.defs.set(name, {...def, labels: delimiters(def.code)});
    }
    this.frames = [];
  }

  enter(name, args) {
    const def = this.defs.get(name);
    if (def.params !== args.length) throw Error('arity');
    const locals = new Int32Array(def.params + def.locals);
    locals.set(args);
    this.frames.push({def, locals, pc: 0, stack: [], control: []});
  }

  run(name, args, fuel = 1_000_000) {
    this.enter(name, args);
    while (this.frames.length) {
      if (--fuel < 0) throw Error('step budget exhausted');
      this.step();
    }
    return this.result;
  }

  step() {
    const frame = this.frames.at(-1);
    const {def, locals, stack: s, control, pc} = frame;
    const {op, arg} = def.code[pc] ?? {op: 'return'};
    frame.pc++;
    if (binary.has(op)) {
      const rhs = s.pop(), lhs = s.pop();
      s.push(binary.get(op)(lhs, rhs) | 0);
      return;
    }
    switch (op) {
      case 'const': s.push(arg | 0); break;
      case 'addr': s.push(this.data[arg].offset | 0); break;
      case 'get': s.push(locals[arg]); break;
      case 'set': locals[arg] = s.pop(); break;
      case 'tee': locals[arg] = s.at(-1); break;
      case 'eqz': s.push(+(s.pop() === 0)); break;
      case 'drop': s.pop(); break;
      case 'call': {
        const n = this.defs.get(arg).params;
        this.enter(arg, s.splice(s.length - n, n));
        break;
      }
      case 'return': {
        this.frames.pop();
        const value = def.result ? s.pop() : undefined;
        if (!this.frames.length) this.result = value;
        else if (def.result) this.frames.at(-1).stack.push(value);
        break;
      }
      case 'block': case 'loop': case 'if': {
        const label = def.labels.get(pc);
        if (op === 'if' && !s.pop()) frame.pc = label.alternative ?? label.end;
        control.push({...label, height: s.length});
        break;
      }
      case 'else': frame.pc = control.at(-1).end; break;
      case 'end': control.pop(); break;
      case 'br_if': case 'br': {
        if (op === 'br_if' && !s.pop()) break;
        const label = control.at(-1 - arg);
        s.length = label.height;
        control.length -= arg + 1;
        frame.pc = label.op === 'loop' ? label.start : label.end + 1;
        break;
      }
      case 'i32x4.add': {
        const rhs = s.pop();
        s.push(s.pop().map((x, i) => (x + rhs[i]) | 0));
        break;
      }
      case 'unreachable': throw RangeError('unreachable');
      default: this.access(op, arg, s);
    }
  }

  access(op, offset, s) {
    const value = op.includes('store') ? s.pop() : null;
    const addr = (s.pop() >>> 0) + offset; // no wrap on effective address
    const bytes = op.startsWith('v128') ? 16 : op.endsWith('8') ? 1 : 4;
    if (addr + bytes > this.memory.length) throw RangeError('out of bounds');
    switch (op) {
      case 'load': s.push(this.view.getInt32(addr, true)); break;
      case 'load8': s.push(this.memory[addr]); break;
      case 'store': this.view.setInt32(addr, value, true); break;
      case 'store8': this.memory[addr] = value; break;
      case 'v128.load': s.push([0,4,8,12].map(i => this.view.getInt32(addr + i, true))); break;
      case 'v128.store': value.forEach((x, i) => this.view.setInt32(addr + i*4, x, true)); break;
      default: throw Error('no rule for ' + op);
    }
  }
}
