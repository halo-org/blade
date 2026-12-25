#define _POSIX_C_SOURCE 200809L
#include "wpo.h"
#include <time.h>

void workload(Program *);
static const Policy policies[] = {
    {0,0,0,0},    /* unmodified */
    {0,0,0,0},    /* propagation only */
    {3,3,0,50},
    {6,9,12,75},
    {8,16,25,100},
    {12,30,50,150}
};
static void verify(Program *p) {
    for (Id id = 1; id <= p->n; ++id) {
        Fn *f = &p->f[id];
        if (!f->n) continue;
        CHECK(f->argc <= 4 && f->r[f->n].op == RET);
        int *arity = malloc((f->labels+1)*sizeof(int));
        CHECK(arity);
        for (Id j = 0; j <= f->labels; ++j) arity[j] = -1;
        Id label = 0;
        for (Id i = 1; i <= f->n; ++i) {
            Row t = f->r[i];
            CHECK(t.n <= 4 && t.op > DEAD && t.op <= RET);
            for (int k = 0; k < t.n; ++k) CHECK(t.v[k] && t.v[k] < i);
            if (t.op == CALL) {
                CHECK(t.imm && t.imm <= p->n && p->f[t.imm].n);
                CHECK(t.n == p->f[t.imm].argc);
            }
            if (t.op == ARG) CHECK(t.imm < f->argc);
            if (t.op == RET) CHECK(i == f->n);
            if (t.op == BLOCK) {
                CHECK(t.imm && t.imm <= f->labels && arity[t.imm] == -1);
                label = t.imm;
                arity[label] = 0;
            } else if (t.op == PARAM) {
                CHECK(label && t.imm == (unsigned)arity[label] && t.imm < 4);
                ++arity[label];
            } else label = 0;
        }
        for (Id i = 1; i <= f->n; ++i) {
            Row t = f->r[i];
            if (t.op == JUMP) CHECK(t.imm <= f->labels && arity[t.imm] == t.n);
            if (t.op == BR) CHECK(t.imm <= f->labels && !arity[t.imm] &&
                                  t.other <= f->labels && !arity[t.other]);
        }
        free(arity);
    }
}
static void signature(Fn *f, Id id, int mode) {
    printf("static NOIPA %s m%df%u(",f->pair ? "Pair" : "U",mode,id);
    for (unsigned j = 0; j < f->argc; ++j) printf("%sU a%u",j ? "," : "",j);
    if (!f->argc) printf("void");
    printf(")");
}
/* Uniform lowering. For benchmarks the GCC backend receives noipa on
 * every MIR function, so the host cannot substitute its own inliner. */
