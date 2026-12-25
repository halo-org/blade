#include "hard.h"
#include <assert.h>
#include <string.h>

// Indexes select the trusted VC only. Neither search nor replay takes an
// expected verdict, a case index or a mutation bit.
static const char *const names[] = {
    "lomuto.left", "lomuto.right", "lomuto.bag", "lomuto.decrease", "hoare.left",
    "hoare.right", "hoare.bag", "hoare.progress", "swap.frame", "swap.alias",
    "sha.ror7", "sha.schedule", "sha.blocks", "sha.bit_length", "sha.be32",
    "sha.sigma1", "sha.digest_bytes", "sha.delimiter",
    "slab.alloc_count", "slab.free_count", "slab.double_free", "slab.first_free",
    "slab.commute", "slab.full", "slab.restore", "slab.pair_free_count",
    "elf.round_up", "elf.disjoint", "elf.congruent", "elf.phdr_cover",
    "elf.zero_fill", "elf.field_frame", "elf.page_end", "elf.section_product",
    "btree.split_left", "btree.split_right", "btree.left_separator", "btree.right_separator",
    "btree.merge", "btree.parent_insert", "btree.redistribute", "btree.node_offset",
    "ring.increment", "ring.distance", "ring.enqueue", "ring.decrement",
    "ring.non_power", "ring.not_full", "ring.linear_span", "ring.counter_wrap"
};
static const int faults[] = {
    0,1,2,3,4, 10,11,12,13, 18,19,20,21, 26,27,28,29, 34,35,36,38, 42,43,44,45
};
_Static_assert(sizeof names / sizeof *names == VALID && sizeof faults / sizeof *faults == MUTANTS,
               "complete hard suite");
static int original(int index) { return index < VALID ? index : faults[index-VALID]; }
const char *label(int index) { return names[original(index)]; }

static Forall rel(int a, int b, int lo, int hi, int offset, int delta) {
    return (Forall){lo,hi,{a,0},{b,offset},delta,false};
}
static void premise(Problem *p, Forall q) { p->rule[p->nr++] = q; }
static void sorted(Problem *p, int a, int lo, int hi) {
    premise(p,rel(a,a,lo,hi-1,1,0));
}
static void exchange(int *a, int i, int j, bool drop) {
    int t = a[i]; a[i] = a[j]; if (!drop) a[j] = t;
}
static void snapshot(Problem *p, int width) {
    *p = (Problem){.arrays=4,.width=width};
    for (int a=0; a<p->arrays; ++a) for (int i=0; i<width; ++i)
        p->cell[a][i] = 1+a*width+i;
}

// grammar/examples/quicksort.blade: split=5, cursor=11, last=15.
// Snapshot reads denote arbitrary integer keys, including duplicate values.
// Hoare uses the same exchange primitive but scans in opposite directions.
static void partition(Problem *p, int id, bool bug) {
    snapshot(p,16);
    int *a=p->cell[0], *out=p->cell[1], *pivot=p->cell[2];
    memcpy(out,a,16*sizeof(int));
    for (int i=1; i<16; ++i) pivot[i]=pivot[0];
    if (id<=2) {
        for (int i=0; i<16; ++i) pivot[i]=a[15];
        premise(p,rel(0,2,0,5,0,0));
        premise(p,rel(2,0,5,11,0,-1));
        premise(p,rel(0,2,11,12,0,0));
        exchange(out,5,11,bug && id!=0);
        if (id==0 && bug) out[5]=a[6];
        if (id==2) exchange(out,6,15,false);
        p->goal = id==0 ? rel(1,2,0,6,0,0) : rel(2,1,6,12,0,-1);
    } else {
        premise(p,rel(0,2,0,4,0,0));
        premise(p,rel(2,0,4,5,0,0));
        premise(p,rel(0,2,12,13,0,0));
        premise(p,rel(2,0,13,16,0,0));
        exchange(out,4,12-bug,false);
        p->goal = id==4 ? rel(1,2,0,5,0,0) : rel(2,1,12,16,0,0);
    }
    if (id==2 || id==6) {
        p->bag=true;
        p->goal=rel(0,1,0,16,0,0);
    }
}

