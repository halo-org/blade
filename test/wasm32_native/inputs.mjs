// Mirror bench/ref_c/prepare for the full canonical sizes, independently
// of either compiler. Counts and byte offsets belong to the run(p,n,out) ABI.
function random64(seed) {
    let state = BigInt(seed);
    return () => {
        state = BigInt.asUintN(64, state + 0x9e3779b97f4a7c15n);
        let z = state;
        z = BigInt.asUintN(64, (z ^ (z >> 30n)) * 0xbf58476d1ce4e5b9n);
        z = BigInt.asUintN(64, (z ^ (z >> 27n)) * 0x94d049bb133111ebn);
        return z ^ (z >> 31n);
    };
}

function scan(n) {
    const corpus = Buffer.from('fn verify(v: *Node) -> bool {\n' +
        '\tif (v.len == 0) { return false; } // empty\n' +
        '\tlog("range: ", [v.start, v.end]);\n\treturn v.end <= max;\n}\n');
    const size = BigInt(corpus.length);
    const random = random64(2), data = Buffer.alloc(n);
    for (let i = 0; i < n;) i += corpus.copy(data, i, Number(random() % size));
    return data;
}

function sexprs(n) {
    const data = Buffer.alloc(n, 32);
    for (let pos = 0, id = 0; n-pos >= 256; ++id) {
        pos += data.write('; reduce a list\n(define (fold' + id + ' xs acc)\n' +
            '  (if (null? xs) (trace "done: \\"ok\\"" acc)\n' +
            '    (fold' + id + ' (cdr xs) (+ (car xs) acc))))\n', pos);
    }
    return data;
}

function permutations(n) {
    const random = random64(4), data = new Uint32Array(3*n);
    for (let start = 0; start < 3*n; start += n) {
        for (let i = 0; i < n; ++i) {
            const j = start + Number(random() % BigInt(i+1));
            data[start+i] = data[j]; data[j] = i+1;
        }
    }
    return Buffer.from(data.buffer);
}

export function satisfied(model, clause) {
    return clause.some(lit => model[lit >> 1] === (lit & 1));
}

function formulas(n) {
    const random = random64(5), data = new Uint32Array(n * 2250);
    for (let i = 0; i < n; ++i) {
        const model = Uint32Array.from({length: 200}, () => Number(random() & 1n));
        const base = i * 2250;
        for (let j = base; j < base+2250; j += 3) {
            const clause = data.subarray(j, j+3);
            do {
                for (let k = 0; k < 3; ++k) clause[k] = Number(random() % 400n);
            } while (new Set(clause.map(x => x >> 1)).size !== 3 || !satisfied(model, clause));
        }
        if (i%4 === 3) {
            for (let j = 0; j < 8; ++j) for (let k = 0; k < 3; ++k)
                data[base+3*j+k] = 2*k + ((j>>k)&1);
        }
    }
    return Buffer.from(data.buffer);
}

function program(n) {
    const random = random64(6), ops = ['add', 'sub', 'xor', 'mul'];
    const data = Buffer.alloc(n*24);
    let pos = 0;
    for (let i = 0; i < n; ++i) {
        const j = i%100, r = Number(random() & 0xffffffffn);
        pos += data.write(j < 8 ? 'mov r'+j+' '+r+'\n' : j === 99 ? 'ret\n' :
            ops[r%4]+' r'+((r>>2)&7)+' r'+((r>>5)&7)+'\n', pos);
    }
    return data;
}

// Preserve the 32 running sums between chunks. Only the input buffers
// are reused; all 100 million pairs are generated and processed once.
export function* dotChunks(n) {
    const random = random64(3), samples = new Float32Array(2*n);
    for (let offset = 0; offset < 100000000; offset += n) {
        for (let i = 0; i < n; ++i) {
            const v = random();
            samples[i] = (Number(v & 255n)-128)/64;
            samples[i+n] = (Number((v >> 32n) & 255n)-128)/64;
        }
        yield Buffer.from(samples.buffer);
    }
}

export const workloads = {
    quicksort: [1000000, 0, n => Buffer.from(BigUint64Array.from({length:n}, random64(1)).buffer)],
    sha256: [67108864, 32, n => Buffer.alloc(n, Buffer.from(Array.from({length:256}, (_, i) => i)))],
    byte_scan: [67108864, 67108864, scan],
    sexpr_parse: [10485760, 16*10485761, sexprs],
    btree_ops: [500000, 12000000, permutations],
    simd_dot: [1000000, 4000000, dotChunks],
    sat_tiny: [8, 6432, formulas],
    mini_compile: [50000, 300000, program],
};
