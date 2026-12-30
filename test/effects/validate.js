const fs = require('fs');
const assert = require('assert').strict;
const load = name => fs.readFileSync(process.argv[2] + '/' + name + '.wasm32');
function instantiate(bytes) {
    assert(WebAssembly.validate(bytes));
    const module = new WebAssembly.Module(bytes);
    assert.deepEqual(WebAssembly.Module.imports(module), []);
    const e = new WebAssembly.Instance(module).exports;
    assert.deepEqual(Object.keys(e), ['memory', 'run']);
    assert.equal(e.memory.buffer.byteLength, 131072);
    return e;
}
const programs = ['stateless', 'console', 'portable', 'transport'].map(n => instantiate(load(n)));
let seed = 73;
const random = n => ((seed = (seed * 1664525 + 1013904223) >>> 0) % n);
const cases = ['', 'x', 'xx', 'xxx', 'xxxx', 'A\rB\nX', '12345', '12x45', '1234x'];
for (let i = 0; i < 256; i++) {
    cases.push(String.fromCharCode(...Array.from({length: random(6)}, () => random(4) ? 48 + random(10) : random(256))));
}
for (const s of cases) {
    const input = [...Buffer.from(s, 'latin1')], n = input.length;
    const out = input.map(x => x === 13 ? 10 : x);
    const prefix = s.match(/^[0-9]*/)[0];
    const result = prefix.length === n ? Number(s) + 1 : 0xffffffff;
    const expected = [[11 + n, 0, 0, 0], [n, n, out.reduce((a,b) => a+b, 0), out[n-1] || 0],
        [result, prefix.length, result, 1], [[44,51,50,40,24,24][n], 0, 0, 0]];
    programs.forEach(({run, memory}, j) => {
        new Uint8Array(memory.buffer).set(input, 32768);
        const actual = [run(32768, n, 65536) >>> 0, ...new Uint32Array(memory.buffer, 65536, 3)];
        assert.deepEqual(actual, expected[j]);
    });
}
const bytes = load('portable');
const offset = bytes.indexOf(Buffer.from([65,127,65,1,15]));
assert(offset >= 0);
bytes[offset+3] = 2;
const invalid = instantiate(bytes);
assert.throws(() => invalid.run(32768,1,65536), WebAssembly.RuntimeError);
assert.throws(() => programs[2].run(32768,98305,65536), WebAssembly.RuntimeError);
assert.throws(() => programs[2].run(32768,1,131064), WebAssembly.RuntimeError);

// The same two operations take different paths through the diamond. The
// second send forwards a changed value or unwinds just the inner handler.
let runs = programs.length * cases.length, traps = 3;
const circuit = instantiate(load('circuit'));
const shifted = instantiate(load('shifted'));
const linear = instantiate(load('linear'));
function unchangedOnTrap({run, memory}, ...args) {
    const data = new Uint8Array(memory.buffer);
    const before = data.slice();
    assert.throws(() => run(...args), WebAssembly.RuntimeError);
    assert.deepEqual(data, before);
    ++traps;
}

const input = new Uint8Array(circuit.memory.buffer);
const tape = new Uint32Array(circuit.memory.buffer, 65536, 3);
input.fill(0xa5);
for (let pair = 0; pair < 65536; ++pair) {
    const x = pair >>> 8, y = pair & 255;
    input[32768] = x;
    input[32769] = y;
    const first = x ^ 13, stop = y === 255, sent = y ^ 7;
    const sum = stop ? first : first ^ sent;
    const second = stop ? 129 : sum ^ 16;
    assert.equal(circuit.run(32768, 2, 65536), first ^ second);
    assert.equal(tape[0], sum);
    assert.equal(tape[1], stop ? 1 : 2);
    assert.equal(tape[2], stop ? x : sent);
    assert.equal(input[65535], 0xa5);
    assert.equal(input[65548], 0xa5);
    ++runs;
}
assert.equal(circuit.run(input.length, 0, 65536), 23);
assert.deepEqual([...tape], [10, 2, 7]);
input.set([5, 255], input.length - 2);
assert.equal(circuit.run(input.length - 2, 2, 65536), 137);
assert.deepEqual([...tape], [8, 1, 5]);
input.set([255, 255], 32768);
assert.equal(circuit.run(32768, 2, input.length - 12), 115);
assert.deepEqual([...new Uint32Array(input.buffer, input.length - 12)], [242, 1, 255]);
runs += 3;
for (const args of [[131071, 2, 65536], [131073, 0, 65536], [-1, 0, 65536],
                    [32768, -1, 65536], [32768, 2, 131061], [32768, 2, -1]]) {
    unchangedOnTrap(circuit, ...args);
}
// Indexed access must respect the logical slice even inside valid memory.
new Uint8Array(shifted.memory.buffer).set([0, 5, 255], 32768);
assert.equal(shifted.run(32768, 3, 65536), 137);
++runs;
for (const n of [1, 2]) unchangedOnTrap(shifted, 32768, n, 65536);

// A zero or denied byte escapes the inner handler; 255 escapes the
// enclosing policy and skips the final, unmasked Meter.bump entirely.
const mux = instantiate(load('multiplex'));
const data = new Uint8Array(mux.memory.buffer);
function checkMux(start, n, dest) {
    const x = n ? data[start] : 0, y = n > 1 ? data[start + 1] : 0;
    const state = new Uint32Array(data.buffer, dest, 3);
    const first = x ^ 17;
    const stop = y === 255, forwarded = !stop && (y & 1) === 1;
    const guarded = forwarded ? first ^ (y - 1) : y ? 13 : 11;
    const last = stop ? x : y;
    const sum = stop ? first : forwarded ? first ^ 1 : first ^ y;
    const result = stop ? 299 : 200 + first + 2 * (guarded + 7) + 3 * sum;
    const before = data[dest - 1], after = data[dest + 12];
    assert.equal(mux.run(start, n, dest), result & 255);
    assert.deepEqual([...state], [sum, stop ? 1 : forwarded ? 3 : 2, last]);
    assert.equal(data[dest - 1], before);
    assert.equal(data[dest + 12], after);
    if (n) assert.equal(data[start], x);
    if (n > 1) assert.equal(data[start + 1], y);
    ++runs;
}
data.fill(0xa5);
for (let i = 0; i < 65536; i++) {
    data[32768] = i >> 8;
    data[32769] = i & 255;
    checkMux(32768, 2, 65536);
}
for (const args of [[131071, 2, 65536], [131073, 0, 65536], [-1, 0, 65536],
                    [32768, -1, 65536], [32768, 2, 131061], [32768, 2, -1]]) {
    unchangedOnTrap(mux, ...args);
}
for (let n = 0; n <= 3; n++) {
    data.set([234, 79, 255].slice(0, n), data.length - n);
    checkMux(data.length - n, n, 65536);
    checkMux(32768, n, data.length - 12);
}

