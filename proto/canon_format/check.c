#include "canon.h"
#include <setjmp.h>

const char *const rules[] = {
    [OK]="ok",
    [UNUSED]="every parameter, let and var must be read before its scope ends",
    [UNUSED_IMPORT]="every import must supply a called qualified axiom",
    [SHADOW]="names must be unique across all active scopes and globals",
    [DEAD]="no code after termination, constant branch or unexported call island",
    [CONVERSION]="types match exactly, including integer signedness, width and literal range",
    [IGNORED]="statement calls must return unit; values cannot be discarded",
    [PRECEDENCE]="S1 grammar requires fully parenthesized prefix operators of fixed arity",
    [STYLE]="canonical layout and byte-sorted unique import/export sets are mandatory",
    [EXHAUSTIVE]="each enum alternative must occur exactly once per match",
    [PROSE]="no comment tokens or prose metadata; only executable or typed declarations",
    [INVALID_IR]="outside the scalar S1 profile or unresolved name"
};

enum { UNKNOWN, UNIT, BOOL, U8, U16, U32, U64, I8, I16, I32, I64, NOMINAL };
enum { GLOBALS=64, LOCALS=1024 };
typedef uint64_t Mask;
#define BIT(j) (UINT64_C(1)<<(j))
typedef struct { unsigned id, type; bool read, writable; } Binding;
typedef struct {
    const Tree *tree;
    const Node *n;
    unsigned imports, decl[GLOBALS], ng, fn, ret, depth;
    Mask calls[GLOBALS], imported;
    Binding locals[LOCALS];
    jmp_buf fail;
} Context;
#define REQUIRE(p,err) do { if (!(p)) longjmp(c->fail,err); } while (0)
#define FOR(j,h) for (unsigned j=(h)+1; j<c->n[h].end; j=c->n[j].end)

static const char *text(Context *c, unsigned id) {
    return c->tree->src+c->n[id].pos;
}
static bool is(Context *c, unsigned id, const char *s) {
    return strlen(s)==c->n[id].len && !memcmp(text(c,id),s,c->n[id].len);
}
static bool same(Context *c, unsigned a, unsigned b) {
    return c->n[a].len==c->n[b].len && !memcmp(text(c,a),text(c,b),c->n[a].len);
}
static unsigned global(Context *c, unsigned name) {
    for (unsigned j=0; j<c->ng; ++j) if (same(c,c->decl[j]+1,name)) return j;
    return GLOBALS;
}
static unsigned primitive(Context *c, unsigned name) {
    static const char *const names[]={"","unit","bool","u8","u16","u32","u64","i8","i16","i32","i64"};
    for (unsigned j=UNIT; j<NOMINAL; ++j) if (is(c,name,names[j])) return j;
    return UNKNOWN;
}
static unsigned type(Context *c, unsigned id) {
    REQUIRE(c->n[id].rule==NAME,INVALID_IR);
    unsigned t=primitive(c,id);
    if (t) return t;
    unsigned j=global(c,id);
    REQUIRE(j<GLOBALS && c->n[c->decl[j]].rule==ENUM,INVALID_IR);
    return NOMINAL+j;
}
static bool integer(unsigned t) { return t>=U8 && t<=I64; }
static uint64_t number(Context *c, unsigned id, unsigned t) {
    REQUIRE(integer(t),CONVERSION);
    const char *s=text(c,id);
    unsigned bits=(8u<<((t-U8)%4))-(t>=I8);
    uint64_t limit=UINT64_MAX>>(64-bits), value=0;
    unsigned base=c->n[id].len>1 && s[1]=='x' ? 16 : 10;
    for (unsigned j=base==16 ? 2 : 0; j<c->n[id].len; ++j) {
        unsigned d=s[j]<='9' ? s[j]-'0' : (s[j]|32)-'a'+10;
        REQUIRE(value<=(limit-d)/base,CONVERSION);
        value=value*base+d;
    }
    return value;
}
static Binding *lookup(Context *c, unsigned name) {
    for (unsigned j=c->depth; j--;) if (same(c,c->locals[j].id,name)) return c->locals+j;
    return NULL;
}
static void bind(Context *c, unsigned name, unsigned t, bool writable) {
    REQUIRE(c->depth<LOCALS && t!=UNIT,INVALID_IR);
    REQUIRE(!primitive(c,name) && global(c,name)==GLOBALS && !lookup(c,name),SHADOW);
    FOR(j,c->imports) REQUIRE(!same(c,name,j),SHADOW);
    c->locals[c->depth++]=(Binding){name,t,false,writable};
}