// bench/blade/btree_ops.blade: degree 8, fifteen keys. Split promotes
// key[7] and moves [8,15) right. Merge and borrow are inverse operations.
static void tree(Problem *p, int id, bool bug) {
    snapshot(p,15);
    int *a=p->cell[0], *out=p->cell[1], *right=p->cell[2];
    if (id<=37) {
        sorted(p,0,0,15);
        for (int i=0; i<7; ++i) out[i]=a[i+(id==35 ? 8 : 0)];
        if (id==34 && bug) exchange(out,5,6,false);
        if (id==35 && bug) out[6]=a[12];
        p->goal=rel(1,1,0,6,1,0);
        if (id==36) {
            p->rule[0].hi=7;
            p->goal=rel(0,0,0,1,7,-bug); // Equal keys preclude strict order.
        }
        if (id==37) {
            p->rule[0].lo=7;
            p->goal=rel(0,0,7,8,7,0);
        }
    } else if (id==38) {
        sorted(p,0,0,7); sorted(p,2,0,7);
        premise(p,rel(0,3,6,7,-6,0));
        premise(p,rel(3,2,0,1,0,0));
        for (int i=0; i<7; ++i) { out[i]=a[i]; out[i+8]=right[i]; }
        out[7]=p->cell[3][bug];
        p->goal=rel(1,1,0,14,1,0);
    } else if (id==39) {
        sorted(p,0,0,14);
        premise(p,rel(0,2,5,6,2,0));
        premise(p,rel(2,0,7,8,-1,0));
        for (int i=0; i<15; ++i) out[i]=i==6 ? right[7] : a[i-(i>6)];
        p->goal=rel(1,1,0,14,1,0);
    } else {
        // Snapshot order [left keys, separator, right keys]. Rotate the
        // donor's last key through the parent into the receiving sibling.
        memcpy(out,a,15*sizeof(int));
        exchange(out,6,7,false); exchange(out,7,8,false);
        p->bag=true;
        p->goal=rel(0,1,0,15,0,0);
    }
}

static Word sub(VC *v, Word a, Word b) {
    Word neg=bxor(v,b,literal(b.width,UINT64_MAX));
    return add(v,a,add(v,neg,literal(b.width,1)));
}
static Word inc(VC *v, Word x, int k) { return add(v,x,literal(x.width,k)); }
static void require(VC *v, int goal) { assume(v,-goal); }
static void lemma(VC *v, BV bv) {
    Word x=bits(v,bv.w), y=bits(v,bv.w);
    require(v,predicate(v,bv,x,y));
}

static void sort(VC *v, int id, bool bug) {
    if (id==3 || id==7) {
        Word l=bits(v,12), h=bits(v,12);
        range(v,h,1,1024);
        assume(v,-ule(v,h,l));
        if (id==3) {
            Word right=sub(v,h,inc(v,l,!bug));
            require(v,-ule(v,h,right));
        } else {
            Word span=sub(v,h,l);
            Word next=sub(v,h,inc(v,l,1));
            require(v,-ule(v,inc(v,span,1),next));
        }
        return;
    }
    int x=fresh(v), y=fresh(v), i=fresh(v);
    Array a=array(1);
    int left=select_at(v,&a,x), right=select_at(v,&a,y);
    Array b=store(&a,x,right), c=store(&b,y,left);
    if (id==8) {
        assume(v,-equal(v,i,x)); assume(v,-equal(v,i,y));
        int original=select_at(v,&a,i), current=select_at(v,&c,i);
        require(v,equal(v,original,current));
    } else {
        assume(v,equal(v,x,y));
        require(v,equal(v,select_at(v,&c,x),right));
    }
}