// The tape stores the complete sequence of returns and handler entries,
// one hexadecimal digit per event. An escape skips all intervening returns.
const handoff = instantiate(load('handoff'));
const mail = new Uint8Array(handoff.memory.buffer);
const mailExit = Symbol('mail'), traceExit = Symbol('trace');
function delivery(x, y) {
    const events = [];
    function route(key) {
        events.push(8);
        if (key === 2) throw mailExit;
        if (key === 6) {
            events.push(11);
            throw traceExit;
        }
        events.push(9);
        return key ^ 90;
    }
    function relay() {
        events.push(2);
        if (!y) return 10;
        events.push(5);
        if (y === 1) return null;
        if (y % 2) return 11;
        const reply = route(y);
        events.push(3);
        if (y === 4) return 12;
        events.push(1);
        return reply ^ 128;
    }
    let result;
    try {
        const first = route(x);
        events.push(1);
        const reply = relay();
        if (reply !== null) events.push(4);
        events.push(6, 7, 10);
        result = first ^ (reply === null ? 20 : reply ^ 16) ^ 32 ^ 64;
    } catch (exit) {
        if (exit === mailExit) {
            events.push(10);
            result = 30 ^ 64;
        } else if (exit === traceExit) result = 93;
        else throw exit;
    }
    return {result, events};
}
function checkHandoff(src, n, dst) {
    const input = mail.slice(src, src + n);
    const {result, events} = delivery(input[0] || 0, input[1] || 0);
    const before = mail[dst - 1], after = mail[dst + 12];
    assert.equal(handoff.run(src, n, dst), result);
    const [count, hi, lo] = new Uint32Array(mail.buffer, dst, 3);
    assert.equal(count, events.length);
    assert.equal(hi * 2 ** 32 + lo, events.reduce((v, digit) => v * 16 + digit, 0));
    assert.deepEqual(mail.subarray(src, src + n), input);
    assert.equal(mail[dst - 1], before);
    assert.equal(mail[dst + 12], after);
    ++runs;
}
mail.fill(0x5a);
for (let i = 0; i < 65536; i++) {
    mail[32768] = i & 255;
    mail[32769] = i >>> 8;
    checkHandoff(32768, 2, 65536);
}
for (const args of [[131071, 2, 65536], [131073, 0, 65536], [-1, 1, 65536],
                    [32768, -1, 65536], [32768, 2, 131061], [32768, 2, -1]]) {
    unchangedOnTrap(handoff, ...args);
    for (let n = 0; n <= 3; n++) {
        mail.set([255, 6, 2].slice(0, n), mail.length - n);
        checkHandoff(mail.length - n, n, 65536);
        checkHandoff(32768, n, mail.length - 12);
    }
}

// A mark commits before the outer escape. A gate escape skips the
// remaining marks, whereas a tint escape only substitutes its own value.
const prism = instantiate(load('prism'));
const ink = new Uint8Array(prism.memory.buffer);
function checkPrism(start, n, dst) {
    const input = ink.slice(start, start + n);
    const [x = 0, y = 0] = input;
    const state = new Uint32Array(ink.buffer, dst, 3);
    state.fill(0xdeadbeef);
    const left = ink[dst - 1], right = ink[dst + 12];
    let sum = (19 + x) & 255, visits = 1, last = x;
    let value = 173;
    if (x !== 127) {
        let total = sum ^ 7;
        let stopped = false;
        for (const [v, weight] of [[y, 3], [x ^ y, 5]]) {
            if (v === 170) {
                stopped = true;
                value = 91 ^ 7;
                break;
            }
            let tint = v === 255 ? 47 : 31;
            if (v >= 128 && v !== 255) {
                last = v ^ 85;
                sum = (sum + last) & 255;
                ++visits;
                tint = sum;
            }
            total ^= weight * (tint ^ 3);
        }
        if (!stopped) {
            last = y;
            sum = (sum + y) & 255;
            ++visits;
            if (y !== 127) value = (total ^ sum) & 255;
        }
    }
    assert.equal(prism.run(start, n, dst), value);
    assert.deepEqual([...state], [sum, visits, last]);
    assert.equal(ink[dst - 1], left);
    assert.equal(ink[dst + 12], right);
    assert.deepEqual(ink.subarray(start, start + n), input);
    ++runs;
}
ink.fill(0x6d);
for (let pair = 0; pair < 65536; ++pair) {
    const start = 32768 + (pair & 7);
    ink[start] = pair >> 8;
    ink[start + 1] = pair;
    checkPrism(start, 2, 65536 + (pair & 28));
}
for (let n = 0; n <= 3; ++n) {
    ink.set([127, 170, 255].slice(0, n), ink.length - n);
    checkPrism(ink.length - n, n, 65536);
    checkPrism(32768, n, ink.length - 12);
}
for (const args of [[131071, 2, 65536], [131073, 0, 65536], [-1, 0, 65536],
                    [32768, -1, 65536], [32768, 2, 131061], [32768, 2, -1]]) {
    unchangedOnTrap(prism, ...args);
    // On the same instance, require recovery on both a forwarding path
    // and a gate escape with an unused third input byte.
    ink.set([0, 128], 32768);
    checkPrism(32768, 2, ink.length - 12);
    ink.set([1, 170, 253], ink.length - 3);
    checkPrism(ink.length - 3, 3, 65536);
}

const yard = instantiate(load('switchyard'));
const rails = new Uint8Array(yard.memory.buffer);
function switching(x = 0, y = 0, z = 0) {
    const state = [13, 0, 0];
    const abort = Symbol(), bypass = Symbol();
    function store(v) {
        state[0] = (5 * state[0] + v) & 255;
        ++state[1];
        state[2] = v;
        if (v === 125) throw abort;
        return state[0];
    }
    function apply(v) {
        if (!v) return 21;
        if (v === 128) throw bypass;
        if (!(v & 1)) return 34 ^ 91;
        const forwarded = store(v ^ 128);
        return v === 255 ? 43 : forwarded ^ 3 ^ 91;
    }
    let value;
    try {
        const first = store(x) ^ 91;
        const middle = 3 * apply(y) ^ 5 * apply(z);
        value = (first ^ middle ^ store(x ^ z) ^ 91 ^ 15) & 255;
    } catch (escape) {
        assert(escape === abort || escape === bypass);
        value = escape === abort ? 183 : 99 ^ 15;
    }
    return [value, ...state];
}
function checkSwitch(src, bytes, dst) {
    rails.set(bytes, src);
    const state = new Uint32Array(rails.buffer, dst, 3);
    state.fill(0xdecafbad);
    const guard = [rails[dst - 1], rails[dst + 12]];
    const result = yard.run(src, bytes.length, dst);
    assert.deepEqual([result, ...state], switching(...bytes));
    assert.deepEqual([rails[dst - 1], rails[dst + 12]], guard);
    assert.deepEqual([...rails.subarray(src, src + bytes.length)], bytes);
    ++runs;
}
rails.fill(0xa5);
for (let pair = 0; pair < 65536; ++pair) {
    const x = pair >>> 8, y = pair & 255;
    checkSwitch(32768 + (x & 15), [x, y], 65536 + (y & 28));
    checkSwitch(65533, [x, y, x ^ y], 65536);
}
for (const args of [[131071, 2, 65536], [-1, 0, 65536], [32768, -1, 65536],
                    [32768, 3, 131061], [32768, 0, -1], [131073, 0, 65536]]) {
    unchangedOnTrap(yard, ...args);
    checkSwitch(rails.length - 3, [12, 253, 128], 65536);
    checkSwitch(32768, [255, 128, 253], rails.length - 12);
    checkSwitch(rails.length, [], 65536);
    checkSwitch(65548, [125], 65536);
}