static void emit(Program *p, int mode) {
    const char *infix[] = {[ADD]="+",[SUB]="-",[MUL]="*",[XOR]="^",[AND]="&",[LT]="<"};
    bool dynamic = false;
    for (Id i = 1; i <= p->n; ++i) if (p->f[i].n) {
        signature(&p->f[i],i,mode); puts(";");
        for (Id j = 1; j <= p->f[i].n; ++j) dynamic |= p->f[i].r[j].op == ICALL;
    }
    if (dynamic) {
        printf("static U (*const table%d[])(U,U) = {",mode);
        for (Id i = 1; i <= p->n; ++i) if (p->f[i].target) printf("[%u]=m%df%u,",i,mode,i);
        puts("};");
    }
    for (Id i = 1; i <= p->n; ++i) {
        Fn *f = &p->f[i];
        if (!f->n) continue;
        signature(f,i,mode); puts(" {");
        unsigned slots = 0;
        for (Id k = 1; k <= f->n; ++k) {
            Row t = f->r[k];
            if (t.op == JUMP && t.n > slots) slots = t.n;
        }
        for (unsigned j = 0; j < slots; ++j) printf("  U s%u;\n",j);
        for (Id k = 1; k <= f->n; ++k) {
            Row t = f->r[k];
            Id a = t.v[0], b = t.v[1], d = t.v[2];
            if (t.op == BLOCK) { printf("L%lu:;\n",t.imm); continue; }
            if (t.op == BR) { printf("  if(v%u) goto L%lu; else goto L%u;\n",a,t.imm,t.other); continue; }
            if (t.op == JUMP) {
                for (unsigned j = 0; j < t.n; ++j) printf("  s%u=v%u;\n",j,t.v[j]);
                printf("  goto L%lu;\n",t.imm); continue;
            }
            if (t.op == RET) { printf("  return v%u;\n",a); continue; }
            bool pair = t.op == PAIR || (t.op == CALL && p->f[t.imm].pair);
            printf("  %s v%u = ",pair ? "Pair" : "U",k);
            switch (t.op) {
            case ARG: printf("a%lu; (void)v%u",t.imm,k); break;
            case PARAM: printf("s%lu",t.imm); break;
            case K: printf("%luUL",t.imm); break;
            case ADD: case SUB: case MUL: case XOR: case AND: case LT:
                printf("v%u %s v%u",a,infix[t.op],b); break;
            case PICK: printf("v%u ? v%u : v%u",a,b,d); break;
            case BYTE: printf("((const unsigned char *)v%u)[v%u]",a,b); break;
            case PAIR: printf("(Pair){v%u,v%u}",a,b); break;
            case FST: case SND: printf("v%u.%c",a,t.op == FST ? 'a' : 'b'); break;
            case ICALL: printf("table%d[v%u](v%u,v%u)",mode,a,b,d); break;
            case CALL:
                printf("m%df%lu(",mode,t.imm);
                for (int j = 0; j < t.n; ++j) printf("%sv%u",j ? "," : "",t.v[j]);
                printf(")"); break;
            default: abort();
            }
            puts(";");
        }
        puts("}");
    }
    printf("static Kernel const kernels%d[] = {",mode);
    for (Id id = 1; id <= p->n; ++id) if (p->f[id].root) printf("m%df%u,",mode,id);
    puts("};");
}
static void regression(void) {
    /* Mutually recursive functions with a base case and a public entry. */
    Program p = {0};
    for (int i = 1; i <= 2; ++i) {
        Fn *f;
        Id id = add_fn(&p,1,false,i == 1);
        f = &p.f[id]; f->labels = 3;
        append(f,(Row){.op=BR,.imm=1,.other=2,.n=1,.v={1}});
        append(f,(Row){.op=BLOCK,.imm=1});
        Id one = append(f,(Row){.op=K,.imm=1});
        Id dec = append(f,(Row){.op=SUB,.n=2,.v={1,one}});
        Id call = append(f,(Row){.op=CALL,.imm=3-i,.hot=1,.n=1,.v={dec}});
        append(f,(Row){.op=JUMP,.imm=3,.n=1,.v={call}});
        append(f,(Row){.op=BLOCK,.imm=2});
        append(f,(Row){.op=JUMP,.imm=3,.n=1,.v={1}});
        append(f,(Row){.op=BLOCK,.imm=3});
        Id param = append(f,(Row){.op=PARAM});
        append(f,(Row){.op=RET,.n=1,.v={param}});
    }
    verify(&p);
    Stats s = optimize(&p,policies[5]);
    CHECK(s.recursive == 2 && !s.sites);
    verify(&p);
    release(&p);

    /* Same callee, conflicting literals, only the second site is hot.
     * Test growth and work caps independently of the selection threshold. */
    const Policy limits[] = {{0,3,100,100}, {0,3,0,100}, {0,3,100,1}};
    for (int j = 0; j < 3; ++j) {
        Id mul = add_fn(&p,2,false,false);
        Fn *f = &p.f[mul];
        append(f,(Row){.op=MUL,.n=2,.v={1,2}});
        append(f,(Row){.op=RET,.n=1,.v={3}});
        Id root = add_fn(&p,1,false,true);
        f = &p.f[root];
        append(f,(Row){.op=K,.imm=2});
        append(f,(Row){.op=K,.imm=3});
        append(f,(Row){.op=CALL,.imm=mul,.n=2,.v={1,2}});
        append(f,(Row){.op=CALL,.imm=mul,.hot=1,.n=2,.v={1,3}});
        append(f,(Row){.op=ADD,.n=2,.v={4,5}});
        append(f,(Row){.op=RET,.n=1,.v={6}});
        s = optimize(&p,limits[j]);
        if (!j) {
            /* Once the hot call disappears, the cold callee specializes. */
            CHECK(s.constants == 1 && s.dead_args == 1 && s.sites == 1);
            CHECK(f->r[3].op == CALL && f->r[4].op == MUL);
        } else {
            CHECK(!s.constants && !s.dead_args && !s.sites);
            CHECK(f->r[4].op == CALL && f->r[5].op == CALL);
        }
        verify(&p);
        release(&p);
    }
    /* An unresolved target must remain live with its full signature. */
    Id target = add_fn(&p,2,false,false);
    p.f[target].target = true;
    append(&p.f[target],(Row){.op=RET,.n=1,.v={1}});
    Id dispatch = add_fn(&p,3,false,true);
    append(&p.f[dispatch],(Row){.op=ICALL,.n=3,.v={1,2,3}});
    append(&p.f[dispatch],(Row){.op=RET,.n=1,.v={4}});
    s = optimize(&p,policies[5]);
    CHECK(!s.devirt && p.f[target].n && p.f[target].argc == 2);
    verify(&p);
    release(&p);
}
static double ms(void) {
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC,&t));
    return t.tv_sec*1000.0+t.tv_nsec*1e-6;
}
static void bench(int mode) {
    enum { LINES=50000, TRIALS=9 };
    double samples[TRIALS];
    Stats s = {0};
    /* One line per MIR row. Generation, validation and backend compilation
     * are outside the timed WPO pass; fill the final partial unit exactly. */
    for (int j = 0; j < TRIALS; ++j) {
        Program p = {0};
        workload(&p);
        Id unit = rows(&p), n = unit;
        while (n+unit+2 <= LINES) { workload(&p); n += unit; }
        Id id = add_fn(&p,1,false,true);
        Fn *f = &p.f[id];
        Id prev = 1;
        while (n+f->n+1 < LINES) prev = append(f,(Row){.op=ADD,.n=2,.v={prev,prev}});
        append(f,(Row){.op=RET,.n=1,.v={prev}});
        verify(&p);
        double start = ms();
        s = optimize(&p,policies[mode]);
        double elapsed = ms()-start;
        verify(&p);
        CHECK(s.before == LINES && s.devirt && s.constants && s.dead_args);
        release(&p);
        int k = j;
        while (k && elapsed < samples[k-1]) { samples[k] = samples[k-1]; --k; }
        samples[k] = elapsed;
    }
    printf("p%d compile_ms_50kloc=%.6f rows=%u->%u copied=%u/%u\n",mode,
           samples[TRIALS/2],s.before,s.after,s.copied,s.copy_limit);
}
int main(int argc, char **argv) {
    regression();
    if (argc == 1) {
        for (int i = 1; i <= 5; ++i) bench(i);
        return 0;
    }
    int mode = atoi(argv[1]);
    CHECK(mode >= 0 && mode <= 5);
    Program p = {0};
    workload(&p);
    verify(&p);
    if (mode) {
        Stats s = optimize(&p,policies[mode]);
        CHECK(s.devirt == 1 && s.constants && s.dead_args);
        if (mode == 5) CHECK(s.fields && s.sites);
        fprintf(stderr,"p%d rows %u->%u sites=%u fields=%u const=%u dead_args=%u devirt=%u peak=%u/%u copied=%u/%u\n",
                mode,s.before,s.after,s.sites,s.fields,s.constants,s.dead_args,s.devirt,
                s.peak,s.row_limit,s.copied,s.copy_limit);
        verify(&p);
    }
    emit(&p,mode);
    release(&p);
    return 0;
}
