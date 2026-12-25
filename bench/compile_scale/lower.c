#include "scale.h"
#include <setjmp.h>

/* A deliberately closed Dev subset. Consume the predictive parser's
   preorder directly; unsupported S1 forms are errors, never skipped. */
typedef uint32_t Id;
typedef struct { Id name; unsigned value; } Binding;
static struct {
    const Tree *tree;
    Id at, record, fields[2], samples, cfg, sum;
    Binding env[VALUES];
    unsigned locals;
    Kernel *f;
    jmp_buf reject;
} ctx;
static Id global[32768];
#define N(i) (ctx.tree->nodes[(i)])
#define REQUIRE(test) do { if (!(test)) longjmp(ctx.reject,1); } while (0)

static Id take(enum Token token) {
    REQUIRE(ctx.at<ctx.tree->count && N(ctx.at).rule==token);
    return ctx.at++;
}
static void close_node(Id i) { REQUIRE(ctx.at==N(i).end); }
static const char *text(Id i) { return ctx.tree->src+N(i).pos; }
static int same(Id i, Id j) {
    return N(i).len==N(j).len && !memcmp(text(i),text(j),N(i).len);
}
static int word(Id i, const char *s) {
    return N(i).len==strlen(s) && !memcmp(text(i),s,N(i).len);
}
static void u32(void) { REQUIRE(word(take(NAME),"u32")); }
static uint32_t literal(void) {
    Id id=take(INTEGER);
    const char *s=text(id);
    uint64_t v=0;
    for (unsigned i=0; i<N(id).len; ++i) {
        REQUIRE(s[i]>='0' && s[i]<='9');
        v=v*10+(s[i]-'0');
        REQUIRE(v<=UINT32_MAX);
    }
    return (uint32_t)v;
}
static void unique(Id name) {
    unsigned h=2166136261u;
    for (unsigned i=0; i<N(name).len; ++i) h=(h^(uint8_t)text(name)[i])*16777619u;
    for (h&=32767; global[h]; h=(h+1)&32767) REQUIRE(!same(global[h],name));
    global[h]=name;
}

static unsigned node(unsigned op, unsigned a, unsigned b, uint32_t imm) {
    Kernel *f=ctx.f;
    unsigned v=f->count++;
    REQUIRE(v<VALUES);
    f->op[v]=(uint8_t)op;
    f->a[v]=(uint8_t)a;
    f->b[v]=(uint8_t)b;
    f->imm[v]=imm;
    return v;
}

static void bind(Id id, unsigned value) {
    REQUIRE(ctx.locals<VALUES && !same(id,ctx.samples) && !same(id,ctx.cfg));
    for (unsigned i=0; i<ctx.locals; ++i) REQUIRE(!same(id,ctx.env[i].name));
    ctx.env[ctx.locals++]=(Binding){id,value};
}

static unsigned field(void) {
    Id start=take(FIELD);
    REQUIRE(same(take(NAME),ctx.cfg));
    Id id=take(NAME);
    close_node(start);
    if (same(id,ctx.fields[0])) return 0;
    REQUIRE(same(id,ctx.fields[1]));
    return 1;
}

/* Scalar expressions are checked against u32. Arrays and shared refs
   cannot be moved or copied into scalar slots, nor can the accumulator
   escape the single recurrence that the induction solver summarizes. */
static unsigned expr(void) {
    REQUIRE(ctx.at<ctx.tree->count);
    unsigned op;
    switch (N(ctx.at).rule) {
    case INTEGER: return node(M_CONST,0,0,literal());
    case FIELD: return node(M_FIELD,0,0,field());
    case NAME: {
        Id id=take(NAME);
        for (unsigned i=ctx.locals; i--;) {
            if (same(id,ctx.env[i].name)) {
                REQUIRE(ctx.env[i].name!=ctx.sum);
                return ctx.env[i].value;
            }
        }
        longjmp(ctx.reject,1);
    }
    case AT: {
        Id start=take(AT);
        REQUIRE(same(take(NAME),ctx.samples));
        unsigned index=expr();
        close_node(start);
        return node(M_AT,index,0,0);
    }
    case ADD: op=M_ADD; break;
    case MUL: op=M_MUL; break;
    case BAND: op=M_MASK; break;
    case XOR: op=M_XOR; break;
    default: longjmp(ctx.reject,1);
    }
    Id start=ctx.at++;
    unsigned a=expr();
    unsigned b=expr();
    close_node(start);
    return node(op,a,b,0);
}

static void bindings(Id body) {
    while (ctx.at<N(body).end && N(ctx.at).rule==LET) {
        Id decl=take(LET), name=take(NAME);
        unsigned v=expr();
        bind(name,v);
        close_node(decl);
    }
}

