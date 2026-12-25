/* Independent replay. Block entry relates MIR parameters to locals, with
   identical arbitrary memory and an empty stack. Each matched row produces
   the same SSA token, or the same store on identical memory. Re-establish
   the relation at successors; no loop unrolling or sampled inputs. */
#include "mir.h"
#define NEED(x) do { if (!(x)) return false; } while (0)
static Module wasm;

typedef struct {
    const Mir *m;
    const Function *f;
    const uint16_t *pc;
    unsigned next[OPS+1];
    bool seen[OPS];
} Replay;

static bool replay(Replay *r, unsigned b) {
    const Mir *m=r->m;
    const Basic *block=&m->block[b];
    const Function *f=r->f;
    unsigned local[LOCALS]={0}, stack[STACK], sp=0, done=0;
    for (unsigned j=0; j<m->slots; ++j) local[j]=j+1;
    for (unsigned pc=r->pc[b]; pc<f->n; ++pc) {
        const Instr *i=&f->code[pc];
        unsigned op=i->op;
        NEED(!r->seen[pc]);
        r->seen[pc]=true;
        if (op==NOP) continue;
        if (op==GET) {
            NEED(local[i->imm] && sp<STACK);
            stack[sp++]=local[i->imm];
        } else if (op==SET || op==TEE) {
            NEED(sp);
            local[i->imm]=stack[sp-1];
            if (op==SET) --sp;
        } else if (op==BR || op==BR_IF || op==RET) {
            NEED(op==block->term && done==block->count);
            if (op==BR) NEED(!sp);
            else NEED(sp==1 && stack[0]==block->arg);
            if (op==RET) return true;
            for (unsigned j=0; j<m->slots; ++j) NEED(local[j]==block->out[j]);
            unsigned label=i->target[0];
            NEED(label && block->yes<m->nb);
            const Instr *head=&f->code[label];
            unsigned target=head->op==LOOP ? label+1 : head->end+1;
            NEED(r->next[target]==r->pc[block->yes]);
            if (op==BR_IF) NEED(block->no<m->nb && r->next[pc+1]==r->pc[block->no]);
            return true;
        } else {
            NEED(done<block->count);
            unsigned j=block->first+done++;
            Row e=m->row[j];
            NEED(r->pc[m->nb+j]==pc && e.op==op);
            bool constant=op==CONST || op==CONST64;
            NEED(e.imm==(constant ? i->k.lo : i->imm));
            unsigned a=0, right=0;
            if (!constant) {
                if (op!=EQZ && op!=LOAD8 && op!=LOAD32 && op!=VLOAD) {
                    NEED(sp); right=stack[--sp];
                }
                NEED(sp); a=stack[--sp];
            }
            NEED(e.a==a && e.b==right);
            if (op!=STORE32 && op!=VSTORE) {
                NEED(sp<STACK);
                stack[sp++]=m->slots+1+j;
            }
        }
    }
    return false;
}

bool check(const Mir *m, const uint8_t *p, size_t n, const Proof *proof, size_t size) {
    NEED(m && p && proof);
    NEED(m->nb && m->nb<=BLOCKS && m->n<=ROWS && m->slots<=SLOTS);
    NEED(size==(m->nb+m->n)*sizeof(uint16_t) && decode(&wasm,p,n));
    const Function *f=&wasm.fn[0];
    for (unsigned i=0; i<m->nb+m->n; ++i)
        NEED(proof->pc[i] && proof->pc[i]<f->n);
    NEED(f->sig.n==m->args && m->args<=m->slots && f->sig.result==m->result);
    NEED(m->slots<=f->nlocals && m->result!=VOID);
    for (unsigned i=0; i<m->slots; ++i) NEED(m->type[i]==f->locals[i]);
    Replay r={.m=m,.f=f,.pc=proof->pc};
    r.next[f->n]=f->n;
    for (unsigned pc=f->n; --pc;) {
        const Instr *i=&f->code[pc];
        unsigned op=i->op;
        NEED(op!=UNREACH && op!=CALL && op!=IF && op!=ELSE && op!=BR_TABLE);
        if (op==BLOCK || op==LOOP) NEED(i->result==VOID && !i->base);
        bool skip=op==BLOCK || op==LOOP || op==END || op==NOP;
        r.next[pc]=skip ? r.next[pc+1] : pc;
    }
    NEED(r.next[1]==r.pc[0]);
    unsigned first=0;
    for (unsigned b=0; b<m->nb; ++b) {
        const Basic *block=&m->block[b];
        NEED(block->first==first && block->count<=m->n-first);
        first+=block->count;
        NEED(replay(&r,b));
    }
    NEED(first==m->n);
    for (unsigned pc=1; pc<f->n; ++pc) NEED(r.seen[pc] || r.next[pc]!=pc);
    return safe(m,wasm.bytes);
}
