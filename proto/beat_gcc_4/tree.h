/* 128-byte node: n at +0, 15 ordered u32 keys at +4, 16 children at +64.
   Children are compressed low addresses, not host pointers. R12 is the
   operation cursor, R13 the root, R14 the monotone arena frontier. */
enum { KEYS=500000, SPAN=KEYS*4, INSERT=BUF, QUERY=BUF+SPAN,
       REMOVE=BUF+2*SPAN, FOUND=BUF+3*SPAN, POOL=BUF+4*SPAN,
       NODES=KEYS/7+3, TREE_BYTES=4*SPAN+NODES*128 };

static void tree_input(void) {
    seed(4);
    for (int base=INSERT;base<=REMOVE;base+=SPAN) {
        XLabel *loop=label(); mov(C,1); bind(loop);
        random_word(); mov(D,0); x_unary(&code,X_DIV,64,xr(C));
        load(A,at(base,D,4)); save(at(base-4,C,4),A); save(at(base,D,4),C);
        inc(C); imm(X_CMP,C,KEYS+1); jump(X_NE,loop);
    }
}

static void alloc_node(int dst) {
    /* Each split adds a node holding at least seven keys. No allocation
       in deletion; at most one root plus floor(KEYS/7) other live nodes. */
    copy(dst,R14);
    for (int k=0;k<128;k+=32) vec(XV_MOVDQA_ST,0,0,xm(dst,k));
    imm(X_ADD,R14,128);
}

#ifndef SEARCH
#define SEARCH 1
#endif
/* Lower bound: J=node, I=target -> C=slot. SEARCH=0 is the fully unrolled
   four-stage CMOV search. SEARCH=1 fuses the lower stages using packed
   comparisons. BZHI zeros inactive positions (including child[0]); all
   keys in these permutations fit in signed 32 bits. */
static void slot(void) {
    mov(C,0);
    for (int step=8;step>=(SEARCH ? 8 : 1);step/=2) {
        lea(A,xm(C,step));
        op(X_CMP,A,xm(J,0)); x_cmov(&code,X_A,32,A,xr(C));
        op(X_CMP,I,xs(J,C,4,4*step)); x_cmov(&code,X_A,32,C,xr(A));
    }
    if (SEARCH) {
        load(D,xm(J,0)); op(X_SUB,D,xr(C));
        x_movd(&code,1,32,1,xr(I),0); vec(XV_VPBROADCASTD,1,0,xr(1));
        vec(XV_PCMPGTD,2,1,xs(J,C,4,4)); vec(XV_MOVMSKPS,A,0,xr(2));
        x_form(&code,0x2f5,32,A,32,xr(A),D,0,0); /* bzhi */
        x_form(&code,0x9b8,32,A,32,xr(A),-1,0,0); /* popcnt */
        op(X_ADD,C,xr(A));
    }
}

/* Promote key 7 of full child C of J. Preserve J, C, I. */
static void split_child(void) {
    XLabel *shift=label(), *done=label();
    load(R8,xs(J,C,4,64)); alloc_node(R9);
    vec(XV_MOVDQA,1,0,xm(R8,32)); vec(XV_MOVDQA_ST,1,0,xm(R9,0));
    vec(XV_MOVDQA,1,0,xm(R8,96)); vec(XV_MOVDQA_ST,1,0,xm(R9,64));
    write32(xm(R8,0),7); write32(xm(R9,0),7);
    load(D,xm(J,0)); cmp(D,C); jump(X_BE,done);
    bind(shift);
    load(A,xs(J,D,4,0)); save(xs(J,D,4,4),A);
    load(A,xs(J,D,4,64)); save(xs(J,D,4,68),A);
    dec(D); cmp(D,C); jump(X_NE,shift);
    bind(done);
    load(A,xm(R8,32)); save(xs(J,C,4,4),A); save(xs(J,C,4,68),R9);
    x_unary(&code,X_INC,32,xm(J,0)); ret();
}

