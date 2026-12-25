/* One contiguous region for the raw formulas and verdict/model rows. The
   working set is reused between instances, not between search decisions. */
enum { VARS=200, LITS=2*VARS, CLAUSES=750, WORDS=CLAUSES*3, INSTANCES=8,
       ROW=4*(VARS+1), SAT_OUT=BUF+4*WORDS*INSTANCES,
       SAT_DUMP=(4*WORDS+ROW)*INSTANCES,
       VAL=BUF+81920, FREQ=VAL+448, PREF=FREQ+1664, TRAIL=PREF+832,
       CHOICE=TRAIL+832, OTHERS=CHOICE+1664,
       SAT_BYTES=OTHERS+4*WORDS-BUF };

static void sat_input(void) {
    XLabel *instance=label(), *model=label(), *retry=label();
    XLabel *valid=label(), *next=label();
    seed(5); mov(J,BUF); mov(P,0);
    bind(instance);
    mov(I,VAL); bind(model);
    random_word(); imm(X_AND,A,1); store(8,xm(I,0),A); inc(I);
    imm(X_CMP,I,VAL+VARS); near(X_NE,model);
    mov(C,LITS); mov(R9,CLAUSES);
    bind(retry);
    for (int k=0;k<3;++k) {
        random_word(); mov(D,0); x_unary(&code,X_DIV,64,xr(C)); copy(R13+k,D);
    }
    /* Literal pairs differing only in polarity refer to the same variable. */
    for (int k=0;k<3;++k) {
        copy(A,R13+k); op(X_XOR,A,xr(R13+(k+1)%3));
        imm(X_CMP,A,2); jump(X_B,retry);
    }
    for (int k=0;k<3;++k) {
        copy(A,R13+k); shr(A,1); byte(A,at(VAL,A,1)); op(X_XOR,A,xr(R13+k));
        imm(X_TEST,A,1); near(X_E,valid);
    }
    jump(X_JMP,retry);
    bind(valid);
    for (int k=0;k<3;++k) save(xm(J,k*4),R13+k);
    imm(X_ADD,J,12); dec(R9); jump(X_NE,retry);
    inc(P); imm(X_TEST,P,3); jump(X_NE,next);
    /* Every fourth instance rules out all eight assignments to x0..2. */
    for (int j=0;j<8;++j)
        for (int k=0;k<3;++k)
            write32(xm(J,4*(j*3+k-WORDS)),2*k+((j>>k)&1));
    bind(next);
    imm(X_CMP,P,INSTANCES); jump(X_NE,instance);
}

/* Convert each clause (a,b,c) into the three adjacency entries a:(b,c),
   b:(c,a), c:(a,b). Prefix sums and backwards fill preserve the reference
   solver's reverse occurrence order without chasing linked lists. */
static void sat_index(void) {
    XLabel *clear=label(), *count=label(), *prefix=label(), *fill=label();
    mov(I,FREQ); mov(J,VAL); mov(R9,OTHERS); mov(R10,TRAIL);
    x_imuli(&code,32,R8,mem(TMP),WORDS*4); imm(X_ADD,R8,BUF);
    mov(C,0); bind(clear);
    x_imm(&code,X_MOV,64,xs(I,C,4,0),0);
    x_imm(&code,X_MOV,16,xs(J,C,1,0),0);
    imm(X_ADD,C,2); imm(X_CMP,C,LITS); near(X_B,clear);
    mov(C,0); bind(count);
    load(A,xs(R8,C,4,0)); x_unary(&code,X_INC,32,xs(I,A,4,0));
    inc(C); imm(X_CMP,C,WORDS); near(X_B,count);
    mov(C,0); mov(A,0); bind(prefix);
    load(D,xs(I,C,4,0)); load(B,xs(I,C,4,4));
    mov(P,0); cmp(B,D); x_set(&code,X_A,xr(P)); op(X_ADD,P,xr(C));
    save(at(PREF,C,2),P);
    op(X_ADD,A,xr(D)); save(xs(I,C,4,0),A);
    op(X_ADD,A,xr(B)); save(xs(I,C,4,4),A);
    imm(X_ADD,C,2); imm(X_CMP,C,LITS); near(X_B,prefix);
    save(xm(I,4*LITS),A);
    mov(P,CLAUSES); bind(fill);
    for (int k=0;k<3;++k) load(R11+k,xm(R8,4*k));
    for (int k=0;k<3;++k) {
        int lit=R11+k;
        load(C,xs(I,lit,4,0)); dec(C); save(xs(I,lit,4,0),C);
        store(16,xs(R9,C,4,0),R11+(k+1)%3);
        store(16,xs(R9,C,4,2),R11+(k+2)%3);
    }
    imm(X_ADD,R8,12); dec(P); jump(X_NE,fill);
}

