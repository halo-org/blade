#include "blade.h"
#include "front.h"
#include <stdio.h>
#include <stdlib.h>

extern const int max_bytes, max_depth, states, dfa_size, tokens;
static VC v;
static Result r;
static unsigned goals, proved;
static void require(bool ok, const char *what) {
    if (!ok) { fprintf(stderr,"failed: %s\n",what); exit(1); }
}

// Rebuild each obligation, never read goals or verdicts from the proof.
// The replay binary links vc.c and check.c but not solve.c.
static void prove(const char *site, int goal) {
    ++goals;
#ifdef PRODUCE
    // Detect vacuous guard combinations as well as unprovable conclusions.
    solve(&v,&r);
    require(r.verdict == SAT && check(&v,&r),site);
#endif
    assume(&v,-goal);
#ifdef PRODUCE
    solve(&v,&r);
    require(r.verdict == UNSAT && check(&v,&r),site);
    require(fwrite(r.lemmas,sizeof(Cert),v.nb,stdout)==(size_t)v.nb,site);
    require(fwrite(&r.len,sizeof(int),1,stdout)==1,site);
    require(fwrite(r.trace,sizeof(int),r.len,stdout)==(size_t)r.len,site);
#else
    r.verdict = UNSAT;
    require(fread(r.lemmas,sizeof(Cert),v.nb,stdin)==(size_t)v.nb,site);
    require(fread(&r.len,sizeof(int),1,stdin)==1 && r.len>0 && r.len<=P,site);
    require(fread(r.trace,sizeof(int),r.len,stdin)==(size_t)r.len,site);
    require(check(&v,&r),site);
#endif
    --v.nh;
    ++proved;
}

// Integer difference logic. D(x,y,k) means x <= y+k. i is the cursor at
// loop entry, at is the beginning of the raw span, j is the next cursor.
enum { zero, n, i, at, j, used, capacity, depth, parent, output, token, q, state, post, depth2, count2, limit };
#define D(x,y,k) le(&v,x,y,k)
#define HYP(x,y,k) assume(&v,D(x,y,k))
#define GOAL(name,x,y,k) prove(name,D(x,y,k))

static void start(void) {
    init(&v);
    for (int k=1;k<limit;++k) {
        require(integer(&v)==k,"variable order");
        if (k != depth2 && k != post && k != count2) HYP(zero,k,0);
    }
    HYP(n,zero,max_bytes);
    HYP(n,capacity,0);
    HYP(i,n,0);
    HYP(used,i,0);
    HYP(depth,zero,max_depth);
    HYP(depth,used,0);
}

// Relate pre- and post-state cursor values by an exact integer update.
#define STEP(dst,src,k) do { HYP(dst,src,k); HYP(src,dst,-(k)); } while (0)

static void indices(void) {
    start();
    HYP(i,n,-1); // while (i < n)
    GOAL("src[i] within object",i,zero,max_bytes-1);
    GOAL("events[used]",used,capacity,-1);
    int base=v.nh;
    STEP(post,i,1);
    GOAL("advance over whitespace, open or close",post,n,0);
    GOAL("whitespace maintains used <= cursor",used,post,0);
    GOAL("outer whitespace/close rank n-i drops",i,post,-1);
    v.nh=base;
    HYP(i,at,0); HYP(at,j,0); HYP(j,n,0);
    int saved = v.nh;
    HYP(j,n,-1);
    STEP(post,j,1);
    GOAL("post-open and DFA lookahead",j,zero,max_bytes-1);
    GOAL("inner advance preserves j<=n",post,n,0);
    GOAL("inner rank n-j drops by one",j,post,-1);
    v.nh = saved;
    // close consumes one byte. Other tokens reject j == at; at >= i.
    assume(&v,-D(j,at,0));
    STEP(count2,used,1);
    GOAL("nonempty span",at,j,-1);
    GOAL("outer rank n-i strictly drops",i,j,-1);
    GOAL("event count increases",used,count2,-1);
    GOAL("updated event count <= j",count2,j,0);
    GOAL("nonempty span has readable start",at,n,-1);
    GOAL("span length bounded",j,at,max_bytes);
    GOAL("formatter copies from valid span",j,capacity,0);
    saved = v.nh;
    assume(&v,-D(zero,depth,-max_depth)); // depth != MAX, given <= MAX
    STEP(depth2,depth,1);
    GOAL("stack[depth]",depth,zero,max_depth-1);
    GOAL("depth bounded on push",depth2,zero,max_depth);
    GOAL("depth <= used on push",depth2,count2,0);
    GOAL("saved opener < new count",used,count2,-1);
    v.nh = saved;
    HYP(zero,depth,-1); // !depth rejected
    STEP(depth2,depth,-1);
    GOAL("stack[--depth] lower",zero,depth2,0);
    GOAL("stack[--depth] upper",depth2,zero,max_depth-1);
    GOAL("depth <= used on pop",depth2,count2,0);
    HYP(parent,used,-1); // every live frame precedes the next event
    GOAL("closing patch touches initialized opener",parent,capacity,-1);
    GOAL("older frame still refers to earlier event",parent,count2,-1);
    GOAL("patched exclusive end <= n",count2,n,0);

    // Range and action-shape facts are checked exhaustively by proof.py.
    start();
    HYP(q,zero,dfa_size-1);
    HYP(state,zero,states-1);
    HYP(token,zero,tokens);
    assume(&v,-D(zero,token,-tokens));
    GOAL("lexer index fits uint16_t",q,zero,65535);
    GOAL("resume state fits low byte",state,zero,255);
    GOAL("token after INVALID rejection",token,zero,tokens-1);
}