// Two handlers translate a debit before forwarding it. Local escapes
// keep previous writes. A policy veto or a failed store cancels the batch.
const journal = instantiate(load('journal'));
const ledger = new Uint8Array(journal.memory.buffer);
function settle(x = 0, y = 0, z = 0) {
    const opening = x ^ y ^ z ^ 37, state = [opening, 0, 0];
    const cancel = code => [code & 255, opening, 0, 0];
    const replies = [];
    for (const n of [x, y ^ z, z]) {
        if (n === 127) return cancel(300);
        if (n % 4 === 1) {
            replies.push(11);
        } else if (!n) {
            return [14 ^ 23 ^ 29, ...state];
        } else if (n === 255) {
            replies.push(42 ^ 131);
        } else {
            if (n === 2) return [47 ^ 29, ...state];
            if (n === 4) return cancel(301);
            state[2] = n ^ 96;
            state[0] = (state[0] + 3 * state[2]) & 255;
            ++state[1];
            if (n === 3) return [49 ^ 29, ...state];
            replies.push(state[0] ^ 51 ^ 13 ^ 131);
        }
    }
    const [a, b, c] = replies;
    return [(a ^ (b * 5) ^ (c * 17) ^ 23 ^ 29) & 255, ...state];
}
function post(src, bytes, dst) {
    ledger.set(bytes, src);
    const state = new Uint32Array(ledger.buffer, dst, 3);
    state.fill(0x5ac0ffee);
    const guard = [ledger[dst - 1], ledger[dst + 12]];
    const result = journal.run(src, bytes.length, dst);
    assert.deepEqual([result, ...state], settle(...bytes));
    assert.deepEqual([ledger[dst - 1], ledger[dst + 12]], guard);
    assert.deepEqual([...ledger.subarray(src, src + bytes.length)], bytes);
    ++runs;
}
ledger.fill(0x39);
const posted = runs;
for (let i = 0; i < 65536; ++i) {
    const x = i >>> 8, y = i & 255;
    post(32768 + (x & 7), [x, y], 65536 + (y & 28));
    post(65533, [x, y, x ^ y], 65536);
    post(65548, [x, y, (x + y + 1) & 255], 65536);
}
assert.equal(runs - posted, 3 * 65536);
// Replay the same three-byte schedules as the native and ARM64 probes.
const amounts = [0, 1, 2, 3, 4, 5, 6, 126, 127, 128, 254, 255];
for (const [j, value] of amounts.entries()) {
    for (let x = 0; x < 256; ++x) {
        const z = (x + j * 37) & 255;
        post(ledger.length - 3, [x, value ^ z, z], 65536);
    }
}
assert.equal(runs - posted, 3 * 65536 + 3072);
for (const args of [[131072, 1, 65536], [131073, 0, 65536], [-1, 1, 65536],
                    [32768, -1, 65536], [32768, 3, -12], [32768, 0, 131061]]) {
    unchangedOnTrap(journal, ...args);
    post(ledger.length, [], 65536);
    post(ledger.length - 1, [255], 65536);
    post(32768, [7, 123, 4], ledger.length - 12);
    post(32768, [6, 10, 4], 65536);
    post(32768, [8, 9, 3], 65536);
}

// The first and last sends have the caller's full rights. The middle
// three project its permissions to their intersection, then restore them.
const grants = instantiate(load('grants'));
const mailbox = new Uint8Array(grants.memory.buffer);
function dispatch(g = 0, x = 0, y = 0) {
    const opening = g ^ 61, initial = g & 7;
    let sum = opening, count = 0, last = 0;
    const rollback = Symbol();
    function send(mask, n) {
        const required = n % 8;
        if ((required | mask) !== mask) return 13;
        if (n === 248 && mask !== 7) throw rollback;
        last = mask * 256 + n;
        ++count;
        sum = (3 * sum + n + mask) % 256;
        return sum;
    }
    function scopedPair() {
        if (x === 255) return 41;
        const sent = x && send(initial & 1, x);
        if (x === 253) return 43;
        const left = x === 0 ? 37 : x === 249 ? 39 : sent ^ 16 ^ 32 ^ 73;
        if (y === 255) return 41;
        const right = send(initial & 5, y) ^ 32 ^ 73;
        if (y === 253) return 43;
        return (left + 7 * right) % 256;
    }
    try {
        const a = send(initial, y) ^ 73;
        const b = scopedPair() ^ 11;
        const receipt = y && send(initial & 3, y);
        const c = y === 0 ? 37 : y === 249 ? 39 : receipt ^ 16 ^ 73;
        const d = send(initial, x) ^ 73;
        return [(a ^ (3 * b) ^ (5 * c) ^ (9 * d)) & 255, sum, count, last];
    } catch (e) {
        if (e !== rollback) throw e;
        return [65, opening, 0, 0];
    }
}
function checkGrant(src, packet, dst) {
    mailbox.set(packet, src);
    const output = new Uint32Array(mailbox.buffer, dst, 3);
    output.fill(0xcafed00d);
    const left = mailbox[dst - 1], right = mailbox[dst + 12];
    const result = grants.run(src, packet.length, dst);
    assert.deepEqual([result, ...output], dispatch(...packet));
    assert.equal(mailbox[dst - 1], left);
    assert.equal(mailbox[dst + 12], right);
    assert.deepEqual([...mailbox.subarray(src, src + packet.length)], packet);
    ++runs;
}
mailbox.fill(0x7e);
const dispatched = runs;
for (let i = 0; i < 65536; ++i) {
    const x = i >>> 8, y = i & 255;
    checkGrant(65533, [7, x, y], 65536);
    checkGrant(65548, [x, y, 248], 65536);
    checkGrant(32768 + (x & 15), [x, y, x ^ y], 65536 + (y & 60));
}
for (let j = 0; j < 16; ++j) {
    for (let b = 0; b < 256; ++b) {
        const peer = (b + 31 * j + 1) & 255;
        const pair = j < 8 ? [b, peer] : [peer, b];
        checkGrant(mailbox.length - 3, [j * 17, ...pair], 65536);
    }
}
for (let b = 0; b < 256; ++b) {
    checkGrant(65534, [b, (b + 241) & 255], 65536);
    checkGrant(65548, [b], 65536);
}
assert.equal(runs - dispatched, 3 * 65536 + 4096 + 512);
for (const args of [[131072, 1, 65536], [131073, 0, 65536], [-1, 0, 65536],
                    [32768, -1, 65536], [32768, 3, -12], [32768, 0, 131061]]) {
    unchangedOnTrap(grants, ...args);
    checkGrant(mailbox.length, [], 65536);
    checkGrant(65533, [7, 253, 248], 65536);
    checkGrant(65533, [7, 248, 1], 65536);
    checkGrant(65533, [7, 249, 253], mailbox.length - 12);
    checkGrant(65533, [2, 255, 0], 65536);
}