/* VAL[lit] is 0 if unknown, 1 if false, 4 if true. The trail holds the
   *lost* literals, exactly those whose adjacency lists need propagation. */
static void sat_assign(void) {
    x_imm(&code,X_MOV,8,xs(J,D,1,0),4);
    imm(X_XOR,D,1);
    x_imm(&code,X_MOV,8,xs(J,D,1,0),1);
    save(xs(R10,B,4,0),D); inc(B);
}

static void sat_search(void) {
    XLabel *scan=label(), *choose=label(), *decide=label(), *queue=label();
    XLabel *pair=label(), *progress=label(), *conflict=label(), *undo=label();
    XLabel *success=label(), *unsat=label();
    /* B: trail size, R14: queue cursor, R15: decision depth, P: variable*2. */
    mov(B,0); mov(R15,0); mov(P,0);
    bind(scan);
    imm(X_CMP,P,LITS); jump(X_AE,success);
    x_imm(&code,X_CMP,8,xs(J,P,1,0),0); near(X_E,choose);
    imm(X_ADD,P,2); near(X_JMP,scan);
    bind(choose); load(D,at(PREF,P,2));
    bind(decide);
    save(at(CHOICE,R15,8),D); save(at(CHOICE+4,R15,8),B); inc(R15);
    imm(X_AND,D,511); copy(R14,B); sat_assign();
    bind(queue);
    cmp(R14,B); jump(X_E,progress);
    load(A,xs(R10,R14,4,0)); inc(R14);
    load(R8,xs(I,A,4,0)); load(R11,xs(I,A,4,4));
    bind(pair);
    cmp(R8,R11); near(X_E,queue);
    x_extend(&code,0,32,C,16,xs(R9,R8,4,0));
    x_extend(&code,0,32,D,16,xs(R9,R8,4,2)); inc(R8);
    byte(A,xs(J,C,1,0)); byte(R12,xs(J,D,1,0));
    /* Sum 1 forces the unknown peer, 2 conflicts. All other sums need
       no action. Unsigned (sum-1)>1 also handles two unknowns. */
    op(X_ADD,A,xr(R12)); dec(A); imm(X_CMP,A,1); near(X_A,pair);
    near(X_E,conflict);
    test(R12); x_cmov(&code,X_NE,32,D,xr(C)); sat_assign();
    near(X_JMP,pair);
    bind(progress);
    load(P,at(CHOICE-8,R15,8)); imm(X_AND,P,510); imm(X_ADD,P,2);
    jump(X_JMP,scan);
    bind(conflict);
    test(R15); near(X_E,unsat); dec(R15);
    load(D,at(CHOICE,R15,8)); load(R14,at(CHOICE+4,R15,8));
    bind(undo);
    dec(B); load(A,xs(R10,B,4,0)); imm(X_AND,A,-2);
    x_imm(&code,X_MOV,16,xs(J,A,1,0),0);
    cmp(B,R14); near(X_NE,undo);
    /* Bit 9 marks a second attempt. Flip polarity once per decision. */
    imm(X_TEST,D,512); near(X_NE,conflict);
    imm(X_XOR,D,513); jump(X_JMP,decide);
    bind(unsat); mov(A,0); ret();
    bind(success); mov(A,1); ret();
}

static void sat_run(void) {
    XLabel *instance=label(), *solve=label(), *values=label(), *next=label(), *end=label();
    write32(mem(TMP),0); bind(instance);
    jump(X_CALL,solve);
    x_imuli(&code,32,I,mem(TMP),ROW); imm(X_ADD,I,SAT_OUT);
    save(xm(I,0),A); test(A); near(X_E,next);
    mov(C,0); bind(values);
    byte(A,xs(J,C,2,1)); shr(A,2); save(xs(I,C,4,4),A);
    inc(C); imm(X_CMP,C,VARS); near(X_B,values);
    bind(next);
    x_unary(&code,X_INC,32,mem(TMP)); x_imm(&code,X_CMP,32,mem(TMP),INSTANCES);
    jump(X_B,instance); jump(X_JMP,end);
    bind(solve); sat_index(); sat_search(); bind(end);
}

static void sat_sum(void) {
    XLabel *row=label(), *loop=label(), *next=label();
    mov(B,0); mov(I,SAT_OUT); bind(row);
    load(A,xm(I,0)); fold(A); test(A); near(X_E,next);
    mov(C,0); bind(loop);
    load(A,xs(I,C,4,4)); fold(A); inc(C); imm(X_CMP,C,VARS); near(X_B,loop);
    bind(next); imm(X_ADD,I,ROW); imm(X_CMP,I,BUF+SAT_DUMP); near(X_B,row);
}
