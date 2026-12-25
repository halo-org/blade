#![no_std]

include!(env!("WASM_TABLES"));

#[no_mangle]
pub extern "C" fn fib(n: u32) -> u32 {
    if n < 2 { n } else { fib(n - 1) + fib(n - 2) }
}

#[no_mangle]
pub unsafe extern "C" fn strlen(p: *const i8) -> usize {
    let mut n = 0;
    while *p.add(n) != 0 { n += 1; }
    n
}

#[no_mangle]
pub unsafe extern "C" fn qsort(p: *mut i32, n: isize) {
    if n < 2 { return; }
    let (mut i, mut j, pivot) = (0, n - 1, *p.offset(n / 2));
    while i <= j {
        while *p.offset(i) < pivot { i += 1; }
        while *p.offset(j) > pivot { j -= 1; }
        if i <= j {
            core::ptr::swap(p.offset(i), p.offset(j));
            i += 1;
            j -= 1;
        }
    }
    if j > 0 { qsort(p, j + 1); }
    if i < n { qsort(p.offset(i), n - i); }
}

#[no_mangle]
pub unsafe extern "C" fn sha256(msg: *mut u8, len: usize, out: *mut u32) {
    let size = (len + 72) & !63;
    *msg.add(len) = 128;
    for i in len + 1..size - 8 { *msg.add(i) = 0; }
    let bits = ((len as u64) << 3).to_be();
    msg.add(size - 8).cast::<u64>().write_unaligned(bits);
    for i in 0..8 { *out.add(i) = IV[i]; }
    for block in 0..size / 64 {
        let mut w = [0u32; 64];
        for i in 0..16 {
            w[i] = msg.add(block * 64 + 4 * i).cast::<u32>().read_unaligned().swap_bytes();
        }
        for i in 16..64 {
            let (x, y) = (w[i-15], w[i-2]);
            w[i] = w[i-16] + (x.rotate_right(7) ^ x.rotate_right(18) ^ (x >> 3))
                 + w[i-7] + (y.rotate_right(17) ^ y.rotate_right(19) ^ (y >> 10));
        }
        let [mut a, mut b, mut c, mut d, mut e, mut f, mut g, mut h] = *out.cast::<[u32; 8]>();
        for i in 0..64 {
            let t = h + (e.rotate_right(6) ^ e.rotate_right(11) ^ e.rotate_right(25))
                    + (g ^ (e & (f ^ g))) + K[i] + w[i];
            let u = (a.rotate_right(2) ^ a.rotate_right(13) ^ a.rotate_right(22))
                    + ((a & b) | ((a ^ b) & c));
            h = g; g = f; f = e; e = d + t;
            d = c; c = b; b = a; a = t + u;
        }
        for (i, x) in [a,b,c,d,e,f,g,h].iter().enumerate() { *out.add(i) += *x; }
    }
    for i in 0..8 { *out.add(i) = (*out.add(i)).swap_bytes(); }
}