// A ticket books the low nibble, then cancels the high nibble. The
// guest inherits the venue's booking cap but cannot issue refunds.
// Venue escapes retain sales. Only a root failure restores all counters.
const seats = instantiate(load('seats'));
const arena = new Uint8Array(seats.memory.buffer);
function sales(g = 0, a = 0, b = 0, c = 0) {
    const opening = g >>> 4, limit = g & 15;
    let active = opening, sold = 0, refunds = 0;
    const bookedFault = Symbol(), cancelFault = Symbol();
    function book(cap, item) {
        const quantity = item & 15;
        if (quantity > cap) return 201;
        active += quantity;
        sold += quantity;
        if (item === 242) throw bookedFault;
        return active;
    }
    function cancel(n) {
        if (n === 13) throw cancelFault;
        if (n > active) return 202;
        active -= n;
        refunds += n;
        return active;
    }
    function ticket(item) {
        return (5 * book(limit, item) + cancel(item >>> 4)) & 255;
    }
    function venue() {
        let guest = 17;
        if (b === 255) return 23;
        if (b) {
            const receipt = book(Math.min(limit, 3), b);
            if (b === 246) return 27;
            guest = b === 241 ? 19 : b >>> 4 === 1 ? 21 : (5 * (receipt ^ 96) + 29) & 255;
        }
        if (c === 255) return 23;
        const receipt = book(Math.min(limit, 7), c);
        if (c === 246) return 27;
        if (c >= 128) return 31;
        const returned = cancel(c >= 16 ? 1 : 0);
        return guest ^ ((5 * (receipt ^ 64) + (returned ^ 16)) & 255);
    }
    try {
        const code = ticket(a) ^ (7 * (venue() ^ 11)) ^ (13 * ticket(a ^ b ^ c));
        return [code & 255, active, sold, refunds];
    } catch (fault) {
        if (fault !== bookedFault && fault !== cancelFault) throw fault;
        return [fault === bookedFault ? 65 : 66, opening, 0, 0];
    }
}
function checkSeats(src, packet, dst) {
    arena.set(packet, src);
    const output = new Uint32Array(arena.buffer, dst, 3);
    output.fill(0xfefefefe);
    const left = arena[dst - 1], right = arena[dst + 12];
    const result = seats.run(src, packet.length, dst);
    assert.deepEqual([result, ...output], sales(...packet));
    assert.equal(arena[dst - 1], left);
    assert.equal(arena[dst + 12], right);
    assert.deepEqual([...arena.subarray(src, src + packet.length)], packet);
    ++runs;
}
arena.fill(0x5a);
const salesStart = runs;
const pivots = [0, 17, 241, 242, 246, 255, 242, 241, 0, 255, 1, 241, 242, 17, 246, 255];
for (let x = 0; x < 256; ++x) {
    const peer = (29 * x + 11) & 255;
    for (const [j, pivot] of pivots.entries()) {
        const row = j < 8 ? [x, pivot, peer] : [peer, x, pivot];
        checkSeats(65532, [17 * j, ...row], 65536);
    }
    for (let length = 1; length <= 3; ++length) {
        checkSeats(arena.length - length, [x, peer, x ^ 129].slice(0, length), 65536);
    }
    for (let y = 0; y < 256; ++y) {
        checkSeats(65548, [255, 1, x, y], 65536);
        checkSeats(65532, [x, y, 241, 246], 65536);
        checkSeats(16384 + (y & 15), [x, 7, y, 242], 65536 + (x & 60));
        checkSeats(32768, [y, 0, x, x ^ 208], arena.length - 12);
    }
}
checkSeats(arena.length, [], 65536);
assert.equal(runs - salesStart, 4 * 65536 + 4865);
for (const args of [[131069, 4, 65536], [131073, 0, 65536], [-1, 4, 65536],
                    [32768, -1, 65536], [32768, 0, -12], [32768, 4, 131061]]) {
    unchangedOnTrap(seats, ...args);
    checkSeats(65532, [255, 7, 241, 242], 65536);
    checkSeats(65532, [255, 7, 241, 246], 65536);
    checkSeats(65532, [255, 7, 208, 7], 65536);
    checkSeats(65532, [255, 7, 0, 33], 65536);
}
assert.equal(runs - salesStart, 267033);