static void insert_all(XLabel *split) {
    XLabel *outer=label(), *root=label(), *descend=label(), *leaf=label();
    XLabel *choose=label(), *shift=label(), *store=label();
    mov(R12,INSERT); bind(outer); load(I,xm(R12,0));
    x_imm(&code,X_CMP,32,xm(R13,0),15); jump(X_NE,root);
    alloc_node(J); save(xm(J,64),R13); copy(R13,J); mov(C,0); jump(X_CALL,split);
    bind(root); copy(J,R13);
    bind(descend);
    x_imm(&code,X_CMP,32,xm(J,64),0); jump(X_E,leaf);
    slot(); load(R8,xs(J,C,4,64));
    x_imm(&code,X_CMP,32,xm(R8,0),15); jump(X_NE,choose);
    jump(X_CALL,split); op(X_CMP,I,xs(J,C,4,4)); jump(X_B,choose); inc(C);
    bind(choose); load(J,xs(J,C,4,64)); jump(X_JMP,descend);
    bind(leaf); load(C,xm(J,0)); x_unary(&code,X_INC,32,xm(J,0));
    bind(shift); test(C); jump(X_E,store);
    load(A,xs(J,C,4,0)); cmp(A,I); jump(X_BE,store);
    save(xs(J,C,4,4),A); dec(C); jump(X_JMP,shift);
    bind(store); save(xs(J,C,4,4),I);
    imm(X_ADD,R12,4); imm(X_CMP,R12,INSERT+SPAN); jump(X_NE,outer);
}

static void query_all(void) {
    XLabel *outer=label(), *descend=label(), *miss=label(), *found=label();
    mov(R12,QUERY); bind(outer); load(I,xm(R12,0)); copy(J,R13);
    bind(descend); slot();
    op(X_CMP,C,xm(J,0)); jump(X_AE,miss);
    load(D,xs(J,C,4,4)); cmp(D,I); jump(X_E,found);
    bind(miss); load(J,xs(J,C,4,64)); test(J); jump(X_NE,descend); mov(D,0);
    bind(found); save(xm(R12,FOUND-QUERY),D);
    imm(X_ADD,R12,4); imm(X_CMP,R12,QUERY+SPAN); jump(X_NE,outer);
}

/* Repair an underfull child by rotating a key through the parent, or
   merging with a sibling and removing one parent separator. */
static void repair(void) {
    XLabel *pair=label(), *right=label(), *merge=label(), *move=label();
    XLabel *shift=label(), *done=label();
    op(X_CMP,C,xm(J,0)); jump(X_NE,pair); dec(C);
    bind(pair);
    load(R8,xs(J,C,4,64)); load(R9,xs(J,C,4,68));
    load(B,xm(R8,0)); load(P,xm(R9,0)); load(R10,xs(J,C,4,4));
    imm(X_CMP,B,7); jump(X_BE,right);
    /* Right sibling has exactly six keys, seven child links. */
    vec(XV_MOVDQU,1,0,xm(R9,4)); vec(XV_MOVDQU_ST,1,0,xm(R9,8));
    vec(XV_MOVDQA,1,0,xm(R9,64)); vec(XV_MOVDQU_ST,1,0,xm(R9,68));
    load(A,xs(R8,B,4,64)); save(xm(R9,64),A); save(xm(R9,4),R10);
    load(A,xs(R8,B,4,0)); save(xs(J,C,4,4),A);
    dec(B); save(xm(R8,0),B); write32(xm(R9,0),7); ret();
    bind(right); imm(X_CMP,P,7); jump(X_BE,merge);
    save(xm(R8,28),R10); write32(xm(R8,0),7);
    load(A,xm(R9,64)); save(xm(R8,92),A);
    load(A,xm(R9,4)); save(xs(J,C,4,4),A);
    mov(D,1); bind(move);
    load(A,xs(R9,D,4,4)); save(xs(R9,D,4,0),A);
    load(A,xs(R9,D,4,64)); save(xs(R9,D,4,60),A);
    inc(D); cmp(D,P); jump(X_B,move);
    load(A,xs(R9,D,4,64)); save(xs(R9,D,4,60),A);
    dec(P); save(xm(R9,0),P); ret();
    bind(merge);
    /* Counts are (6,7) or (7,6). Copy separator + up to seven keys in
       one vector by replacing b.n, then eight child pointers. */
    save(xm(R9,0),R10);
    vec(XV_MOVDQA,1,0,xm(R9,0)); vec(XV_MOVDQU_ST,1,0,xs(R8,B,4,4));
    vec(XV_MOVDQA,1,0,xm(R9,64)); vec(XV_MOVDQU_ST,1,0,xs(R8,B,4,68));
    write32(xm(R8,0),14);
    load(D,xm(J,0)); dec(D); save(xm(J,0),D); cmp(C,D); jump(X_AE,done);
    bind(shift);
    load(A,xs(J,C,4,8)); save(xs(J,C,4,4),A);
    load(A,xs(J,C,4,72)); save(xs(J,C,4,68),A);
    inc(C); cmp(C,D); jump(X_B,shift);
    bind(done); ret();
}