// SHA-256 functional correctness obligations from grammar/examples/sha256
// and proto/std_core/sha256: index arithmetic, not digest security claims.
static void sha(VC *v, int id, bool bug) {
    if (id==10) {
        lemma(v,(BV){32,6,{{0,UINT32_MAX},{0,0}},
            {{X,0,0,0},{SHL,0,0,25-bug},{SHR,0,0,7},{OR,1,2,0},{ROL,0,0,25},{EQ,3,4,0}}});
    } else if (id==11) {
        Word i=bits(v,8); range(v,i,16,63);
        int taps[]={16+bug,15,7,2}, all=1;
        for (int j=0; j<4; ++j) {
            Word prev=inc(v,i,-taps[j]);
            all=both(v,all,-ule(v,i,prev));
        }
        require(v,all);
    } else if (id==12) {
        Word n=bits(v,18); range(v,n,0,65536);
        Word end=band(v,inc(v,n,72-bug),literal(18,~UINT64_C(63)));
        Word spare=sub(v,end,n);
        int lo=ule(v,literal(18,9),spare), hi=ule(v,spare,literal(18,72));
        require(v,both(v,lo,hi));
    } else if (id==13) {
        Word n=bits(v,64); range(v,n,0,(UINT64_C(1)<<61)-1+bug);
        require(v,same(v,n,shift(shift(n,3),-3)));
    } else if (id==14) {
        lemma(v,(BV){64,7,{{0,15},{0,3}},
            {{X,0,0,0},{Y,0,0,0},{LITERAL,0,0,4},{MUL,0,2,0},{ADD,3,1,0},
             {LITERAL,0,0,64},{ULT,4,5,0}}});
    } else if (id==15) {
        Word x=bits(v,32), sigma=literal(32,0), spec=literal(32,0);
        int counts[]={6,11,25};
        for (int j=0; j<3; ++j) {
            int k=counts[j];
            Word split=bor(v,shift(x,-k),shift(x,32-k));
            sigma=bxor(v,sigma,split);
            for (int i=0; i<32; ++i) spec.bit[i]=parity(v,spec.bit[i],x.bit[(i+counts[2-j])%32]);
        }
        require(v,same(v,sigma,spec));
    } else if (id==16) {
        Word i=bits(v,8); range(v,i,0,31);
        Word word=shift(i,-2), residue=band(v,i,literal(8,3));
        int bound=ule(v,word,literal(8,7));
        int rebuilt=same(v,add(v,shift(word,2),residue),i);
        require(v,both(v,bound,rebuilt));
    } else {
        Word n=bits(v,64), tail=band(v,n,literal(64,63));
        int fits=ule(v,tail,literal(64,55));
        int one=ule(v,inc(v,tail,9),literal(64,64));
        require(v,-parity(v,fits,one));
    }
}

static void occupancy(Population *p, int id, bool bug) {
    p->n=id==25 ? 63 : 64;
    for (unsigned i=0; i<p->n; ++i) {
        uint64_t bit=UINT64_C(1)<<i;
        uint64_t next=UINT64_C(1)<<((i+1)%64);
        if (id==18) p->cases[i]=(Effect){bit,0,bug ? next : bit,0,1};
        if (id==19) p->cases[i]=(Effect){0,bit,0,bug ? bit|next : bit,-1};
        if (id==25) p->cases[i]=(Effect){0,bit|next,0,bit|next,-2};
    }
}

static Word page_mask(VC *v, Word page) {
    Word mask=literal(64,0);
    for (int i=0; i<64; ++i) mask.bit[i]=same(v,page,literal(6,i));
    return mask;
}
static Word invert(VC *v, Word x) { return bxor(v,x,literal(x.width,UINT64_MAX)); }