// The same stamp is specialized for four different Press stacks. A
// post-forward escape keeps the seek or print, but an uncaught fault
// must restore all three fields, even on the last stamp of a job.
const spooler = instantiate(load('spooler'));
const paper = new Uint8Array(spooler.memory.buffer);
function printJob(seed = 0, t = 0, x = 0, y = 0, z = 0) {
    let ink = seed, dial = seed % 8, hits = 0;
    const seekFault = Symbol(), putFault = Symbol();
    const press = {
        seek(delta) {
            const old = dial;
            dial = (dial + delta) % 8;
            if (delta === 15) throw seekFault;
            return old;
        },
        put(glyph) {
            ink ^= glyph ^ (23 * dial + 1);
            dial = (dial + 1) % 8;
            ++hits;
            if (glyph === 220) throw putFault;
            return ink;
        }
    };
    function stamp(value) {
        return (13 * press.seek(value >>> 4) + press.put(value)) & 255;
    }
    function strip() {
        let pair;
        const delta = (x >>> 4) ^ 3;
        if (delta === 6) {
            press.seek(7);
            pair = 45;
        } else if (x === 137) {
            press.seek((delta + 1) % 16);
            pair = 47;
        } else {
            let overlay = 41;
            if (x >= 16) {
                const old = press.seek((delta + 1) % 16);
                const result = press.put(x ^ 3);
                if (x === 152) return 49;
                overlay = x === 67 ? 43 : (13 * (old + 56) + (result ^ 112)) & 255;
            }
            const old = press.seek(((y >>> 4) + 1) % 16);
            if ((y >>> 4) === 6) pair = 45;
            else if (y === 136) pair = 47;
            else {
                const result = press.put(y ^ 2);
                if (y === 153) return 49;
                pair = 3 * overlay + 13 * (old + 48) + (result ^ 96);
            }
        }
        const old = press.seek(z >>> 4);
        const result = press.put(z ^ 2);
        return z === 153 ? 49 : ((5 * pair) ^ (13 * (old + 32) + (result ^ 64))) & 255;
    }
    try {
        const code = stamp(t) ^ (7 * strip()) ^ (11 * stamp(t ^ x ^ y ^ z));
        return [code & 255, ink, dial, hits];
    } catch (err) {
        if (err !== seekFault && err !== putFault) throw err;
        return [err === seekFault ? 65 : 66, seed, seed % 8, 0];
    }
}
function checkPrint(src, bytes, dst) {
    paper.set(bytes, src);
    const output = new Uint32Array(paper.buffer, dst, 3);
    output.fill(0xaaaaaaaa);
    const left = paper[dst - 1], right = paper[dst + 12];
    const status = spooler.run(src, bytes.length, dst);
    assert.deepEqual([status, ...output], printJob(...bytes));
    assert.equal(paper[dst - 1], left);
    assert.equal(paper[dst + 12], right);
    assert.deepEqual([...paper.subarray(src, src + bytes.length)], bytes);
    ++runs;
}
paper.fill(0x39);
const printStart = runs;
const anchors = [0, 96, 136, 153, 222, 224, 239, 240, 255, 1,
                 0, 67, 80, 137, 152, 208, 223, 240, 255, 31];
for (let x = 0; x < 256; ++x) {
    const peer = (47 * x + 7) & 255;
    for (const [j, fixed] of anchors.entries()) {
        const pair = j < 10 ? [x, fixed] : [fixed, x];
        checkPrint(65531, [13 * j, peer ^ 61, ...pair, peer], 65536);
    }
    for (let n = 1; n <= 4; ++n) {
        checkPrint(paper.length - n, [x, peer, x ^ 67, peer ^ 153].slice(0, n), 65536);
    }
    for (let y = 0; y < 256; ++y) {
        checkPrint(65548, [255, 7, x, y, 153], 65536);
        checkPrint(65531, [x, 33, 67, y, y ^ 12], 65536);
        checkPrint(32768, [y, x, 137, 153, 222], paper.length - 12);
        checkPrint(40960 + (x % 8), [19, y, x, 136, x ^ y ^ 84], 65536 + (y & 60));
        checkPrint(paper.length - 5, [0, 1, 152, x, y], 65536);
    }
}
checkPrint(paper.length, [], 65536);
assert.equal(runs - printStart, 5 * 65536 + 6145);
for (const args of [[131068, 5, 65536], [131073, 0, 65536], [-1, 1, 65536],
                    [65531, -1, 65536], [65531, 5, -12], [65531, 0, 131061]]) {
    unchangedOnTrap(spooler, ...args);
    checkPrint(65531, [7, 19, 223, 136, 222], 65536);
    checkPrint(65531, [7, 19, 67, 96, 240], 65536);
    checkPrint(65531, [7, 19, 152, 222, 240], 65536);
    checkPrint(65531, [7, 19, 67, 136, 153], 65536);
    checkPrint(65531, [7, 19, 33, 44, 55], 65536);
}
assert.equal(runs - printStart, 333855);

// Draws may issue two draws, turn into a move, or stop a whole sheet.
// Only the outer handler restores state. Run the same command encoder
// under each stack and check all three fields, including on rollback.
const plotter = instantiate(load('plotter'));
const canvas = new Uint8Array(plotter.memory.buffer);
const surface = new DataView(canvas.buffer);
const plotExits = new Set();
function bitmap(seed = 0, a = 0, b = 0, c = 0, d = 0) {
    let color = seed, cursor = seed & 15, hits = 0;
    const base = {
        draw(mark) {
            color = (color * 5 + mark + cursor) & 255;
            ++hits;
            if (mark === 31) throw 331;
            return color;
        },
        move(dx) {
            cursor = (cursor + dx) & 15;
            if (dx === 7) throw 332;
            return cursor;
        }
    };
    function local(lo, hi, work) {
        try {
            return work();
        } catch (code) {
            if (!Number.isInteger(code) || code < lo || code > hi) throw code;
            plotExits.add(code);
            return code;
        }
    }
    function sign(t, byte) {
        return t.draw(byte & 31) ^ (3 * t.move(byte >>> 5));
    }
    const rotate = {
        draw(mark) {
            const value = base.draw(mark ^ 8);
            if (mark === 7) throw 25;
            return value;
        },
        move: base.move
    };
    const snap = {
        draw: rotate.draw,
        move(dx) {
            const position = rotate.move(dx ^ 1);
            if (dx === 3) throw 24;
            return position;
        }
    };
    const margin = {
        draw(mark) {
            if (mark === 17) {
                snap.move(2);
                throw 22;
            }
            return snap.draw(mark);
        },
        move(dx) {
            const position = snap.move(dx);
            if (dx === 5) throw 23;
            return position;
        }
    };
    const mirror = {
        draw(mark) {
            if (mark === 0) throw 21;
            return margin.draw(mark) ^ margin.draw(mark ^ 1);
        },
        move: margin.move
    };
    function line() {
        return 3 * local(21, 21, () => sign(mirror, a)) + sign(margin, b);
    }
    function panel() {
        return 5 * local(22, 23, line) + sign(snap, c);
    }
    function sheet() {
        return 7 * local(24, 24, panel) + sign(rotate, d);
    }
    try {
        const value = 11 * sign(base, a ^ b) + 9 * local(25, 25, sheet) + sign(base, c ^ d);
        return [value & 255, color, cursor, hits];
    } catch (fault) {
        if (fault !== 331 && fault !== 332) throw fault;
        plotExits.add(fault);
        return [fault & 255, seed, seed & 15, 0];
    }
}
function checkPlot(src, bytes, dst) {
    canvas.set(bytes, src);
    canvas.fill(0xa5, dst, dst + 12);
    const left = canvas[dst - 1], right = canvas[dst + 12];
    const status = plotter.run(src, bytes.length, dst);
    const fields = [0, 4, 8].map(k => surface.getUint32(dst + k, true));
    assert.deepEqual([status, ...fields], bitmap(...bytes));
    assert.equal(canvas[dst - 1], left);
    assert.equal(canvas[dst + 12], right);
    assert.deepEqual([...canvas.subarray(src, src + bytes.length)], bytes);
    ++runs;
}
canvas.fill(0x67);
const plotStart = runs;
const stops = [0, 6, 7, 16, 17, 22, 23, 96, 160, 192, 224,
               0, 7, 17, 23, 31, 97, 161, 193, 224, 255];