static void erase_one(XLabel *erase) {
    XLabel *inner=label(), *shift=label(), *done=label(), *recurse=label();
    XLabel *pred=label(), *replace=label(), *balanced=label();
    bind(erase); slot();
    x_imm(&code,X_CMP,32,xm(J,64),0); jump(X_NE,inner);
    load(D,xm(J,0)); cmp(C,D); jump(X_AE,fail);
    op(X_CMP,I,xs(J,C,4,4)); jump(X_NE,fail);
    dec(D); cmp(C,D); jump(X_E,done);
    bind(shift); load(A,xs(J,C,4,8)); save(xs(J,C,4,4),A);
    inc(C); cmp(C,D); jump(X_NE,shift);
    bind(done); save(xm(J,0),D); ret();
    bind(inner); load(R8,xs(J,C,4,64));
    op(X_CMP,C,xm(J,0)); jump(X_AE,recurse);
    op(X_CMP,I,xs(J,C,4,4)); jump(X_NE,recurse);
    copy(R9,R8); bind(pred); load(D,xm(R9,0));
    x_imm(&code,X_CMP,32,xm(R9,64),0); jump(X_E,replace);
    load(R9,xs(R9,D,4,64)); jump(X_JMP,pred);
    bind(replace); load(I,xs(R9,D,4,0)); save(xs(J,C,4,4),I);
    bind(recurse); push(J); push(C); push(R8); copy(J,R8); jump(X_CALL,erase);
    pop(R8); pop(C); pop(J);
    x_imm(&code,X_CMP,32,xm(R8,0),7); jump(X_AE,balanced);
    repair(); bind(balanced); ret();
}

static void tree(void) {
    XLabel *erase=label(), *split=label(), *loop=label(), *next=label();
    vec(XV_PXOR,0,0,xr(0)); mov(R14,POOL); alloc_node(R13);
    insert_all(split); query_all();
    mov(R12,REMOVE); bind(loop); load(I,xm(R12,0)); copy(J,R13); jump(X_CALL,erase);
    x_imm(&code,X_CMP,32,xm(R13,0),0); jump(X_NE,next); load(R13,xm(R13,64));
    bind(next); imm(X_ADD,R12,4); imm(X_CMP,R12,REMOVE+SPAN); jump(X_NE,loop);
    x_simple(&code,X_VZEROUPPER); ret();
    bind(split); split_child(); erase_one(erase);
}

static void tree_sum(void) {
    XLabel *loop=label(); test(R13); jump(X_NE,fail);
    mov(B,0); mov(I,FOUND); bind(loop);
    load(A,xm(I,0)); op(X_CMP,A,xm(I,QUERY-FOUND)); jump(X_NE,fail); fold(A);
    imm(X_ADD,I,4); imm(X_CMP,I,FOUND+SPAN); jump(X_NE,loop);
}
