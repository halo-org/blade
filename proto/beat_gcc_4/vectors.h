#ifndef STREAMING
#define STREAMING 1
#endif
#ifndef DOT_BATCH
#define DOT_BATCH 256
#endif
#ifndef STRIPES
#define STRIPES 4
#endif
#ifndef PREFETCH
#define PREFETCH 8192
#endif
enum { SCAN = 64*1024*1024, FLAGS = BUF+SCAN, FLOAT_BYTES = 400000000 };
static const char corpus[] = "fn verify(v: *Node) -> bool {\n"
    "\tif (v.len == 0) { return false; } // empty\n"
    "\tlog(\"range: \", [v.start, v.end]);\n"
    "\treturn v.end <= max;\n}\n";
static XLabel *source, *low, *high, *nibble;

static void scan_input(void) {
    source = label(); low = label(); high = label(); nibble = label();
    XLabel *loop = label();
    seed(2); mov(R9,sizeof(corpus)-1); mov(J,BUF);
    bind(loop);
    random_word(); mov(D,0); x_unary(&code,X_DIV,64,xr(R9));
    lea(I,xip(source,0)); op(X_ADD,I,xr(D));
    copy(C,R9); op(X_SUB,C,xr(D));
    mov(R8,BUF+SCAN); op(X_SUB,R8,xr(J));
    cmp(C,R8); x_cmov(&code,X_A,32,C,xr(R8));
    x_put(&code,0xa4f3,2); /* rep movsb */
    imm(X_CMP,J,BUF+SCAN); jump(X_B,loop);
}

/* Factor a 256-byte classifier into nibble-indexed tables. Bits 4..6
   distinguish disjoint high-nibble classes sharing the same output flag. */
static void scan_data(void) {
    uint8_t l[32] = {0}, h[32] = {0}, mask[32];
    for (int i=9;i<=13;i++) l[i] |= 1;
    l[8] |= 2; l[9] |= 2; l[10] |= 4; l[11] |= 4; l[2] |= 8;
    l[0] |= 16; l[11] |= 32; l[13] |= 32; l[12] |= 64;
    h[0] = 1; h[2] = 2|8|16|64; h[3] = 4; h[5] = h[7] = 32;
    for (int i=0;i<32;i++) { l[i]=l[i%16]; h[i]=h[i%16]; mask[i]=15; }
    for (int c=0;c<256;c++) {
        int bits = l[c&15] & h[c>>4];
        int expected = (c == 32 || (c >= 9 && c <= 13)) |
            ((c=='(' || c==')' || c=='[' || c==']' || c=='{' || c=='}') << 1) |
            ((c==',' || c==':' || c==';') << 2) | ((c=='"') << 3);
        if (((bits | (bits>>4)) & 15) != expected) abort();
    }
    data(source,corpus,sizeof(corpus)-1); align_code(32);
    data(low,l,32); data(high,h,32); data(nibble,mask,32);
}

static void scan(void) {
    _Static_assert(SCAN % 128 == 0, "whole batches only");
    XLabel *loop = label();
    vec(XV_MOVDQA,0,0,xip(low,0)); vec(XV_MOVDQA,1,0,xip(high,0));
    vec(XV_MOVDQA,2,0,xip(nibble,0)); mov(I,BUF);
    align_code(32); bind(loop);
    for (int k=0;k<128;k+=32) {
        vec(XV_MOVDQA,3,0,xm(I,k));
        x_vshift(&code,XV_PSRLW,256,4,3,4);
        vec(XV_PAND,4,4,xr(2));
        vec(XV_VPSHUFB,5,0,xr(3)); vec(XV_VPSHUFB,6,1,xr(4));
        vec(XV_PAND,5,5,xr(6));
        x_vshift(&code,XV_PSRLW,256,6,5,4);
        vec(XV_POR,5,5,xr(6)); vec(XV_PAND,5,5,xr(2));
        if (STREAMING) x_form(&code,0x5e7,256,5,256,xm(I,SCAN+k),0,0,0); /* vmovntdq */
        else vec(XV_MOVDQA_ST,5,0,xm(I,SCAN+k));
    }
    imm(X_ADD,I,128); imm(X_CMP,I,BUF+SCAN); jump(X_B,loop);
    if (STREAMING) x_put(&code,0xf8ae0f,3); /* sfence */
    x_simple(&code,X_VZEROUPPER);
}
static void scan_sum(void) {
    XLabel *loop=label(); mov(B,0); mov(I,FLAGS); bind(loop);
    byte(A,xm(I,0)); fold(A); inc(I); imm(X_CMP,I,FLAGS+SCAN); jump(X_NE,loop);
}