// grammar/examples/slab.blade: all pages and all occupancy patterns. The
// least zero-bit mask equals (~used & (used+1)), including full-map wrap.
static void slab(VC *v, int id, bool bug) {
    Word used=bits(v,64), zero=literal(64,0);
    if (id==21 || id==23) {
        Word freebits=invert(v,used);
        Word pick=band(v,freebits,inc(v,used,1+bug));
        int full=same(v,used,literal(64,UINT64_MAX));
        int empty=same(v,pick,zero);
        if (id==23) require(v,-parity(v,full,empty));
        else {
            assume(v,-full);
            Word other=band(v,pick,inc(v,pick,-1));
            int single=same(v,other,zero);
            int vacant=same(v,band(v,pick,used),zero);
            Word lower=band(v,inc(v,pick,-1),freebits);
            int first=same(v,lower,zero);
            require(v,both(v,-empty,both(v,single,both(v,vacant,first))));
        }
        return;
    }
    Word i=bits(v,6), bit=page_mask(v,i);
    if (id==20) {
        assume(v,same(v,band(v,used,bit),bit));
        Word clear=bug ? page_mask(v,inc(v,i,1)) : bit;
        Word after=band(v,used,invert(v,clear));
        require(v,same(v,band(v,after,bit),zero));
    } else if (id==22) {
        Word j=bits(v,6);
        assume(v,-same(v,i,j));
        Word clear=invert(v,page_mask(v,j));
        Word a=band(v,bor(v,used,bit),clear);
        Word b=bor(v,band(v,used,clear),bit);
        require(v,same(v,a,b));
    } else {
        assume(v,same(v,band(v,used,bit),zero));
        Word after=bor(v,used,bit);
        require(v,same(v,band(v,after,invert(v,bit)),used));
    }
}

static Word align_up(VC *v, Word x) {
    return band(v,inc(v,x,4095),literal(x.width,~UINT64_C(4095)));
}
static Word times56(VC *v, Word x) { return sub(v,shift(x,6),shift(x,3)); }

// grammar/examples/elf64.blade: 64-byte ELF64 header, 56-byte program
// headers. Segment offsets and virtual addresses use a 4 KiB page size.
static void elf(VC *v, int id, bool bug) {
    if (id==26) {
        lemma(v,(BV){64,6,{{0,UINT64_MAX-4095},{0,0}},
            {{X,0,0,0},{LITERAL,0,0,4095-bug},{ADD,0,1,0},{LITERAL,0,0,~UINT64_C(4095)},
             {AND,2,3,0},{ULE,0,4,0}}});
    } else if (id==27) {
        Word base=bits(v,32), file=bits(v,32), memory=bits(v,32);
        range(v,base,0,1<<24); range(v,memory,1,1<<20);
        assume(v,ule(v,file,memory));
        Word next=align_up(v,add(v,base,bug ? file : memory));
        require(v,ule(v,add(v,base,memory),next));
    } else if (id==28) {
        Word page=bits(v,64), offset=bits(v,64);
        assume(v,same(v,band(v,page,literal(64,4095)),literal(64,0)));
        Word address=add(v,page,inc(v,offset,bug*8));
        Word mask=literal(64,4095);
        Word a=band(v,address,mask), b=band(v,offset,mask);
        require(v,same(v,a,b));
    } else if (id==29) {
        Word count=bits(v,16), index=bits(v,16);
        range(v,count,1,128); assume(v,-ule(v,count,index));
        Word end=inc(v,times56(v,index),64+56);
        Word table=inc(v,times56(v,count),64);
        if (bug) table=sub(v,table,count);
        require(v,ule(v,end,table));
    } else if (id==30) {
        lemma(v,(BV){64,5,{{0,UINT64_MAX},{0,UINT64_MAX}},
            {{X,0,0,0},{Y,0,0,0},{SUB,0,1,0},{ADD,2,1,0},{EQ,3,0,0}}});
    } else if (id==31) {
        int base=integer(v), end=integer(v), field[5], complete=1;
        assume(v,le(v,base,end,-64));
        for (int i=0; i<5; ++i) {
            field[i]=integer(v);
            int prev=i ? field[i-1] : base, size=i ? 2 : 54;
            assume(v,le(v,field[i],prev,size));
            assume(v,le(v,prev,field[i],-size));
            complete=both(v,complete,le(v,field[i],end,-2));
            for (int j=0; j<i; ++j)
                complete=both(v,complete,le(v,field[j],field[i],-2));
        }
        require(v,complete);
    } else if (id==32) {
        Word address=bits(v,64); range(v,address,0,UINT64_MAX-4096);
        Word low=band(v,address,literal(64,~UINT64_C(4095)));
        require(v,-ule(v,inc(v,low,4096),address));
    } else {
        lemma(v,(BV){64,7,{{0,65535},{1,4096}},
            {{X,0,0,0},{Y,0,0,0},{MUL,0,1,0},{LITERAL,0,0,64},{ADD,2,3,0},
             {LITERAL,0,0,268435456},{ULT,4,5,0}}});
    }
}