static unsigned expression(Context *,unsigned,unsigned);
static unsigned call(Context *c, unsigned node, unsigned name) {
    unsigned id=global(c,name);
    REQUIRE(id<GLOBALS,INVALID_IR);
    unsigned decl=c->decl[id], params=decl+2, arg=name+1;
    bool ext=c->n[decl].rule==AXIOM;
    REQUIRE(ext || c->n[decl].rule==FN,INVALID_IR);
    c->calls[c->fn]|=BIT(id);
    /* Imported signature: (axiom Module.symbol (sig arg... result)). */
    unsigned result=c->n[params].end-ext;
    for (unsigned j=params+1; j<result; j=c->n[j].end) {
        REQUIRE(arg<c->n[node].end,CONVERSION);
        expression(c,arg,type(c,ext ? j : j+1));
        arg=c->n[arg].end;
    }
    REQUIRE(arg==c->n[node].end,CONVERSION);
    return type(c,result);
}

static unsigned match(Context *c, unsigned node, unsigned want) {
    unsigned value=node+1;
    REQUIRE(value<c->n[node].end,EXHAUSTIVE);
    unsigned t=expression(c,value,UNKNOWN);
    REQUIRE(t>=NOMINAL,CONVERSION);
    unsigned decl=c->decl[t-NOMINAL], first=decl+3;
    Mask seen=0;
    for (unsigned j=c->n[value].end; j<c->n[node].end; j=c->n[j].end) {
        REQUIRE(c->n[j].rule==HEAD && j+1<c->n[j].end && c->n[j+1].end==c->n[j].end,EXHAUSTIVE);
        unsigned k=first;
        while (k<c->n[decl].end && !same(c,k,j)) k=c->n[k].end;
        REQUIRE(k<c->n[decl].end,EXHAUSTIVE);
        Mask bit=BIT((k-first)/2);
        REQUIRE(!(seen&bit),EXHAUSTIVE);
        seen|=bit;
        want=expression(c,j+1,want);
    }
    unsigned count=(c->n[decl].end-first)/2;
    REQUIRE(seen==(UINT64_MAX>>(64-count)),EXHAUSTIVE);
    return want;
}

static unsigned expression(Context *c, unsigned j, unsigned want) {
    unsigned t=UNKNOWN;
    switch (c->n[j].rule) {
    case NAME: {
        if (is(c,j,"unit")) { t=UNIT; break; }
        Binding *v=lookup(c,j);
        REQUIRE(v,INVALID_IR);
        v->read=true; t=v->type; break;
    }
    case INTEGER: t=want ? want : U32; number(c,j,t); break;
    case TRUE: case FALSE: t=BOOL; break;
    case HEAD: t=is(c,j,"match") ? match(c,j,want) : call(c,j,j); break;
    case NOT: expression(c,j+1,BOOL); t=BOOL; break;
    case AND: case OR: expression(c,j+1,BOOL); expression(c,c->n[j+1].end,BOOL); t=BOOL; break;
    case EQ: case NE: case GT: case GE: case LT: case LE:
        t=expression(c,j+1,UNKNOWN);
        REQUIRE(integer(t) || c->n[j].rule==EQ || c->n[j].rule==NE,CONVERSION);
        expression(c,c->n[j+1].end,t); t=BOOL; break;
    case ADD: case SUB: case MUL: case DIV: case REM: case BAND: case BOR: case XOR: case SHL: case SHR:
        t=expression(c,j+1,want);
        REQUIRE(integer(t),CONVERSION);
        expression(c,c->n[j+1].end,t); break;
    default: longjmp(c->fail,INVALID_IR);
    }
    REQUIRE(!want || t==want,CONVERSION);
    return t;
}

/* Both branches must terminate before a join becomes unreachable. */
static bool body(Context *c, unsigned node, unsigned restore) {
    bool stops=false;
    FOR(j,node) {
        REQUIRE(!stops,DEAD);
        unsigned x=j+1;
        switch (c->n[j].rule) {
        case LET: bind(c,x,expression(c,x+1,UNKNOWN),false); break;
        case VAR: {
            unsigned t=type(c,x+1);
            REQUIRE(x+2<c->n[j].end,INVALID_IR);
            expression(c,x+2,t); bind(c,x,t,true); break;
        }
        case SET: {
            Binding *v=lookup(c,x);
            REQUIRE(c->n[x].rule==NAME && v && v->writable,INVALID_IR);
            expression(c,x+1,v->type); break;
        }
        case RETURN: expression(c,x,c->ret); stops=true; break;
        case CALL: REQUIRE(call(c,j,x)==UNIT,IGNORED); break;
        case ASSERT: expression(c,x,BOOL); break;
        case WHEN: case IF: {
            REQUIRE(c->n[x].rule!=TRUE && c->n[x].rule!=FALSE,DEAD);
            expression(c,x,BOOL);
            unsigned yes=c->n[x].end;
            bool a=body(c,yes,c->depth);
            bool b=c->n[j].rule==IF && body(c,c->n[yes].end,c->depth);
            stops=a && b; break;
        }
        default: longjmp(c->fail,INVALID_IR);
        }
    }
    while (c->depth>restore) REQUIRE(c->locals[--c->depth].read,UNUSED);
    return stops;
}

