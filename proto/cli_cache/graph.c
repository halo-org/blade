#include "agent.h"

const char *const *target_axioms(const char *target) {
    static const char *const linux_[] = {"ffi.linux.elf64_load","ffi.linux.exit",
        "hw.x86_64.fetch","isa.x86_64.mov","isa.x86_64.syscall",NULL};
    static const char *const bare[] = {"ffi.loader.elf64_call","hw.x86_64.fetch",
        "hw.x86_64.stack","isa.x86_64.mov","isa.x86_64.ret",NULL};
    static const char *const wasm[] = {"ffi.wasm.invoke","isa.wasm.i32_const",NULL};
    if (!strcmp(target,"x86_64-linux")) return linux_;
    if (!strcmp(target,"freestanding")) return bare;
    if (!strcmp(target,"wasm32")) return wasm;
    return NULL;
}

static bool visit(Plan *p, unsigned i, unsigned *count, unsigned *done, unsigned active) {
    if (active & (1u<<i)) return false;
    if (*done & (1u<<i)) return true;
    const Names *names=&p->unit[i].imports;
    for (unsigned k=0; k<names->n; ++k) {
        unsigned j=0;
        while (j<p->n && strcmp(p->unit[j].name,names->item[k])) ++j;
        if (j==p->n || !visit(p,j,count,done,active | (1u<<i))) return false;
        p->dep[i][k]=j;
    }
    p->order[(*count)++]=i;
    *done |= 1u<<i;
    return true;
}

static void field(SHA256 *s, const char *text) { sha_write(s,text,strlen(text)+1); }

bool plan(Plan *p, const Unit *u, unsigned n, const char *target) {
    const char *const *axioms = target_axioms(target);
    if (!axioms || !n || n>MODULES) return false;
    *p = (Plan){.unit=u, .n=n, .target=target};
    for (unsigned i=0; i<n; ++i) {
        unsigned k=i;
        while (k && strcmp(u[i].name,u[p->sorted[k-1]].name)<0) {
            p->sorted[k]=p->sorted[k-1];
            --k;
        }
        if (k && !strcmp(u[i].name,u[p->sorted[k-1]].name)) return false;
        p->sorted[k]=i;
    }
    unsigned count=0, done=0;
    if (!visit(p,0,&count,&done,0) || count!=n) return false;

    /* One explicit policy for the entire closure. NUL-delimited strings,
     * sorted names and empty list terminators make the transcript canonical. */
    SHA256 hash;
    sha_init(&hash);
    field(&hash,"Blade policy 1");
    field(&hash,target);
    while (*axioms) field(&hash,*axioms++);
    field(&hash,"");
    for (unsigned j=0; j<n; ++j) {
        const Unit *m=u+p->sorted[j];
        field(&hash,m->name);
        for (unsigned k=0; k<m->axioms.n; ++k) field(&hash,m->axioms.item[k]);
        field(&hash,"");
        for (unsigned k=0; k<m->effects.n; ++k) field(&hash,m->effects.item[k]);
        field(&hash,"");
    }
    p->policy=sha_finish(&hash);
    static const char *const all[]={"alloc","io","read","write"};
    for (unsigned e=0; e<4; ++e) {
        bool has=false;
        for (unsigned i=0; i<n; ++i)
            for (unsigned k=0; k<u[i].effects.n; ++k)
                has |= !strcmp(all[e],u[i].effects.item[k]);
        if (has) strcpy(p->effects.item[p->effects.n++],all[e]);
    }
    return true;
}

typedef struct {
    struct { Rule op; unsigned x; } inst[512];
    unsigned n, height, max;
} Program;

/* A pure SSA expression expands in postorder; refuse exponential bodies
 * beyond the arena rather than truncating a proof or its resource bounds. */