for (let x = 0; x < 256; ++x) {
    const peer = (37 * x + 11) & 255;
    for (const [j, stop] of stops.entries()) {
        const pair = j < 11 ? [stop, x] : [x, stop];
        checkPlot(65548, [11 * j, ...pair, peer, x ^ 165], 65528);
    }
    for (let n = 1; n <= 4; ++n) {
        checkPlot(canvas.length - n, [x, peer, peer ^ 61, x ^ 7].slice(0, n), 65528);
    }
    for (let y = 0; y < 256; ++y) {
        // Sweep every way the 12-byte state can straddle a page, even
        // when an individual word crosses it. Also end exactly at EOF.
        checkPlot(65548, [255, x, y, 1, 2], 65535 - (x % 11));
        checkPlot(65531, [0, 16, x, y, 7], canvas.length - 12);
        checkPlot(65533, [41, 6, 3, x, y], 65540);
        checkPlot(canvas.length - 5, [x, 2, y, 17, 193], 65532);
        checkPlot(32768, [y, x, 22, 161, 1], 65527);
    }
}
checkPlot(canvas.length, [], 65528);
assert.equal(runs - plotStart, 5 * 65536 + 6401);
assert.deepEqual(plotExits, new Set([21, 22, 23, 24, 25, 331, 332]));
for (const args of [[131068, 5, 65528], [131073, 0, 65528], [-1, 1, 65528],
                    [32768, -1, 65528], [32768, 5, -12], [32768, 0, 131061]]) {
    unchangedOnTrap(plotter, ...args);
    checkPlot(65548, [39, 16, 0, 2, 1], 65528);
    checkPlot(65548, [39, 1, 2, 7, 24], 65528);
    checkPlot(65548, [39, 1, 2, 3, 224], 65528);
    checkPlot(65548, [39, 1, 2, 3, 4], 65528);
}
assert.equal(runs - plotStart, 334105);

// A debit can also issue a credit, and a credit can instead issue a
// debit. Each layer catches only its own escapes. The outermost handler
// restores the seed on failure, discarding even earlier successful posts.
const ledgerModule = instantiate(load('ledger'));
const book = new Uint8Array(ledgerModule.memory.buffer);
const record = new DataView(book.buffer);
const ledgerExits = new Set();
function closeout(seed = 0, a = 0, b = 0, c = 0, d = 0, e = 0) {
    let balance = seed, trail = 0, updates = 0;
    const base = {
        debit(cost) {
            balance = (balance - cost) & 255;
            trail = (5 * trail + cost) & 255;
            ++updates;
            if (cost === 15) throw 461;
            return balance;
        },
        credit(amount) {
            balance = (balance + amount) & 255;
            trail ^= 64 ^ amount;
            ++updates;
            if (amount === 15) throw 462;
            return balance;
        }
    };
    const audit = {
        debit: base.debit,
        credit(amount) {
            if (amount === 8) {
                base.debit(2);
                throw 56;
            }
            return base.credit(amount);
        }
    };
    const hold = {
        debit(cost) {
            const paid = audit.debit(cost ^ 2);
            if (cost === 5) throw 55;
            return paid;
        },
        credit: audit.credit
    };
    const tax = {
        debit: hold.debit,
        credit(amount) {
            const available = hold.credit(amount ^ 1);
            if (amount === 2) throw 54;
            return available;
        }
    };
    const rebate = {
        debit(cost) {
            if (cost === 12) {
                tax.credit(3);
                throw 52;
            }
            return tax.debit(cost);
        },
        credit(amount) {
            const value = tax.credit(amount);
            if (amount === 6) throw 53;
            return value;
        }
    };
    const reserve = {
        debit(cost) {
            if (!cost) throw 51;
            return rebate.debit(cost) ^ rebate.credit(4);
        },
        credit: rebate.credit
    };
    function post(book, byte) {
        return book.debit(byte & 15) + 7 * book.credit(byte >>> 4);
    }
    function local(work, ...exits) {
        try {
            return work();
        } catch (code) {
            if (!exits.includes(code)) throw code;
            ledgerExits.add(code);
            return code;
        }
    }
    const ticket = () => 3 * local(() => post(reserve, a), 51) + post(rebate, b);
    const invoice = () => 5 * local(ticket, 52, 53) + post(tax, c);
    const basket = () => 7 * local(invoice, 54) + post(hold, d);
    const batch = () => 11 * local(basket, 55) + post(audit, e);
    try {
        const result = 13 * local(batch, 56) + post(base, a ^ e);
        return [result & 255, balance, trail, updates];
    } catch (code) {
        if (code !== 461 && code !== 462) throw code;
        ledgerExits.add(code);
        return [code & 255, seed, 0, 0];
    }
}
function checkLedger(src, bytes, dst) {
    book.set(bytes, src);
    book.fill(0xb6, dst, dst + 12);
    const left = book[dst - 1], right = book[dst + 12];
    const result = ledgerModule.run(src, bytes.length, dst);
    const fields = [0, 4, 8].map(k => record.getUint32(dst + k, true));
    assert.deepEqual([result, ...fields], closeout(...bytes));
    assert.equal(book[dst - 1], left);
    assert.equal(book[dst + 12], right);
    assert.deepEqual([...book.subarray(src, src + bytes.length)], bytes);
    ++runs;
}
book.fill(0x3c);
const ledgerStart = runs;
const limits = [0, 1, 5, 12, 13, 15, 33, 97, 129, 145, 225, 241, 255,
                0, 5, 12, 13, 15, 32, 96, 128, 144, 224, 240, 255];
for (let x = 0; x < 256; ++x) {
    const peer = (37 * x + 11) & 255;
    for (const [j, stop] of limits.entries()) {
        const pair = j < 13 ? [stop, x] : [x, stop];
        checkLedger(65548, [9 * j, ...pair, peer, x ^ 165, peer ^ 71], 65528);
    }
    for (let n = 1; n < 6; ++n) {
        const bytes = [x, peer, peer ^ 61, x ^ 7, peer ^ 83].slice(0, n);
        checkLedger(book.length - n, bytes, 65528);
    }
    for (let y = 0; y < 256; ++y) {
        // Vary each adjacent pair, then both operands of the final post.
        checkLedger(65548, [x, y, 1, 2, 3, 4], 65535 - (x % 11));
        checkLedger(65530, [255, x, y, 2, 3, 4], book.length - 12);
        checkLedger(65533, [0, 1, x, y, 3, 4], 65539);
        checkLedger(book.length - 6, [37, 1, 2, x, y, 4], 65534);
        checkLedger(32768, [73, 1, 2, 3, x, y], 65527);
        checkLedger(65532, [18, x, 3, 4, 7, y], 65538);
    }
}
checkLedger(book.length, [], 65528);
assert.equal(runs - ledgerStart, 6 * 65536 + 7681);
assert.deepEqual(ledgerExits, new Set([51, 52, 53, 54, 55, 56, 461, 462]));
for (const args of [[131067, 6, 65528], [131073, 0, 65528], [-1, 1, 65528],
                    [32768, -1, 65528], [32768, 6, -12], [32768, 0, 131061],
                    [131072, 0, -1], [65535, 65538, 65520]]) {
    unchangedOnTrap(ledgerModule, ...args);
    checkLedger(65548, [255, 1, 2, 3, 4, 14], 65528);
    checkLedger(65548, [255, 1, 2, 3, 4, 128], 65528);
    checkLedger(65548, [255, 1, 2, 3, 4, 7], 65528);
}
assert.equal(runs - ledgerStart, 400921);