static void formatter(void) {
    start();
    // output <= i = source end of the previous token, initially zero.
    HYP(output,i,0); HYP(i,at,0); HYP(at,j,-1); HYP(j,n,0);
    GOAL("no separator: output + (j-at) <= j",output,at,0);
    GOAL("raw payload within destination",output,capacity,-1);
    // A fused head consumed '(' or adjacent words consumed whitespace.
    // In both cases at-i>=1. Cancel the identical payload length j-at.
    HYP(i,at,-1);
    GOAL("separator destination",output,capacity,-1);
    GOAL("separator: output + 1 + (j-at) <= j",output,at,-1);
    GOAL("payload destination after separator",output,capacity,-2);
    GOAL("reparse within byte limit",j,zero,max_bytes);
    // Separate formatter event loop: consumed events < count <= bytes.
    init(&v);
    int p=integer(&v), next=integer(&v), count=integer(&v), size=integer(&v);
    HYP(zero,p,0); HYP(p,count,-1); HYP(count,size,0); HYP(size,zero,max_bytes);
    STEP(next,p,1);
    GOAL("formatter event index",p,zero,max_bytes-1);
    GOAL("formatter rank decreases",p,next,-1);
    GOAL("formatter cursor bounded",next,count,0);
}

// Uninterpreted arrays: a frame survives arbitrary unrelated deeper stores.
// This is the induction step for nested push/pop and exact subtree ends.
static void structural(void) {
    init(&v);
    int a=fresh(&v), b=fresh(&v), index=fresh(&v), tail=fresh(&v);
    Array empty=array(1), push=store(&empty,a,index), nested=store(&push,b,tail);
    assume(&v,-equal(&v,a,b));
    int old=select_at(&v,&nested,a), top=select_at(&v,&nested,b);
    prove("saved frame survives deeper stores",equal(&v,old,index));
    prove("retrieved child is last pushed frame",equal(&v,top,tail));
    int old2=select_at(&v,&empty,b), new2=select_at(&v,&push,b);
    prove("patch preserves other node fields",equal(&v,old2,new2));

    // Congruence: same parser state and token imply the same action.
    init(&v);
    int s=fresh(&v), t=fresh(&v), s2=fresh(&v), t2=fresh(&v);
    assume(&v,equal(&v,s,s2)); assume(&v,equal(&v,t,t2));
    int left=app(&v,2,s,t), right=app(&v,2,s2,t2);
    prove("reparse action",equal(&v,left,right));
    int resume=app(&v,3,left,left), resume2=app(&v,3,right,right);
    prove("reparse saved continuation",equal(&v,resume,resume2));
}

// Bit-vector bounds bridge the mathematical cursor obligations to C unsigned
// arithmetic. Products are evaluated over their full inclusive domains.
static void word(const char *name, unsigned width, unsigned op, uint64_t hi,
                 uint64_t lo2, uint64_t hi2, uint64_t bound) {
    BV formula = {width,5,{{0,hi},{lo2,hi2}},{{X,0,0,0},{Y,0,0,0},
        {op,0,1,0},{LITERAL,0,0,bound},{ULE,2,3,0}}};
    init(&v);
    Word x=bits(&v,width), y=bits(&v,width);
    prove(name,predicate(&v,formula,x,y));
}

#ifdef PRODUCE
// Without strict guards the solver must find a replayable offending state.
static void counterexample(int safe) {
    assume(&v,-safe);
    solve(&v,&r);
    require(r.verdict == SAT && check(&v,&r), "missed weakened guard");
}
static void controls(void) {
    start(); counterexample(D(i,n,-1));               // read at EOF
    start(); counterexample(D(depth,zero,max_depth-1)); // push full
    start(); counterexample(D(zero,depth,-1));       // pop empty
    start(); HYP(i,at,0); HYP(at,j,0); HYP(j,n,0);
    counterexample(D(i,j,-1));                       // empty token
    start(); HYP(output,i,0); HYP(i,at,0);
    counterexample(D(output,at,-1));                  // extra space without credit
}
#endif

int main(void) {
#ifdef PRODUCE
    controls();
#endif
    indices();
    formatter();
    structural();
    word("arena allocation",64,MUL,max_bytes,sizeof(Event),sizeof(Event),
         (uint64_t)max_bytes*sizeof(Event));
    word("cursor and event increments",32,ADD,max_bytes-1,1,1,max_bytes);
    word("frame increments",32,ADD,max_depth-1,1,1,max_depth);
    word("even uncorrelated copy lengths cannot wrap",32,ADD,max_bytes,0,max_bytes,2*max_bytes);
    word("at most three linear scans",32,MUL,max_bytes,3,3,3*max_bytes);
    word("DFA row byte offset",32,MUL,dfa_size-1,512,512,512*(dfa_size-1));
#ifndef PRODUCE
    require(getchar()==EOF && !ferror(stdin),"trailing proof data");
    printf("vcs_replayed=%u vcs_proven_pct=%.2f\n",proved,100.0*proved/goals);
#endif
    return 0;
}