static Word wrap(VC *v, Word x) { return band(v,x,literal(x.width,1023)); }

static void ring(VC *v, int id, bool bug) {
    if (id==49) {
        // The unsigned update law holds even without a capacity bound:
        // (producer + 1) - consumer = (producer - consumer) + 1 mod 2^64.
        lemma(v,(BV){64,8,{{0,UINT64_MAX},{0,UINT64_MAX}},
            {{X,0,0,0},{Y,0,0,0},{LITERAL,0,0,1},{ADD,0,2,0},{SUB,3,1,0},
             {SUB,0,1,0},{ADD,5,2,0},{EQ,4,6,0}}});
        return;
    }
    Word head=bits(v,16), tail=bits(v,16), zero=literal(16,0), last=literal(16,1023);
    range(v,head,0,1023); range(v,tail,0,1023);
    if (id==42 || id==45) {
        bool forward=id==42;
        Word end=forward ? last : zero;
        Word limit=forward ? zero : last;
        int edge=same(v,head,inc(v,end,bug ? (forward ? -1 : 1) : 0));
        Word next=inc(v,head,forward ? 1 : -1), masked=wrap(v,next);
        int a=same(v,masked,limit), b=same(v,masked,next);
        int yes=both(v,edge,a), no=both(v,-edge,b);
        require(v,either(v,yes,no));
    } else if (id==43) {
        Word dist=band(v,sub(v,tail,head),literal(16,1023+bug));
        require(v,same(v,wrap(v,add(v,head,dist)),tail));
    } else if (id==44) {
        Word count=bits(v,16); range(v,count,1,1024);
        Word old=wrap(v,sub(v,tail,head)), total=add(v,old,count);
        assume(v,ule(v,total,literal(16,1023+bug)));
        Word next=wrap(v,add(v,tail,count));
        require(v,same(v,wrap(v,sub(v,next,head)),total));
    } else if (id==46) {
        range(v,head,0,1008); range(v,tail,0,1008);
        Word raw=add(v,head,tail), reduced=inc(v,raw,-1009);
        int overflow=ule(v,literal(16,1009),raw);
        require(v,either(v,-overflow,ule(v,reduced,literal(16,1008))));
    } else if (id==47) {
        Word dist=wrap(v,sub(v,tail,head));
        assume(v,-same(v,dist,last));
        require(v,-same(v,head,wrap(v,inc(v,tail,1))));
    } else if (id==48) {
        Word cap=literal(16,1024);
        assume(v,ule(v,tail,sub(v,cap,head)));
        require(v,ule(v,add(v,head,tail),cap));
    }
}

void build(Goal *g, int index) {
    assert(index>=0 && index<TOTAL);
    int id=original(index);
    bool bug=index>=VALID;
    if (id<=6 && id!=3) {
        g->tag=QUANTIFIED; partition(&g->quant,id,bug);
    } else if (id>=34 && id<=40) {
        g->tag=QUANTIFIED; tree(&g->quant,id,bug);
    } else if (id==18 || id==19 || id==25) {
        g->tag=COUNT; occupancy(&g->pop,id,bug);
    } else {
        g->tag=GROUND;
        VC *v=&g->vc;
        init(v);
        if (id<10) sort(v,id,bug);
        else if (id<18) sha(v,id,bug);
        else if (id<26) slab(v,id,bug);
        else if (id<34) elf(v,id,bug);
        else if (id==41) {
            // Node layout 128, key[k] at 4+4*k. Last permitted node is 71430.
            lemma(v,(BV){64,10,{{0,71430},{0,14}},
                {{X,0,0,0},{Y,0,0,0},{LITERAL,0,0,128},{MUL,0,2,0},
                 {LITERAL,0,0,4},{MUL,1,4,0},{ADD,3,5,0},{ADD,6,4,0},
                 {LITERAL,0,0,71431*128},{ULT,7,8,0}}});
        } else ring(v,id,bug);
    }
}