static bool lower_value(const Unit *u, unsigned v, Program *p) {
    Rule op;
    unsigned x=0;
    if (v>=VARS) { op=CONST; x=v-VARS; }
    else if (v<u->args) op=ARG;
    else {
        const Statement *s=&u->code[v-u->args];
        if (!lower_value(u,s->a,p) || !lower_value(u,s->b,p)) return false;
        op = *s->op=='+' ? ADD : *s->op=='-' ? SUB : MUL;
        p->height-=2;
    }
    if (p->n==512 || p->height==STACK) return false;
    p->inst[p->n].op=op;
    p->inst[p->n++].x=x;
    if (++p->height>p->max) p->max=p->height;
    return true;
}

static bool compile(Plan *p, unsigned index, Artifact *out) {
    const Unit *u=&p->unit[index];
    if (u->args>1 || u->low[0] || !u->count) return false;
    for (unsigned j=0; j+1<u->count; ++j) {
        const Statement *s=&u->code[j];
        if (strcmp(s->kind,"let") || !strchr("+-*",*s->op)) return false;
    }
    const Statement *ret=&u->code[u->count-1];
    Program prog={0};
    Failure f;
    if (strcmp(ret->kind,"return") || !solve(u,&f) || f.code || !lower_value(u,ret->a,&prog))
        return false;
    Interface api={.manifest=p->policy, .imports=u->imports.n, .exports=1,
        .fn={{"run",1,1,1,u->high[0],0,255,prog.n,prog.max}}};
    strcpy(api.name,u->name);
    for (unsigned k=0; k<u->imports.n; ++k) {
        strcpy(api.dep[k].name,u->imports.item[k]);
        api.dep[k].id=p->expected[p->dep[index][k]];
    }
    Buffer buf={out->iface,0,WIRE};
    if (!put_interface(&buf,&api)) return false;
    out->ni=buf.size;
    p->expected[index]=sha_bytes(buf.data,buf.size);
    Encoder e;
    if (!begin_proof(&e,(Buffer){out->proof,0,WIRE},p->expected[index])) return false;
    for (unsigned j=0; j<prog.n; ++j)
        if (!step(&e,prog.inst[j].op,prog.inst[j].x,0)) return false;
    if (!step(&e,END,0,0)) return false;
    p->body[index]=sha_finish(&e.body);
    out->np=e.buf.size;
    return true;
}

bool lower(Plan *p, Artifact *out) {
    for (unsigned j=0; j<p->n; ++j) {
        unsigned i=p->order[j];
        if (!compile(p,i,out+i)) return false;
    }
    return true;
}

typedef struct { const uint8_t *p; size_t left; } Slice;
static int read_slice(void *ctx, uint8_t *dst, size_t cap) {
    Slice *s=ctx;
    size_t n=cap<s->left ? cap : s->left;
    memcpy(dst,s->p,n);
    s->left-=n;
    s->p+=n;
    return (int)n;
}

bool verify(const Plan *p, const Artifact *obj, Cache *cache, Report *report) {
    Public verified[MODULES];
    Cache next=*cache;
    Report result={0};
    for (unsigned k=0; k<p->n; ++k) {
        unsigned i=p->order[k];
        const Artifact *a=obj+i;
        if (a->ni>WIRE || a->np>WIRE) return false;
        Slice iface={a->iface,a->ni}, proof={a->proof,a->np};
        Public *self=verified+i;
        if (!get_interface((Source){read_slice,&iface},self) || !same(self->id,p->expected[i]))
            return false;
        Job job={.self=self, .n=p->unit[i].imports.n, .policy=p->policy, .body=p->body[i]};
        for (unsigned j=0; j<job.n; ++j) job.dep[j]=verified+p->dep[i][j];
        /* Rehash mutable input. Only receipts from successful replay are trusted. */
        Digest proof_id=sha_bytes(a->proof,a->np);
        result.hit[i]=cache_hit(cache->receipts,MODULES,&job,proof_id);
        if (!result.hit[i] && !replay((Source){read_slice,&proof},&job,&next.receipts[k]))
            return false;
    }
    *cache=next;
    *report=result;
    return true;
}