static void enumeration(Context *c, unsigned decl) {
    REQUIRE(type(c,decl+2)==U8,INVALID_IR);
    for (unsigned v=decl+3; v<c->n[decl].end; v+=2) {
        REQUIRE(c->n[v].end==v+2 && v-(decl+3)<128,INVALID_IR);
        uint64_t tag=number(c,v+1,U8);
        for (unsigned prev=decl+3; prev<v; prev+=2)
            REQUIRE(!same(c,v,prev) && tag!=number(c,prev+1,U8),SHADOW);
    }
}

static unsigned owner(Context *c, unsigned name) {
    FOR(j,c->imports) {
        unsigned len=c->n[j].len;
        const char *s=text(c,name);
        if (c->n[name].len>len && s[len]=='.' && !memcmp(s,text(c,j),len))
            return j-c->imports-1;
    }
    longjmp(c->fail,INVALID_IR);
}

static void function(Context *c, unsigned decl) {
    const Node *n=c->n;
    unsigned params=decl+2, result=n[params].end;
    FOR(j,params) bind(c,j,type(c,j+1),false);
    c->ret=type(c,result);
    unsigned uses=n[result].end;
    REQUIRE(n[uses].rule!=META,PROSE);
    REQUIRE(n[uses].rule==USES && n[uses].end==uses+1,INVALID_IR);
    unsigned code=n[n[uses].end].end;
    REQUIRE(n[code].rule==BODY,INVALID_IR);
    REQUIRE(body(c,code,0),DEAD);
}

static enum Issue check(Context *c) {
    int failed=setjmp(c->fail);
    if (failed) return (enum Issue)failed;
    const Node *n=c->n;
    REQUIRE(n[c->imports].end-c->imports<=65,INVALID_IR);
    for (unsigned j=n[c->imports].end; j<n[0].end; j=n[j].end) {
        REQUIRE(n[j].rule!=META,PROSE);
        REQUIRE(n[j].rule==FN || n[j].rule==ENUM || n[j].rule==AXIOM,INVALID_IR);
        REQUIRE(c->ng<GLOBALS,INVALID_IR);
        REQUIRE(global(c,j+1)==GLOBALS && !primitive(c,j+1) && !is(c,j+1,"match"),SHADOW);
        FOR(k,c->imports) REQUIRE(!same(c,j+1,k),SHADOW);
        c->decl[c->ng++]=j;
    }
    for (unsigned i=0; i<c->ng; ++i) {
        unsigned d=c->decl[i];
        if (n[d].rule==ENUM) enumeration(c,d);
        if (n[d].rule==AXIOM) {
            unsigned sig=d+2;
            owner(c,d+1);
            REQUIRE(is(c,sig,"sig") && n[sig].end==n[d].end && sig+1<n[sig].end,INVALID_IR);
            FOR(j,sig) type(c,j);
        }
    }
    Mask reachable=0;
    FOR(j,2) {
        unsigned id=global(c,j);
        REQUIRE(id<GLOBALS && n[c->decl[id]].rule!=AXIOM,INVALID_IR);
        reachable|=BIT(id);
    }
    for (unsigned i=0; i<c->ng; ++i) {
        c->fn=i;
        if (n[c->decl[i]].rule==FN) function(c,c->decl[i]);
    }
    Mask pending=reachable;
    while (pending) {
        unsigned i=0;
        while (!(pending&BIT(i))) ++i;
        pending=(pending&~BIT(i)) | (c->calls[i]&~reachable);
        reachable|=c->calls[i];
    }
    for (unsigned i=0; i<c->ng; ++i) {
        unsigned d=c->decl[i];
        if (n[d].rule==FN) REQUIRE(reachable&BIT(i),DEAD);
        if ((reachable&BIT(i)) && n[d].rule==AXIOM) c->imported|=BIT(owner(c,d+1));
    }
    FOR(j,c->imports) REQUIRE(c->imported&BIT(j-c->imports-1),UNUSED_IMPORT);
    for (unsigned i=0; i<c->ng; ++i)
        if (n[c->decl[i]].rule==AXIOM) REQUIRE(reachable&BIT(i),UNUSED_IMPORT);
    return OK;
}

enum Issue verify(const Tree *t) {
    Context c={.tree=t,.n=t->nodes,.imports=t->nodes[2].end};
    return check(&c);
}