// Each stage adds one stroke *outside* the preceding handler. Escapes
// drop that handler's whole partial score but keep any marks already made.
// Only the two escapes from the base handler roll the ribbon back.
const ribbonModule = instantiate(load('ribbon'));
const spool = new Uint8Array(ribbonModule.memory.buffer);
const ribbonState = new DataView(spool.buffer);
const ribbonExits = new Set();
function printSheet(seed = 0, a = 0, b = 0, c = 0, d = 0, e = 0, f = 0) {
    let pos = seed, marks = 0, trace = 0;
    const base = {
        feed(delta) {
            pos = (pos + delta) & 255;
            trace = (3 * trace + delta + 1) & 255;
            if (delta === 15) throw 455;
            return pos;
        },
        ink(color) {
            marks = (marks ^ (pos + color)) & 255;
            trace = ((5 * trace) ^ color ^ 128) & 255;
            if (color === 15) throw 456;
            return marks;
        }
    };
    const coat = {
        feed: delta => base.feed(delta ^ 1),
        ink(color) {
            if (color === 8) throw 36;
            return base.ink(color);
        }
    };
    const guard = {
        feed(delta) {
            if (delta === 9) {
                coat.ink(5);
                throw 35;
            }
            return coat.feed(delta);
        },
        ink: coat.ink
    };
    const press = {
        feed: guard.feed,
        ink(color) {
            const value = guard.ink(color ^ 2);
            if (color === 3) throw 34;
            return value;
        }
    };
    const reverse = {
        feed(delta) {
            const value = press.feed(delta ^ 4);
            if (delta === 2) throw 33;
            return value;
        },
        ink: press.ink
    };
    const mask = {
        feed: reverse.feed,
        ink(color) {
            if (color === 7) {
                reverse.feed(3);
                throw 32;
            }
            return reverse.ink(color);
        }
    };
    const notch = {
        feed(delta) {
            if (!delta) throw 31;
            return mask.feed(delta);
        },
        ink: color => mask.ink(color) ^ mask.feed(1)
    };
    const stages = [notch, mask, reverse, press, guard, coat, base];
    const bytes = [a, b, c, d, e, f, a ^ c ^ f];
    const weights = [0, 3, 5, 7, 11, 13, 17];
    function score(i) {
        let prior = 0;
        if (i) {
            try {
                prior = score(i - 1);
            } catch (code) {
                if (code !== 30 + i) throw code;
                ribbonExits.add(code);
                prior = code;
            }
        }
        const place = stages[i].feed(bytes[i] & 15);
        const tint = stages[i].ink(bytes[i] >>> 4);
        return (prior * weights[i] + place + 9 * tint) & 255;
    }
    try {
        return [score(6), pos, marks, trace];
    } catch (code) {
        if (code !== 455 && code !== 456) throw code;
        ribbonExits.add(code);
        return [code & 255, seed, 0, 0];
    }
}
function checkRibbon(src, bytes, dst) {
    spool.set(bytes, src);
    spool.fill(0xc3, dst, dst + 12);
    const left = spool[dst - 1], right = spool[dst + 12];
    const result = ribbonModule.run(src, bytes.length, dst);
    const fields = [0, 4, 8].map(k => ribbonState.getUint32(dst + k, true));
    assert.deepEqual([result, ...fields], printSheet(...bytes));
    assert.equal(spool[dst - 1], left);
    assert.equal(spool[dst + 12], right);
    assert.deepEqual([...spool.subarray(src, src + bytes.length)], bytes);
    ++runs;
}
spool.fill(0x5a);
const ribbonStart = runs;
const ribbonStops = [0, 1, 2, 10, 13, 14, 49, 113, 129, 161, 209, 241, 254, 255,
                     0, 1, 2, 9, 10, 13, 48, 112, 128, 160, 208, 240, 254, 255];
for (let x = 0; x < 256; ++x) {
    const peer = (29 * x + 17) & 255;
    for (const [j, fixed] of ribbonStops.entries()) {
        const pair = j < 14 ? [fixed, x] : [x, fixed];
        checkRibbon(65548, [9 * j, ...pair, peer, x ^ 37, peer ^ 71, x ^ 149], 65528);
    }
    for (let n = 1; n < 7; ++n) {
        const prefix = [x, peer, peer ^ 61, x ^ 7, peer ^ 83, x ^ 23].slice(0, n);
        checkRibbon(spool.length - n, prefix, 65528);
    }
    for (let y = 0; y < 256; ++y) {
        // Vary all adjacent pairs and the two ends of the closing stroke.
        checkRibbon(65548, [x, y, 1, 3, 4, 5, 6], 65535 - x % 11);
        checkRibbon(65529, [255, x, y, 3, 4, 5, 6], spool.length - 12);
        checkRibbon(65533, [0, 1, x, y, 4, 5, 6], 65540);
        checkRibbon(spool.length - 7, [37, 1, 1, x, y, 5, 6], 65534);
        checkRibbon(32768, [73, 1, 1, 3, x, y, 6], 65527);
        checkRibbon(65528, [18, 1, 1, 3, 4, x, y], 65535);
        checkRibbon(65537, [254, x, 1, 3, 4, 5, y], 65525);
    }
}
checkRibbon(spool.length, [], 65528);
assert.equal(runs - ribbonStart, 7 * 65536 + 8705);
assert.deepEqual(ribbonExits, new Set([31, 32, 33, 34, 35, 36, 455, 456]));
for (const args of [[131066, 7, 65528], [131073, 0, 65528], [-1, 1, 65528],
                    [32768, -1, 65528], [32768, 7, -12], [32768, 0, 131061],
                    [131072, 0, -1], [65534, 65539, 65520]]) {
    unchangedOnTrap(ribbonModule, ...args);
    // Roll back from both operations on the last stroke, then complete.
    checkRibbon(65548, [37, 3, 1, 1, 1, 1, 13], 65528);
    checkRibbon(65548, [37, 3, 1, 1, 1, 1, 242], 65528);
    checkRibbon(65548, [37, 3, 1, 1, 1, 1, 4], 65528);
}
assert.equal(runs - ribbonStart, 467481);

