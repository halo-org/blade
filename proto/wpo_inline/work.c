#include "wpo.h"

#define LIT(x) append(f,(Row){.op=K,.imm=(x)})
#define ONE(o,x) append(f,(Row){.op=(o),.n=1,.v={(x)}})
#define TWO(o,x,y) append(f,(Row){.op=(o),.n=2,.v={(x),(y)}})
#define THREE(o,x,y,z) append(f,(Row){.op=(o),.n=3,.v={(x),(y),(z)}})
#define CALLN(target,h,count,...) append(f,(Row){.op=CALL,.imm=(target),.hot=(h),.n=(count),.v={__VA_ARGS__}})
#define GO(label,count,...) append(f,(Row){.op=JUMP,.imm=(label),.n=(count),.v={__VA_ARGS__}})
#define IF(cond,t,e) append(f,(Row){.op=BR,.imm=(t),.other=(e),.n=1,.v={(cond)}})
#define PARAM(nth) append(f,(Row){.op=PARAM,.imm=(nth)})
#define BLOCKID(id) append(f,(Row){.op=BLOCK,.imm=(id)})
#define RETURN(x) ONE(RET,x)

/* Formal row IDs begin at one. The three exports all take (data,len,seed).
 * Pair results deliberately cross helper boundaries before promotion. */
void workload(Program *p) {
    Id digit = add_fn(p,4,true,false);
    Fn *f = &p->f[digit]; /* digit(byte, zero, radix, diagnostic_context) */
    Id val = TWO(SUB,1,2), valid = TWO(LT,val,3);
    RETURN(TWO(PAIR,val,valid));

    Id token = add_fn(p,3,true,false);
    f = &p->f[token]; /* match a pair of ASCII decimal digits */
    Id radix = LIT(10), z = LIT(0), one = LIT(1);
    Id a = CALLN(digit,1,4,TWO(BYTE,1,z),2,radix,3);
    Id b = CALLN(digit,1,4,TWO(BYTE,1,one),2,radix,3);
    Id hi = ONE(FST,a), lo = ONE(FST,b);
    valid = TWO(AND,ONE(SND,a),ONE(SND,b));
    val = TWO(ADD,TWO(MUL,hi,radix),lo);
    RETURN(TWO(PAIR,THREE(PICK,valid,val,z),valid));

    Id parser = add_fn(p,3,false,true);
    f = &p->f[parser]; f->labels = 3;
    z = LIT(0); one = LIT(1);
    GO(1,2,z,3);
    BLOCKID(1);
    Id i = PARAM(0), acc = PARAM(1);
    IF(TWO(LT,TWO(ADD,i,one),2),2,3);
    BLOCKID(2);
    Id parsed = CALLN(token,1,3,TWO(ADD,1,i),LIT(48),3);
    Id contribution = TWO(ADD,ONE(FST,parsed),ONE(SND,parsed));
    Id hash = TWO(ADD,TWO(MUL,acc,LIT(33)),contribution);
    GO(1,2,TWO(ADD,i,LIT(2)),hash);
    BLOCKID(3);
    RETURN(acc);

    Id next = add_fn(p,3,true,false);
    f = &p->f[next];
    RETURN(TWO(PAIR,TWO(BYTE,1,2),TWO(ADD,2,3)));
    Id mix = add_fn(p,2,false,false);
    f = &p->f[mix]; f->target = true;
    RETURN(TWO(ADD,TWO(MUL,1,1),2));
    Id other = add_fn(p,2,false,false);
    f = &p->f[other]; f->target = true;
    RETURN(TWO(XOR,1,2));
    Id apply = add_fn(p,3,false,false);
    f = &p->f[apply];
    Id callback = THREE(ICALL,1,2,3);
    f->r[callback].hot = true;
    RETURN(callback);
    Id slice = add_fn(p,3,false,true);
    f = &p->f[slice]; f->labels = 3;
    GO(1,2,LIT(0),3);
    BLOCKID(1);
    i = PARAM(0); acc = PARAM(1);
    IF(TWO(LT,i,2),2,3);
    BLOCKID(2);
    Id iter = CALLN(next,1,3,1,i,LIT(1));
    Id part = CALLN(apply,1,3,LIT(mix),ONE(FST,iter),i);
    GO(1,2,ONE(SND,iter),TWO(ADD,acc,part));
    BLOCKID(3);
    RETURN(acc);

    Id align = add_fn(p,2,false,false);
    f = &p->f[align];
    Id mask = TWO(SUB,LIT(0),2);
    RETURN(TWO(AND,TWO(ADD,1,TWO(SUB,2,LIT(1))),mask));
    Id reserve = add_fn(p,4,true,false);
    f = &p->f[reserve]; f->labels = 3;
    Id bytes = CALLN(align,0,2,2,4);
    Id end = TWO(ADD,1,bytes);
    valid = TWO(LT,end,3);
    IF(valid,1,2);
    BLOCKID(1);
    GO(3,1,end);
    BLOCKID(2);
    GO(3,1,bytes); /* rotate to a fresh page */
    BLOCKID(3);
    Id cursor = PARAM(0);
    RETURN(TWO(PAIR,cursor,valid));
    Id alloc = add_fn(p,3,true,false);
    f = &p->f[alloc];
    RETURN(CALLN(reserve,1,4,1,TWO(ADD,2,LIT(1)),3,LIT(8)));
    Id pool = add_fn(p,3,false,true);
    f = &p->f[pool]; f->labels = 3;
    z = LIT(0);
    GO(1,3,z,3,z);
    BLOCKID(1);
    i = PARAM(0); acc = PARAM(1); cursor = PARAM(2);
    IF(TWO(LT,i,2),2,3);
    BLOCKID(2);
    Id entry = CALLN(alloc,1,3,cursor,TWO(BYTE,1,i),LIT(4097));
    Id bumped = ONE(FST,entry);
    Id checksum = TWO(ADD,acc,TWO(XOR,bumped,ONE(SND,entry)));
    GO(1,3,TWO(ADD,i,LIT(1)),checksum,bumped);
    BLOCKID(3);
    RETURN(acc);
}
