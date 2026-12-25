/* The IR is the same 50,000 newline-terminated records as ref_c. Keep
   preparation, checksum and lookup-table construction out of the timed call. */
enum { MC_LINES=50000, MC_CODE=BUF+24*MC_LINES, MC_BYTES=30*MC_LINES };
static XLabel *names, *ops, *registers, *pairs;

static void mc_input(void) {
    names=label(); ops=label(); registers=label(); pairs=label();
    XLabel *line=label(), *binary=label(), *next=label();
    XLabel *divide=label(), *digit=label(), *finish=label();
    seed(6);
    mov(J,BUF); mov(R13,MC_LINES); mov(R14,0); lea(P,xip(names,0));
    bind(line);
    random_word(); /* consume one random word even for ret */
    imm(X_CMP,R14,8); jump(X_AE,binary);
    write32(xm(J,0),0x20766f6d); /* mov */
    copy(C,R14); shl(C,8); imm(X_OR,C,0x203072); save(xm(J,4),C);
    imm(X_ADD,J,7); mov(C,10); mov(R8,0);
    bind(divide);
    mov(D,0); x_unary(&code,X_DIV,32,xr(C));
    push(D); inc(R8); test(A); near(X_NE,divide);
    bind(digit);
    pop(D); imm(X_ADD,D,'0'); store(8,xm(J,0),D); inc(J); dec(R8); near(X_NE,digit);
    x_imm(&code,X_MOV,8,xm(J,0),'\n'); inc(J); near(X_JMP,next);
    bind(binary);
    imm(X_CMP,R14,99); near(X_E,finish);
    copy(C,A); imm(X_AND,C,3); load(C,xs(P,C,4,0)); save(xm(J,0),C);
    shr(A,2); copy(C,A); imm(X_AND,C,7); shl(C,8);
    imm(X_OR,C,0x72203072); save(xm(J,4),C); /* rD r */
    shr(A,3); imm(X_AND,A,7); imm(X_OR,A,0x0a30); store(16,xm(J,8),A);
    imm(X_ADD,J,10); near(X_JMP,next);
    bind(finish);
    write32(xm(J,0),0x0a746572); imm(X_ADD,J,4); mov(R14,-1);
    bind(next);
    inc(R14); dec(R13); jump(X_NE,line);
    x_imm(&code,X_MOV,8,xm(J,0),0);
}

static void mc_run(void) {
    XLabel *line=label(), *move=label(), *digit=label(), *done=label();
    XLabel *ret_ins=label(), *advance=label(), *low=label();
    mov(I,BUF); mov(J,MC_CODE); mov(P,MC_LINES);
    lea(B,xip(ops,0)); lea(R8,xip(pairs,0)); lea(R9,xip(registers,0));
    align_code(32);
    bind(line);
    load(A,xm(I,0));
    imm(X_CMP,A,0x20766f6d); jump(X_E,move);
    imm(X_CMP,A,0x0a746572); jump(X_E,ret_ins);
    /* Match the full mnemonic and the entire 'rD rS\n' suffix. The low
       three bits of each ASCII digit select the REX/ModRM pair. */
    copy(R10,A); imm(X_AND,R10,31);
    op(X_CMP,A,xs(B,R10,8,0)); jump(X_NE,fail);
    load(D,xm(I,4)); byte(A,xr(X_DH)); imm(X_AND,D,0xfffff8ff);
    imm(X_CMP,D,0x72203072); jump(X_NE,fail);
    x_extend(&code,0,32,C,16,xm(I,8)); copy(D,C); imm(X_AND,D,-8);
    imm(X_CMP,D,0x0a30); jump(X_NE,fail);
    lea(C,xs(C,A,8,-(8*'0'+0x0a30)));
    x_extend(&code,0,32,A,16,xs(R8,C,2,0));
    load(D,xs(B,R10,8,4)); /* opcode bytes and instruction length */
    store(8,xm(J,0),A); store(16,xm(J,1),D);
    shr(D,16); test(D); jump(X_E,fail);
    op(X_ADD,J,xr(D)); store(8,xm(J,-1),X_AH);
    imm(X_ADD,I,10);
    bind(advance);
    dec(P); jump(X_NE,line); jump(X_JMP,done);
    bind(ret_ins);
    x_imm(&code,X_MOV,8,xm(J,0),0xc3); inc(J); imm(X_ADD,I,4);
    near(X_JMP,advance);
    bind(move);
    load(D,xm(I,4)); byte(A,xr(X_DH)); imm(X_AND,D,0x00fff8ff);
    imm(X_CMP,D,0x203072); jump(X_NE,fail);
    byte(C,xs(R9,A,1,-'0')); imm(X_CMP,C,8); near(X_B,low);
    x_imm(&code,X_MOV,8,xm(J,0),0x41); inc(J);
    bind(low);
    imm(X_AND,C,7); imm(X_OR,C,0xb8); store(8,xm(J,0),C);
    imm(X_ADD,I,7); byte(D,xm(I,0)); imm(X_SUB,D,'0');
    imm(X_CMP,D,9); jump(X_A,fail); mov(A,0);
    bind(digit);
    x_imuli(&code,64,A,xr(A),10); x_alu(&code,X_ADD,64,A,xr(D),0);
    copy(C,A); x_alu(&code,X_CMP,64,A,xr(C),0); jump(X_NE,fail);
    inc(I); byte(D,xm(I,0)); imm(X_SUB,D,'0'); imm(X_CMP,D,9); near(X_BE,digit);
    check_imm(8,xm(I,0),'\n'); inc(I); save(xm(J,1),A); imm(X_ADD,J,5);
    jump(X_JMP,advance);
    bind(done);
    check_imm(8,xm(I,0),0);
    imm(X_SUB,J,MC_CODE); save(mem(TMP),J);
}

static void mc_sum(void) {
    XLabel *loop=label();
    load(B,mem(TMP)); copy(C,B); mov(I,MC_CODE);
    bind(loop);
    byte(A,xm(I,0)); fold(A); inc(I); dec(C); near(X_NE,loop);
}

static void mc_data(void) {
    static const char text[]="add sub xor mul ";
    static const uint8_t reg[]={0,1,2,6,7,8,9,10};
    static const int encoding[]={0x30003,0x3002b,0x30033,0x4af0f};
    uint8_t table[32][8]={{0}}, rm[64][2];
    for (int i=0;i<4;++i) {
        uint8_t *row=table[text[i*4]&31];
        memcpy(row,text+4*i,4); x_le(row+4,encoding[i],4);
    }
    for (int i=0;i<64;++i) {
        int d=reg[i/8], s=reg[i%8];
        rm[i][0]=0x48 | (d>>3)*4 | (s>>3);
        rm[i][1]=0xc0 | (d&7)*8 | (s&7);
    }
    data(names,text,16); data(registers,reg,8);
    data(ops,table,sizeof(table)); data(pairs,rm,sizeof(rm));
}