static void record(void) {
    Id type=take(STRUCT);
    ctx.record=take(NAME);
    unique(ctx.record);
    Id layout=take(LAYOUT);
    REQUIRE(literal()==8 && literal()==4);
    close_node(layout);
    for (unsigned i=0; i<2; ++i) {
        Id field_id=take(HEAD);
        ctx.fields[i]=field_id;
        u32();
        REQUIRE(literal()==i*4);
        close_node(field_id);
    }
    REQUIRE(!same(ctx.fields[0],ctx.fields[1]));
    close_node(type);
}

static int signature(Kernel *f) {
    Id params=take(PARAMS);
    ctx.samples=take(HEAD);
    Id array=take(ARRAY);
    u32();
    f->length=literal();
    REQUIRE(f->length && f->length<=SAMPLES);
    close_node(array);
    close_node(ctx.samples);
    ctx.cfg=take(HEAD);
    Id ref=take(REF);
    REQUIRE(!same(ctx.cfg,ctx.samples) && same(take(NAME),ctx.record));
    close_node(ref);
    close_node(ctx.cfg);
    close_node(params);
    u32();
    Id uses=take(USES), permission=take(HEAD);
    int write=word(permission,"write");
    REQUIRE((write || word(permission,"read")) && same(take(NAME),ctx.samples));
    close_node(permission);
    Id read=take(HEAD);
    REQUIRE(word(read,"read") && same(take(NAME),ctx.cfg));
    close_node(read);
    close_node(uses);
    return write;
}

static void spec(Kernel *f) {
    Id bounds=take(BOUNDS);
    take(STACK); f->stack=literal();
    take(HEAP); f->heap=literal();
    take(STEPS); f->steps=literal();
    close_node(bounds);
    Id contract=take(SPEC), requires=take(REQUIRES);
    for (unsigned i=0; i<2; ++i) {
        Id le=take(LE);
        REQUIRE(field()==i);
        f->limit[i]=literal();
        close_node(le);
    }
    close_node(requires);
    Id ensures=take(ENSURES), le=take(LE);
    REQUIRE(word(take(NAME),"result"));
    f->post=literal();
    close_node(le);
    close_node(ensures);
    close_node(contract);
}

static void kernel(Kernel *f) {
    ctx.f=f;
    ctx.locals=ctx.sum=f->count=0;
    Id fn=take(FN);
    f->name=take(NAME);
    unique(f->name);
    int write=signature(f);
    spec(f);
    Id body=take(BODY);
    bindings(body);
    Id var=take(VAR);
    ctx.sum=take(NAME);
    u32();
    unsigned acc=node(M_INIT,0,0,literal());
    bind(ctx.sum,acc);
    close_node(var);
    Id loop=take(FOR), index=take(NAME);
    REQUIRE(literal()==0);
    f->trips=literal();
    f->loop=node(M_FOR,0,0,0);
    bind(index,f->loop);
    Id inv=take(INVARIANT);
    take(LE);
    REQUIRE(same(take(NAME),index));
    f->invariant=literal();
    close_node(inv);
    Id dec=take(DECREASES);
    take(SUB);
    f->decreases=literal();
    REQUIRE(same(take(NAME),index));
    close_node(dec);
    Id inner=take(BODY);
    bindings(inner);
    if (ctx.at<N(inner).end && N(ctx.at).rule==PUT) {
        Id put=take(PUT);
        REQUIRE(write && same(take(NAME),ctx.samples));
        unsigned at=expr();
        unsigned value=expr();
        node(M_PUT,at,value,0);
        close_node(put);
    }
    Id update=take(SET);
    REQUIRE(same(take(NAME),ctx.sum));
    take(ADD);
    REQUIRE(same(take(NAME),ctx.sum));
    node(M_ACCUM,acc,expr(),0);
    close_node(update);
    f->end=node(M_END,f->loop,0,0);
    close_node(inner);
    close_node(loop);
    Id ret=take(RETURN);
    REQUIRE(same(take(NAME),ctx.sum));
    node(M_RET,acc,0,0);
    close_node(ret);
    close_node(body);
    close_node(fn);
}

int lower(const Tree *tree, Module *m) {
    ctx.tree=tree;
    ctx.at=0;
    memset(global,0,sizeof global);
    m->count=m->mir=0;
    if (setjmp(ctx.reject)) return 0;
    Id root=take(MODULE);
    take(NAME);
    close_node(take(EXPORT));
    close_node(take(IMPORT));
    record();
    while (ctx.at<N(root).end) {
        REQUIRE(m->count<FUNCTIONS);
        Kernel *f=&m->fn[m->count++];
        kernel(f);
        m->mir+=f->count;
    }
    close_node(root);
    return m->count!=0;
}
