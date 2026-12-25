enum { SIZE=10*1024*1024, AST=BUF+SIZE+64, AST_BYTES=SIZE+64+16*(SIZE+1) };
static const char *const fragments[] = {
    "; reduce a list\n(define (fold",
    " xs acc)\n  (if (null? xs) (trace \"done: \\\"ok\\\"\" acc)\n    (fold",
    " (cdr xs) (+ (car xs) acc))))\n"
};
static XLabel *frag[3], *newline, *delimiter;
static void parse_data(void) {
    uint8_t table[256];
    for (int i=0;i<3;i++) data(frag[i],fragments[i],(int)strlen(fragments[i]));
    for (int i=0;i<256;i++) table[i] = (int8_t)i <= ' ' || i=='(' || i==')' || i==';' || i=='"';
    data(delimiter,table,256); data(newline,"\n",1);
}
static void sexpr_input(void) {
    for (int i=0;i<3;i++) frag[i] = label();
    delimiter = label(); newline = label();
    XLabel *loop=label(), *digit=label();
    mov(J,BUF); mov(B,SEED_DELTA); mov(R10,10); bind(loop);
    copy(A,B); mov(R8,TMP+16); bind(digit);
    mov(D,0); x_unary(&code,X_DIV,32,xr(R10));
    imm(X_ADD,D,'0'); dec(R8); x_alu(&code,X_MOV,8,D,xm(R8,0),1);
    test(A); jump(X_NE,digit);
    for (int i=0;i<3;i++) {
        lea(I,xip(frag[i],0)); mov(C,strlen(fragments[i])); x_put(&code,0xa4f3,2);
        if (i<2) {
            copy(I,R8); mov(C,TMP+16); op(X_SUB,C,xr(I)); x_put(&code,0xa4f3,2);
        }
    }
    inc(B); imm(X_CMP,J,BUF+SIZE-256); jump(X_BE,loop);
    mov(C,BUF+SIZE); op(X_SUB,C,xr(J)); mov(A,' '); x_put(&code,0xaaf3,2);
    /* Sentinel after the exact input plus a private 32-byte lookahead area. */
    write32(mem(BUF+SIZE),'\n');
}

/* Flatten recursive descent. The stack holds one parent address per open
   list, R9 the pending child/sibling link. One input byte admits at most
   one 16-byte node. All offsets are relative to the source. */
static void parse(void) {
    XLabel *loop=label(), *space=label(), *comment=label();
    XLabel *close=label(), *open=label(), *atom=label(), *quote=label();
    XLabel *advance=label(), *end=label(), *done=label();
    x_alu(&code,X_MOV,64,P,xr(X_SP),0);
    mov(I,0); mov(J,AST); mov(R8,0); mov(R9,AST+8); write32(mem(AST+8),0);
    lea(R11,xip(delimiter,0)); vec(XV_VPBROADCASTB,0,0,xip(newline,0));
    align_code(32); bind(loop);
    imm(X_CMP,I,SIZE); jump(X_AE,done);
    byte(A,at(BUF,I,1)); imm(X_CMP,A,32); jump(X_BE,space);
    imm(X_CMP,A,')'); jump(X_E,close); imm(X_CMP,A,';'); jump(X_E,comment);
    inc(R8); save(xm(R9,0),R8); imm(X_ADD,J,16);
    save(xm(J,0),I); x_imm(&code,X_MOV,64,xm(J,8),0);
    lea(R9,xm(J,12)); inc(I);
    imm(X_CMP,A,'('); jump(X_E,open); imm(X_CMP,A,'"'); jump(X_E,quote);
    bind(atom);
    byte(D,at(BUF,I,1)); x_imm(&code,X_CMP,8,xs(R11,D,1,0),0); jump(X_NE,end);
    inc(I); jump(X_JMP,atom);
    bind(end); save(xm(J,4),I); jump(X_JMP,loop);
    bind(space); inc(I); jump(X_JMP,loop);
    bind(open); push(J); lea(R9,xm(J,8)); jump(X_JMP,loop);
    bind(close);
    x_alu(&code,X_CMP,64,P,xr(X_SP),0); jump(X_E,fail);
    pop(D); inc(I); save(xm(D,4),I); lea(R9,xm(D,12)); jump(X_JMP,loop);
    bind(quote);
    imm(X_CMP,I,SIZE); jump(X_AE,fail);
    byte(D,at(BUF,I,1)); inc(I); imm(X_CMP,D,'"'); jump(X_E,end);
    imm(X_CMP,D,'\\'); jump(X_NE,quote); inc(I); jump(X_JMP,quote);
    bind(advance); imm(X_ADD,I,32);
    bind(comment);
    vec(XV_PCMPEQB,1,0,at(BUF,I,1)); vec(XV_PMOVMSKB,D,0,xr(1));
    test(D); jump(X_E,advance);
    x_form(&code,0x1bc,32,D,32,xr(D),-1,0,0); /* bsf */
    op(X_ADD,I,xr(D)); jump(X_JMP,space);
    bind(done);
    x_alu(&code,X_CMP,64,P,xr(X_SP),0); jump(X_NE,fail);
    save(mem(TMP),R8); x_simple(&code,X_VZEROUPPER);
}
static void parse_sum(void) {
    XLabel *loop=label(); load(B,mem(TMP)); copy(C,B); mov(I,AST+16); bind(loop);
    for (int offset=0;offset<=8;offset+=8) {
        x_alu(&code,X_MOV,64,A,xm(I,offset),0);
        x_shift(&code,X_ROL,64,xr(A),32); fold(A);
    }
    imm(X_ADD,I,16); dec(C); jump(X_NE,loop);
}