static XLabel *factor;
static void dot_data(void) {
    const uint32_t packed[] = {255,128,0x3c800000}; /* 1/64 */
    data(factor,packed,sizeof(packed));
}
/* Re-layout zip-only private arrays as equal-size streams. Lane i keeps
   its exact add order. Each stream is a disjoint contiguous f32 array. */
static int float_offset(int i) {
    const int lanes = 32/STRIPES;
    return ((i%32)/lanes)*(FLOAT_BYTES/STRIPES) + 4*((i/32)*lanes+i%lanes);
}
static void dot_input(void) {
    _Static_assert(STRIPES == 1 || STRIPES == 2 || STRIPES == 4, "whole vectors");
    _Static_assert(FLOAT_BYTES%(128*STRIPES) == 0, "aligned streams");
    _Static_assert(PREFETCH >= 0 && PREFETCH <= 65536, "mapped lookahead");
    /* Every index in a full batch has a distinct lane within its stream.
       Check the final vector endpoint as well as the unrolled first batch. */
    if (float_offset(FLOAT_BYTES/4-1) != FLOAT_BYTES-4) abort();
    for (int i=0;i<32;i++) for (int j=0;j<i;j++)
        if (float_offset(i) == float_offset(j)) abort();
    XLabel *loop=label(); factor=label(); seed(3);
    for (int j=0;j<3;++j) vec(XV_VPBROADCASTD,j,0,xip(factor,4*j));
    mov(J,BUF); bind(loop);
    for (int i=0;i<(STRIPES == 1 ? 1 : 32);i++) {
        random_word(); x_movd(&code,1,64,3,xr(A),0);
        vec(XV_PAND,3,3,xr(0)); vec(XV_PSUBD,3,3,xr(1));
        x_form(&code,0x15b,256,3,256,xr(3),0,0,0); /* vcvtdq2ps */
        vec(XV_MULPS,3,3,xr(2));
        x_movd(&code,1,32,3,xm(J,float_offset(i)),1);
        x_form(&code,0x716,128,3,32,xm(J,FLOAT_BYTES+float_offset(i)),0,1,1); /* vpextrd lane 1 */
    }
    imm(X_ADD,J,STRIPES == 1 ? 4 : 128/STRIPES); imm(X_CMP,J,BUF+FLOAT_BYTES/STRIPES); jump(X_NE,loop);
    x_simple(&code,X_VZEROUPPER);
}

/* Exactly the reference's 32 accumulators and final scalar order. Input
   products have <=16 significant bits, so FMA does not change rounding. */
static void dot(void) {
    _Static_assert(DOT_BATCH%128 == 0 && FLOAT_BYTES%DOT_BATCH == 0, "whole batches only");
    XLabel *loop = label();
    mov(I,BUF); mov(J,BUF+FLOAT_BYTES);
    for (int i=0;i<4;i++) vec(XV_XORPS,i,i,xr(i));
    align_code(32); bind(loop);
    for (int k=0;k<DOT_BATCH/32;k++) {
        int off = float_offset(k*8);
        if (PREFETCH && off%64 == 0) {
            x_form(&code,0x118,0,1,32,xm(I,off+PREFETCH),-1,0,0);
            x_form(&code,0x118,0,1,32,xm(J,off+PREFETCH),-1,0,0);
        }
        vec(XV_MOVAPS,4,0,xm(I,off));
        x_form(&code,0x6b8,256,k%4,256,xm(J,off),4,0,0); /* vfmadd231ps */
    }
    imm(X_ADD,I,DOT_BATCH/STRIPES); imm(X_ADD,J,DOT_BATCH/STRIPES);
    imm(X_CMP,I,BUF+FLOAT_BYTES/STRIPES); jump(X_B,loop);
    for (int i=0;i<4;i++) vec(XV_MOVAPS_ST,i,0,mem(TMP+32*i));
    vec(XV_XORPS,0,0,xr(0));
    for (int i=0;i<32;i++) x_vec(&code,XV_ADDSS,128,0,0,mem(TMP+4*i),0);
    x_movd(&code,1,32,0,mem(TMP),1); x_simple(&code,X_VZEROUPPER);
}
static void dot_sum(void) { load(B,mem(TMP)); }