// The stripe handler commits a checkpoint after its protected call, not
// on entry. A wider escape can bypass the commit. Faults restore whichever
// checkpoint was reached, even if another handler already caught an escape.
const stencilModule = instantiate(load('stencil'));
const drawing = new Uint8Array(stencilModule.memory.buffer);
const snapshot = new DataView(drawing.buffer);
const stencilExits = new Set(), rollbacks = new Set();
function stencilModel(bytes) {
    const seed = bytes[0] || 0;
    let col = seed, digest = seed ^ 85, saved = [col, digest], committed = false;
    const base = {
        skip(n) {
            if (n === 16) {
                saved = [col, digest];
                committed = true;
            } else {
                col = (col + n) & 255;
                digest ^= 128 ^ n;
            }
            if (n === 15) throw 473;
            return col;
        },
        mark(g) {
            digest = (3 * digest + col + g + 1) & 255;
            col = (col + 1) & 255;
            if (g === 15) throw 474;
            return digest;
        }
    };
    const fence = {...base, skip(n) {
        if (n === 5) throw 47;
        return base.skip(n);
    }};
    const invert = {...fence, mark(g) {
        const code = fence.mark(g ^ 4);
        if (g === 7) throw 46;
        return code;
    }};
    const margin = {...invert, skip(n) {
        if (n !== 11) return invert.skip(n);
        invert.mark(5);
        throw 45;
    }};
    const stripe = {...margin, mark(g) {
        if (g !== 6) return margin.mark(g);
        margin.skip(4);
        margin.mark(6);
        throw 44;
    }};
    const tab = {...stripe, skip(n) {
        const place = stripe.skip(n ^ 8);
        if (n === 2) throw 43;
        return place;
    }};
    const mirror = {...tab, mark(g) {
        if (g !== 4) return tab.mark(g ^ 1);
        tab.skip(6);
        throw 42;
    }};
    const edge = {
        skip(n) {
            if (n === 0) throw 41;
            return mirror.skip(n);
        },
        mark: g => mirror.mark(g) ^ mirror.skip(1)
    };
    const stages = [edge, mirror, tab, stripe, margin, invert, fence, base];
    const weights = [0, 3, 5, 7, 11, 13, 17, 19];
    function render(i) {
        let score = 0;
        if (i) {
            try {
                score = render(i - 1);
            } catch (e) {
                if (e !== 40 + i) throw e;
                stencilExits.add(e);
                score = e;
            }
        }
        const pad = stages[i], entry = bytes[i + 1] || 0;
        if (i === 4) pad.skip(16);
        const place = pad.skip(entry & 15);
        const printed = pad.mark(entry >>> 4);
        return (score * weights[i] + (place ^ (printed * 7))) & 255;
    }
    let result;
    try {
        result = render(7);
    } catch (e) {
        if (e !== 473 && e !== 474) throw e;
        stencilExits.add(e);
        rollbacks.add(e + ':' + committed);
        [col, digest] = saved;
        result = e & 255;
    }
    return [result, col, digest, 256 * saved[0] + saved[1]];
}
function checkStencil(src, data, dst) {
    drawing.set(data, src);
    drawing.fill(0x96, dst, dst + 12);
    const before = drawing[dst - 1], after = drawing[dst + 12];
    const result = stencilModule.run(src, data.length, dst);
    const fields = [0, 4, 8].map(k => snapshot.getUint32(dst + k, true));
    assert.deepEqual([result, ...fields], stencilModel(data));
    assert.equal(drawing[dst - 1], before);
    assert.equal(drawing[dst + 12], after);
    assert.deepEqual([...drawing.subarray(src, src + data.length)], data);
    ++runs;
}
const stencilStart = runs;
drawing.fill(0x4e);
const stencilAnchors = [0, 65, 97, 161, 2, 3, 7, 13, 2, 97, 113, 177, 5, 11, 15, 97,
                 5, 11, 113, 177, 5, 15, 113, 177, 5, 15, 241, 255, 0, 15, 241, 255];
for (let x = 0; x < 256; ++x) {
    const other = (37 * x + 19) & 255;
    for (const [j, anchor] of stencilAnchors.entries()) {
        const slot = 1 + (j >>> 2), data = new Array(9).fill(17);
        data[0] = 7 * j;
        data[slot] = anchor;
        data[1 + slot % 8] = x;
        data[1 + (slot + 1) % 8] = other;
        checkStencil(65548, data, 65528);
    }
    for (let n = 1; n < 9; ++n) {
        const data = Array.from({length: n}, (_, i) => (x + i * other) & 255);
        checkStencil(drawing.length - n, data, 65531);
    }
    for (let y = 0; y < 256; ++y) {
        // All adjacent pairs, including the seed and the checkpoint cut.
        for (let slot = 0; slot < 8; ++slot) {
            const data = new Array(9).fill(17);
            data[slot] = x;
            data[slot + 1] = y;
            const src = slot % 2 ? drawing.length - 9 : 65527;
            const dst = slot % 2 ? 65535 - x % 11 : 65536 + y % 5;
            checkStencil(src, data, dst);
        }
    }
}
checkStencil(drawing.length, [], drawing.length - 12);
assert.equal(runs - stencilStart, 8 * 65536 + 10241);
assert.deepEqual(stencilExits, new Set([41, 42, 43, 44, 45, 46, 47, 473, 474]));
assert.deepEqual(rollbacks, new Set(['473:false', '473:true', '474:false', '474:true']));
for (const args of [[131064, 9, 65528], [131073, 0, 65528], [-2, 3, 65528],
                    [32768, -9, 65528], [32768, 9, -12], [32768, 0, 131061],
                    [131072, 0, -1], [65534, 65539, 65520], [65548, 9, 131071]]) {
    unchangedOnTrap(stencilModule, ...args);
    // The first fault skips the checkpoint; the next two occur after it.
    for (const [first, last] of [[3, 15], [1, 15], [1, 241], [1, 17]]) {
        checkStencil(65548, [91, first, 1, 1, 1, 1, 1, 1, last], 65528);
    }
}
assert.equal(runs - stencilStart, 534565);

const raw = new Uint8Array(linear.memory.buffer);
for (const address of [0, 65534, raw.length - 5]) {
    raw.fill(0x5a);
    const expected = raw.slice();
    expected.set([0x78, 0x56, 0x34, 0x12], address + 1);
    assert.equal(linear.run(address), 0x12345678);
    assert.deepEqual(raw, expected);
    ++runs;
}
for (const address of [raw.length - 4, raw.length, -1, -2]) unchangedOnTrap(linear, address);
console.log('effects_v8_runs=' + runs + ' effects_v8_traps=' + traps);
