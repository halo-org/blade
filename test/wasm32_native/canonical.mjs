// Count only the freestanding run kernel on each side. Fixture generation and
// the reference checksum are outside both modules, as in bench/ref_c.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {readFileSync} from 'node:fs';
import {join} from 'node:path';

const [dir, name] = process.argv.slice(2);
const sizes = {
    quicksort: [8000000], sha256: [67108864], byte_scan: [67108864],
    sexpr_parse: [10485760], btree_ops: [2000000, 2000000, 2000000],
    simd_dot: [400000000, 400000000], sat_tiny: [72000], mini_compile: [1200000],
};
const io = {
    quicksort: ['data'], sha256: ['input','digest'], byte_scan: ['source','flags'],
    sexpr_parse: ['source','ast','used'],
    btree_ops: ['inserts','queries','removes','found','root'],
    simd_dot: ['a','b','result'], sat_tiny: ['formulas','states','sat'],
    mini_compile: ['source','code','length'],
};
const expected = new Map(readFileSync('../../bench/blade/checksums.txt', 'utf8')
    .trim().split('\n').map(line => line.split(/\s+/)));
if (!name) {
    // Release the previous workload's memory before allocating the next one.
    assert.deepEqual([...expected.keys()].sort(), Object.keys(io).sort());
    for (const key of expected.keys()) execFileSync(process.execPath,
        [process.argv[1], dir, key], {stdio:'inherit'});
    console.log('canonical_checksums=8 smaller_than_clang_Oz=8');
    process.exit(0);
}
function standalone(bytes) {
    assert(WebAssembly.validate(bytes));
    const m = new WebAssembly.Module(bytes);
    assert.deepEqual(WebAssembly.Module.imports(m), []);
    return new WebAssembly.Instance(m).exports;
}
function section(bytes, id) {
    for (let p = 8; p < bytes.length;) {
        const tag = bytes[p++];
        let size = 0, shift = 0;
        do {size |= (bytes[p] & 127) << shift; shift += 7;} while (bytes[p++] & 128);
        if (tag === id) return bytes.subarray(p, p + size);
        p += size;
    }
}
// The freestanding target lacks snprintf. Reproduce just the two text fixture generators.
function miniInput(mem) {
    const mask = (1n << 64n) - 1n;
    let seed = 6n, offset = 0;
    for (let i = 0; i < 50000; ++i) {
        seed = (seed + 0x9e3779b97f4a7c15n) & mask;
        let z = ((seed ^ (seed >> 30n)) * 0xbf58476d1ce4e5b9n) & mask;
        z = ((z ^ (z >> 27n)) * 0x94d049bb133111ebn) & mask;
        const r = Number((z ^ (z >> 31n)) & 0xffffffffn), j = i%100;
        const line = j < 8 ? 'mov r'+j+' '+r : j === 99 ? 'ret'
            : ['add','sub','xor','mul'][r%4]+' r'+((r>>2)&7)+' r'+((r>>5)&7);
        offset += mem.write(line+'\n', offset);
    }
    mem[offset] = 0;
}
function sexprInput(mem) {
    let pos = 0;
    for (let id = 0; mem.length-pos >= 256; ++id) {
        pos += mem.write('; reduce a list\n(define (fold'+id+' xs acc)\n' +
            '  (if (null? xs) (trace "done: \\"ok\\"" acc)\n' +
            '    (fold'+id+' (cdr xs) (+ (car xs) acc))))\n', pos);
    }
    mem.fill(32, pos);
}
const source = 'workloads/'+name+'.blade';
const blade = join(dir, 'blade_rel');
execFileSync(blade, ['audit',source]);
const products = ['blade0','blade1','blade_rel'].map(stage => {
    const dest = join(dir, name+'.'+stage+'.wasm');
    execFileSync(join(dir, stage), ['build','--target=wasm32',source,'-o',dest]);
    return readFileSync(dest);
});
assert.deepEqual(products[0], products[1]);
assert.deepEqual(products[1], products[2]);
const base = join(dir, 'clang', name);
const clang = readFileSync(base+'.wasm');
const layout = readFileSync(base+'.layout');
// The second link only exposes data addresses. Run the actual stripped binary.
for (const sectionId of [10,11]) assert.deepEqual(section(clang,sectionId), section(layout,sectionId));
const locations = standalone(layout);
const locationsOf = module => io[name].map(key => module[key].value);
const measured = {blade:products[2],clang_Oz:clang};
function exercise(variant, bytes) {
    const kernel = standalone(bytes);
// Blade SHA-256 writes padding after the input. Place its digest below the input.
const args = variant === 'blade' && name === 'sha256' ? [65536,4096] : locationsOf(locations);
    assert.deepEqual(Object.keys(kernel).sort(), ['memory','run']);
    const buf = Buffer.from(kernel.memory.buffer);
    // The large dot product shares one 800 MB memory. Its companion has no
    // data segments. All other reference helpers have independent storage.
    const shared = name === 'simd_dot';
    const memory = shared ? kernel.memory : new WebAssembly.Memory({initial:locations.memory.buffer.byteLength/65536+1});
    const ref = Buffer.from(memory.buffer);
    const env = {memory, memcmp:(a,b,n)=>ref.compare(ref,b,b+n,a,a+n)};
    const companion = readFileSync(base+'.full');
    if (shared) assert.equal(section(companion,11),undefined);
    const helper = new WebAssembly.Instance(new WebAssembly.Module(companion), {env}).exports;
    const pos = locationsOf(helper);
    if (shared) assert.deepEqual(pos, args);
    if (name === 'mini_compile') miniInput(ref.subarray(pos[0],pos[0]+1200000));
    else if (name === 'sexpr_parse') sexprInput(ref.subarray(pos[0],pos[0]+10485760));
    else helper.prepare();
    if (!shared) for (let i = 0; i < sizes[name].length; ++i) {
        const n = sizes[name][i];
        assert.equal(ref.copy(buf,args[i],pos[i],pos[i]+n), n);
    }
    if (variant === 'blade') kernel.run(...args);
    else kernel.run();
    const outputs = {
        quicksort:[8000000], sha256:[0,32], byte_scan:[0,67108864],
        btree_ops:[0,0,0,2000000,4], simd_dot:[0,0,4],
        sat_tiny:[0,8*13004,32], mini_compile:[0,300000,4],
    };
    if (name === 'sexpr_parse') {
        const used = buf.readUInt32LE(args[2]);
        assert(used && used <= 10485760);
        outputs[name] = [0,(used+1)*16,4];
    }
    if (!shared) outputs[name].forEach((n,i) => {
        if (n) assert.equal(buf.copy(ref,pos[i],args[i],args[i]+n), n);
    });
    const checksum = BigInt.asUintN(64,helper.checksum()).toString(16).padStart(16,'0');
    assert.equal(checksum,expected.get(name), variant+' '+name+' got '+checksum);
}
for (const [label, bytes] of Object.entries(measured)) {
    exercise(label, bytes);
    if (global.gc) global.gc();
}
console.log(JSON.stringify({name, checksum:expected.get(name), blade_bytes:products[2].length,
    clang_Oz_bytes:clang.length, stage0_dev_release_equal:true}));
assert(products[2].length < clang.length, name+' not smaller');
