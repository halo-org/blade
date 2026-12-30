#include "fixtures.h"
#include "traces.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Arena arena;
static Replay replay;
static size_t negatives, prefixes;

static void require(int ok, int line) {
    if (!ok) {
        fprintf(stderr, "failed at test.c:%d\n", line);
        exit(1);
    }
}
#define CHECK(cond) require(!!(cond), __LINE__)
#define VERIFY(g,p) check_goal(&(g), p, sizeof(p), &arena)
#define REJECT(g,p) do { CHECK(!VERIFY(g,p)); ++negatives; } while (0)
#define BAD(g,...) do { const uint8_t p[] = { __VA_ARGS__ }; REJECT(g,p); } while (0)

/* Restore the field after each edit so later cases see the original goal. */
typedef struct { uint8_t *field, value; int line; } Edit;
static void reject_edits(Fixture f, const Edit *edits, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        Edit e = edits[i];
        uint8_t saved = *e.field;
        *e.field = e.value;
        require(!check_goal(f.goal, f.proof, f.size, &arena), e.line);
        ++negatives;
        *e.field = saved;
    }
}
#define EDIT(field,v) { &(field), v, __LINE__ }
#define BAD_FIELDS(g,p,...) do { \
    const Edit edits[] = {__VA_ARGS__}; \
    reject_edits((Fixture)EXAMPLE(g,p), edits, COUNT(edits)); \
} while (0)

static void check_structure(void) {
    for (size_t i = 0; i < COUNT(examples); ++i) {
        const Fixture *f = &examples[i];
        memset(&arena,0xff,sizeof arena);
        CHECK(check_goal(f->goal, f->proof, f->size, &arena));
        for (size_t n = 0; n < f->size; ++n) {
            CHECK(!check_goal(f->goal, f->proof, n, &arena));
            ++prefixes;
        }
        Goal other = *f->goal;
        other.goal.neg ^= 1;
        CHECK(!check_goal(&other, f->proof, f->size, &arena));
        ++negatives;
    }
    printf("goal_fixtures=%zu goal_prefixes_rejected=%zu\n", COUNT(examples), prefixes);
    CHECK(!check_goal(NULL, refl, sizeof refl, &arena));
    CHECK(!check_goal(&reflexive, NULL, 0, &arena));
    CHECK(!check_goal(&reflexive, refl, sizeof refl, NULL));
    BAD(reflexive, 255,0);
    BAD(reflexive, REFL,0, REFL,0);
    BAD(reflexive, LOAD,0); /* stale saved slot */
    BAD(reflexive, SAVE);
    BAD(reflexive, TRANS,0);
    BAD(reflexive, HYP,0);
    BAD(reflexive, REFL,255);
    BAD(reflexive, REFL,0, STEP);
    BAD(reflexive, IH);
    Goal g = reflexive;
    BAD_FIELDS(g, refl,
        EDIT(g.objects,33), EDIT(g.atoms,33), EDIT(g.words,33), EDIT(g.hyps,33),
        EDIT(g.atom[0].op,255));
    g.atom[0].a = g.atom[0].b = 1; REJECT(g,refl);
    g = reflexive; g.obj[0].op = APP; REJECT(g,refl); /* recursive term */
    uint8_t over[3*(STACK+1)] = {0}, deep[2*(STACK+1)] = {0};
    for (unsigned i = 0; i <= STACK; ++i) {
        over[3*i] = deep[2*i] = REFL;
        over[3*i+2] = SAVE;
    }
    REJECT(reflexive,over);
    REJECT(reflexive,deep);
}

static void check_logic(void) {
    Goal g = resolution;
    g.hyp[1].neg = 0; REJECT(g,resolve); /* missing pivot */
    g = resolution; g.hyp[1].pos |= 1; REJECT(g,resolve); /* opposite pivot survives */
    BAD(implication, HYP,1, HYP,0, HYP,2, RUP,3,2,NEG,3);
    BAD(implication, HYP,0, HYP,1, RUP,2,2,NEG,3);
    BAD(implication, RUP,0,2,NEG,3);
    BAD(implication, RUP,3,2,NEG,3);
    BAD(implication, HYP,0, RUP,1,1,255);
    g = implication; g.goal = (Clause){0,0};
    BAD(g, HYP,0, HYP,1, HYP,2, RUP,3,0);
    g = implication; g.hyp[2].pos = 4; REJECT(g,rup); /* satisfied, not conflict */
    g = predicate;
    BAD_FIELDS(g, substitute,
        EDIT(g.obj[4].symbol,g.obj[4].symbol+1), EDIT(g.obj[3].arg,1),
        EDIT(g.atom[7].a,g.atom[7].a+1), EDIT(g.atom[6].b,7),
        EDIT(g.atom[2].a,2), EDIT(g.atom[1].a,2));
    g.hyp[0] = (Clause){0,1}; REJECT(g,substitute);
    g = predicate; g.hyp[0].pos |= 2; REJECT(g,substitute);
    g = predicate; g.goal.pos = 1; BAD(g,REFL,0); /* bogus equality */
    BAD(resolution, REFL,4); /* proposition is not an equality */
    BAD(reflexive, FARKAS,0,0);
    BAD(reflexive, BLAST,0,1);
    g = (Goal){ .atoms=32, .hyps=1, .goal={POS(31),0}, .hyp={{POS(31),0}} };
    for (int i = 0; i < 32; ++i) g.atom[i].op = PROP;
    const uint8_t high[] = {HYP,0, RUP,1,1,31};
    CHECK(VERIFY(g,high));
    g.atoms--; REJECT(g,high);
}

/* In a chain of six implications, negating the conclusion fixes both
   ends. Only a link at an exposed end is unit. Thus either end can be
   peeled five times, and the last link must give a conflict. Enumerate
   all 6! hint orders for every polarity of the seven propositions. */
static void check_rup_orders(void) {
    const uint8_t vars[] = {31, 1, 30, 15, 16, 7, 0};
    Goal g = {.atoms=MAX, .hyps=6};
    for (unsigned i=0; i<MAX; ++i) g.atom[i].op = PROP;
    unsigned valid=0, invalid=0;
    for (unsigned signs=0; signs<128; ++signs) {
        uint8_t lits[7];
        for (unsigned i=0; i<7; ++i) lits[i] = vars[i] | (signs & POS(i) ? NEG : 0);
        for (unsigned i=0; i<6; ++i) {
            uint32_t a=POS(vars[i]), b=POS(vars[i+1]);
            uint32_t pos=(lits[i] & NEG ? a : 0) | (lits[i+1] & NEG ? 0 : b);
            g.hyp[i] = (Clause){pos,(a | b) ^ pos};
        }
        uint32_t ends = POS(vars[0]) | POS(vars[6]);
        g.goal = (Clause){(g.hyp[0].pos | g.hyp[5].pos) & ends,
                          (g.hyp[0].neg | g.hyp[5].neg) & ends};
        uint8_t proof[] = {HYP,0, HYP,0, HYP,0, HYP,0, HYP,0, HYP,0,
                           RUP,6,2,lits[0]^NEG,lits[6]};
        for (unsigned order=0; order<720; ++order) {
            uint8_t links[] = {0,1,2,3,4,5};
            unsigned rank=order;
            int ok=1;
            for (unsigned n=6; n; --n) {
                unsigned k=rank%n;
                rank /= n;
                if (k && k+1<n) ok=0;
                proof[2*(6-n)+1]=links[k];
                if (k+1<n) memmove(links+k,links+k+1,n-k-1);
            }
            CHECK(VERIFY(g,proof) == (ok ? 7u : 0u));
            if (ok) ++valid; else ++invalid;
        }
    }
    CHECK(valid == 128*32 && invalid == 128*(720-32));
    negatives += invalid;
    printf("rup_orders_valid=%u rup_orders_invalid=%u\n",valid,invalid);
}

/* A entails B and C, both are needed to derive D, then D entails E.
   With E false this set is minimally inconsistent. A proper hint prefix
   must expose exactly one new variable per clause. The last one conflicts.
   Flipping any one premise literal leaves a countermodel. */
static void check_fork(void) {
    const Clause rows[] = {{1,0},{2,1},{4,1},{8,6},{16,8}};
    Goal g = {.atoms=5, .hyps=5};
    for (unsigned i=0; i<5; ++i) g.atom[i].op=PROP;
    size_t before=negatives, valid=0;
    for (unsigned sign=0; sign<32; ++sign) {
        for (unsigned i=0; i<5; ++i) {
            unsigned flip=(rows[i].pos | rows[i].neg) & sign;
            g.hyp[i]=(Clause){rows[i].pos ^ flip,rows[i].neg ^ flip};
        }
        g.goal=(Clause){16 & ~sign,16 & sign};
        for (unsigned order=0; order<120; ++order) {
            uint8_t p[]={HYP,0,HYP,0,HYP,0,HYP,0,HYP,0,RUP,5,1,sign & 16 ? NEG|4 : 4};
            unsigned seen=16, rank=order, ids[]={0,1,2,3,4};
            int ok=1;
            for (unsigned n=5; n; --n) {
                unsigned k=rank%n, id=ids[k];
                ids[k]=ids[n-1]; rank/=n;
                p[2*(5-n)+1]=id;
                unsigned fresh=(rows[id].pos | rows[id].neg) & ~seen;
                if (n>1 && (!fresh || (fresh & (fresh-1)))) ok=0;
                seen |= fresh;
            }
            if (!ok) { REJECT(g,p); continue; }
            CHECK(VERIFY(g,p)==6);
            ++valid;
            for (unsigned i=0; i<5; ++i) {
                Clause saved=g.hyp[i];
                for (unsigned v=1; v<32; v*=2) if (v & (saved.pos | saved.neg)) {
                    g.hyp[i]=(Clause){saved.pos ^ v,saved.neg ^ v};
                    REJECT(g,p);
                }
                g.hyp[i]=saved;
            }
        }
    }
    CHECK(valid==32*16 && negatives-before==32*(120-16)+10*valid);
}

/* The only possible common endpoint is x=t. The second inequality
   excludes it by one unit. Encode either side as an integer negation. */
static void check_intervals(void) {
    const int32_t limits[]={INT32_MIN/255,0,INT32_MAX/255};
    const int scales[]={1,127,128,254,255};
    size_t before=negatives, valid=0;
    for (unsigned axis=1; axis<=2*DIM; ++axis)
    for (size_t i=0; i<COUNT(limits); ++i)
    for (size_t j=0; j<COUNT(scales); ++j)
    for (unsigned signs=0; signs<4; ++signs) {
        int32_t t=limits[i], a=255, b=scales[j];
        Goal g={.atoms=2,.hyps=2,.atom={GE(-a*t), GE(b*t-1)},.hyp={{1,0},{2,0}}};
        g.atom[0].linear[axis]=a;
        g.atom[1].linear[axis]=-b;
        for (unsigned k=0; k<2; ++k) if (signs & POS(k)) {
            g.hyp[k]=(Clause){0,POS(k)};
            g.atom[k].linear[0]=-1-g.atom[k].linear[0];
            g.atom[k].linear[axis]*=-1;
        }
        uint8_t p[]={HYP,0,HYP,1,FARKAS,FALSE,2,b,a};
        CHECK(VERIFY(g,p)==3);
        ++valid;
        BAD_FIELDS(g,p,EDIT(p[7],b-1),EDIT(p[8],a-1),EDIT(p[6],1),EDIT(p[6],3));
        /* A free neighboring coordinate permits both inequalities. */
        unsigned other=axis%(2*DIM)+1;
        for (unsigned k=0; k<2; ++k) {
            g.atom[k].linear[other]=1; REJECT(g,p);
            g.atom[k].linear[other]=-1; REJECT(g,p);
            g.atom[k].linear[other]=0;
        }
        g.atom[1].linear[0] += signs & 2 ? -1 : 1;
        REJECT(g,p);
    }
    CHECK(valid==360 && negatives-before==9*valid);
}

/* x >= t, y >= x + d, y < t + d. Different scales on the three
   constraints force the coefficients of both coordinates to cancel.
   Moving the upper endpoint by one admits (t,t+d) regardless of sign. */
static void check_translated_intervals(void) {
    const int32_t limits[]={INT32_MIN/32,0,INT32_MAX/32};
    size_t valid=0, before=negatives;
    for (unsigned x=1; x<=2*DIM; ++x)
    for (unsigned y=1; y<=2*DIM; ++y) if (x!=y)
    for (size_t i=0; i<COUNT(limits); ++i)
    for (int d=-2; d<=2; d+=2)
    for (unsigned signs=0; signs<8; ++signs) {
        int32_t t=limits[i];
        Goal g={.atoms=3,.hyps=3,.hyp={{1,0},{2,0},{4,0}},
                .atom={GE(-3*t),GE(-5*d),GE(17*(t+d)-1)}};
        g.atom[0].linear[x]=3;
        g.atom[1].linear[x]=-5;
        g.atom[1].linear[y]=5;
        g.atom[2].linear[y]=-17;
        for (unsigned k=0; k<3; ++k) if (signs & POS(k)) {
            g.hyp[k]=(Clause){0,POS(k)};
            g.atom[k].linear[0]=-1-g.atom[k].linear[0];
            g.atom[k].linear[x]*=-1;
            g.atom[k].linear[y]*=-1;
        }
        uint8_t p[]={HYP,0,HYP,1,HYP,2,FARKAS,FALSE,3,85,51,15};
        CHECK(VERIFY(g,p)==4);
        ++valid;
        BAD_FIELDS(g,p,EDIT(p[9],84),EDIT(p[10],50),EDIT(p[11],14));
        g.atom[2].linear[0] += signs & 4 ? -1 : 1;
        REJECT(g,p);
    }
    CHECK(valid==2160 && negatives-before==4*valid);
    printf("affine_valid=%zu affine_invalid=%zu\n",valid,negatives-before);
}

/* x >= t, y >= 2x + 3, z >= y - 5 imply 105(z - 2t + 2) >= 0.
   The point (t,2t+3,2t-2) attains equality. Check both directions of
   the one-unit target edit, even when the target itself is negated. */
static void check_scaled_post(void) {
    const int32_t limits[]={INT32_MIN/256,0,INT32_MAX/256};
    size_t before=negatives, valid=0;
    for (unsigned x=1; x<=2*DIM; ++x)
    for (unsigned y=1; y<=2*DIM; ++y) if (y!=x)
    for (unsigned z=1; z<=2*DIM; ++z) if (z!=x && z!=y)
    for (size_t i=0; i<COUNT(limits); ++i)
    for (unsigned signs=0; signs<16; ++signs) {
        int32_t t=limits[i];
        Goal g={.atoms=4,.hyps=3,.hyp={{1,0},{2,0},{4,0}},.goal={8,0},
                .atom={GE(-2*t),GE(-9),GE(25),GE(105*(2-2*t))}};
        g.atom[0].linear[x]=2;
        g.atom[1].linear[x]=-6;
        g.atom[1].linear[y]=3;
        g.atom[2].linear[y]=-5;
        g.atom[2].linear[z]=5;
        g.atom[3].linear[z]=105;
        for (unsigned k=0; k<4; ++k) if (signs & POS(k)) {
            Clause *c=k==3 ? &g.goal : &g.hyp[k];
            *c=(Clause){0,POS(k)};
            for (unsigned j=0; j<=2*DIM; ++j) g.atom[k].linear[j]*=-1;
            --g.atom[k].linear[0];
        }
        uint8_t p[]={HYP,0,HYP,1,HYP,2,FARKAS,signs & 8 ? NEG|3 : 3,3,105,35,21};
        CHECK(VERIFY(g,p)==4);
        ++valid;
        BAD_FIELDS(g,p,EDIT(p[9],104),EDIT(p[10],34),EDIT(p[11],20));
        /* A free coordinate must not vanish from any premise or the post. */
        unsigned free_axis=1;
        while (free_axis==x || free_axis==y || free_axis==z) ++free_axis;
        for (unsigned k=0; k<4; ++k) {
            g.atom[k].linear[free_axis]=1;
            REJECT(g,p);
            g.atom[k].linear[free_axis]=0;
        }
        int delta=signs & 8 ? -1 : 1;
        g.atom[3].linear[0]-=delta; REJECT(g,p);
        g.atom[3].linear[0]+=2*delta;
        CHECK(VERIFY(g,p)==4);
    }
    CHECK(valid==5760 && negatives-before==8*valid);
    printf("scaled_posts=%zu scaled_rejected=%zu\n",2*valid,negatives-before);
}

/* For either sign of each objective coefficient the minimum over a box
   lies at a corner. Enumerate the corners independently of the three
   bounds chosen by the certificate. Moving the minimum by one turns
   that corner into a counterexample. */
static void check_box_posts(void) {
    const int32_t boxes[][3][2]={
        {{-1,1},{0,127},{-259,0}},
        {{INT32_MIN/512,INT32_MIN/1024},{11,19},{INT32_MAX/1024,INT32_MAX/512}}
    };
    const int weight[]={2,127,255};
    size_t valid=0, before=negatives;
    for (unsigned x=1; x<=2*DIM; ++x)
    for (unsigned y=x+1; y<=2*DIM; ++y)
    for (unsigned z=y+1; z<=2*DIM; ++z)
    for (size_t box=0; box<COUNT(boxes); ++box)
    for (unsigned signs=0; signs<8; ++signs)
    for (unsigned neg=0; neg<16; ++neg) {
        unsigned axis[]={x,y,z};
        Goal g={.atoms=7,.hyps=6,.goal={64,0}};
        uint8_t p[]={HYP,0,HYP,2,HYP,4,FARKAS,6,3,2,127,255};
        for (unsigned k=0; k<3; ++k) {
            int upper=(signs>>k)&1;
            p[2*k+1]+=upper;
            g.atom[6].linear[axis[k]]=upper ? -weight[k] : weight[k];
            for (unsigned end=0; end<2; ++end) {
                unsigned id=2*k+end;
                int scale=end ? -1 : 1;
                g.hyp[id].pos=POS(id);
                g.atom[id].linear[0]=-scale*boxes[box][k][end];
                g.atom[id].linear[axis[k]]=scale;
            }
        }
        int32_t minimum=INT32_MAX;
        for (unsigned corner=0; corner<8; ++corner) {
            int32_t sum=0;
            for (unsigned k=0; k<3; ++k)
                sum+=g.atom[6].linear[axis[k]]*boxes[box][k][(corner>>k)&1];
            if (sum<minimum) minimum=sum;
        }
        g.atom[6].linear[0]=-minimum;
        for (unsigned i=0; i<7; ++i) {
            g.atom[i].op=GE;
            if (!(neg & POS(i/2))) continue;
            Clause *c=i==6 ? &g.goal : &g.hyp[i];
            *c=(Clause){0,POS(i)};
            for (unsigned j=0; j<=2*DIM; ++j) g.atom[i].linear[j]*=-1;
            --g.atom[i].linear[0];
        }
        if (neg & 8) p[7]|=NEG;
        CHECK(VERIFY(g,p)==4);
        ++valid;
        for (unsigned k=0; k<3; ++k) {
            BAD_FIELDS(g,p,EDIT(p[2*k+1],p[2*k+1]^1),EDIT(p[9+k],weight[k]-1));
            /* Widen just the selected face. One step out from the old
               minimizing corner now meets every premise but not the post. */
            int32_t *face=&g.atom[p[2*k+1]].linear[0];
            int delta=(neg & POS(k)) ? -1 : 1;
            *face+=delta;
            REJECT(g,p);
            *face-=delta;
        }
        g.atom[6].linear[0]+=(neg & 8) ? 1 : -1;
        REJECT(g,p);
    }
    CHECK(valid==5120 && negatives-before==10*valid);
    printf("box_posts=%zu box_rejected=%zu\n",valid,negatives-before);
}

/* Substitute a list into the tail on both sides of the length rule.
   The other list and the head element are independent of that binder. */
static void check_length_instances(void) {
    size_t before=negatives, valid=0;
    for (unsigned formal=0; formal<5; ++formal)
    for (unsigned actual=0; actual<5; ++actual) if (actual!=formal)
    for (unsigned other=0; other<5; ++other) if (other!=formal && other!=actual) {
        Goal g={.objects=17,.atoms=2,.goal={2,0},.atom={E(9,11),E(14,16)}};
        for (unsigned i=0; i<5; ++i) g.obj[i].op=LIST;
        g.obj[5].op=g.obj[6].op=OBJ;
        for (unsigned i=7; i<=12; i+=5) {
            g.obj[i]=(Object){CAT,other,i==7 ? formal : actual};
            g.obj[i+1]=(Object){CONS,5,i};
            g.obj[i+2]=(Object){LEN,0,i+1};
            g.obj[i+3]=(Object){LEN,0,i};
            g.obj[i+4]=(Object){SUCC,0,i+3};
        }
        uint8_t p[]={DEF,0,INST,1,formal,actual};
        CHECK(VERIFY(g,p)==2);
        ++valid;
        BAD_FIELDS(g,p,EDIT(p[4],other),EDIT(p[5],other),EDIT(p[5],5),
                   EDIT(g.obj[12].symbol,actual),EDIT(g.obj[13].symbol,6),
                   EDIT(g.obj[13].arg,7),EDIT(g.obj[15].arg,7),EDIT(g.obj[16].arg,10));

        /* Instantiate the other list with the same value. Both sides
           now contain the shared tail xs ++ xs. Its length is one less
           than the length after prepending an element, even for xs=[]. */
        g.objects=22;
        g.obj[17]=(Object){CAT,actual,actual};
        g.obj[18]=(Object){CONS,5,17};
        g.obj[19]=(Object){LEN,0,18};
        g.obj[20]=(Object){LEN,0,17};
        g.obj[21]=(Object){SUCC,0,20};
        g.atoms=4;
        g.atom[2]=(Atom)E(19,21);
        g.atom[3]=(Atom)E(21,19);
        g.goal=(Clause){POS(3),0};
        uint8_t both[]={DEF,0,INST,1,formal,actual,INST,2,other,actual,SYM,3};
        CHECK(VERIFY(g,both)==4);
        g.atom[3]=(Atom)E(20,19);
        REJECT(g,both);
    }
    CHECK(valid==60 && negatives-before==9*valid);
}

/* Instantiate x in a DAG of repeated x+x or xs++xs expressions. Each
   incoming edge must target the same substituted child, even on a node
   that is shared at every level. Keep all edited terms well sorted. */
static void check_shared_instances(void) {
    const uint8_t proof[]={REFL,0,INST,1,0,1};
    size_t before=negatives, valid=0;
    for (unsigned type=NAT; type<=LIST; ++type) {
        Goal g={.atoms=2,.goal={2,0},.obj={{.op=type},{.op=type}}};
        for (unsigned i=2; i<MAX; i+=2) {
            unsigned op=type==NAT ? PLUS : CAT;
            g.obj[i]=(Object){op,i-2,i-2};
            g.obj[i+1]=(Object){op,i-1,i-1};
            g.objects=i+2;
            g.atom[0]=(Atom)E(i,i);
            g.atom[1]=(Atom)E(i+1,i+1);
            CHECK(VERIFY(g,proof)==2);
            ++valid;
            for (unsigned j=3; j<=i+1; j+=2)
                BAD_FIELDS(g,proof,EDIT(g.obj[j].arg,j-3),EDIT(g.obj[j].symbol,j-3));
        }
    }
    CHECK(valid==30 && negatives-before==480);
}

static void check_arithmetic(void) {
    Goal g = arithmetic;
    g.atom[2].linear[0] = -1; REJECT(g,bounds); /* equality is not strict */
    g = arithmetic; g.atom[0].op = PROP; REJECT(g,bounds);
    g = arithmetic; g.hyp[0].neg = 1; REJECT(g,bounds);
    BAD(arithmetic, HYP,0, HYP,1, HYP,2, FARKAS,FALSE,3,1,1,1);
    BAD(arithmetic, HYP,0, HYP,1, HYP,2, FARKAS,FALSE,3,0,1,1);
    BAD(arithmetic, FARKAS,FALSE,0);
    BAD(arithmetic, FARKAS,FALSE,255);
    g = (Goal){.atoms=2, .hyps=1, .atom={GE(0,INT32_MIN), GE(0,INT32_MIN)},
                 .hyp={{0,1}}, .goal={0,2}};
    const uint8_t negative[] = {HYP,0, FARKAS,NEG|1,1,1};
    CHECK(VERIFY(g,negative));
    g.goal = (Clause){0,0};
    BAD(g, HYP,0, FARKAS,FALSE,1,254); /* 32-bit sum would wrap */
    g = invariant; g.atom[6].linear[4]++; REJECT(g,induct); /* wrong priming */
    g = invariant; g.atom[4].linear[0]++; REJECT(g,induct); /* false step */
    g = invariant; g.atom[1].linear[0]++; REJECT(g,induct); /* false base */
    g = invariant;
    BAD_FIELDS(g, induct, EDIT(g.next,255), EDIT(g.split,6), EDIT(g.split,1));
    BAD(invariant, HYP,0, HYP,1, FARKAS,2,2,1,1); /* base alone */
    g.hyps = 2; g.hyp[0].pos = 64; g.hyp[1].pos = 4;
    BAD(g, HYP,1, STEP, HYP,0); /* using base in step */
    BAD(g, HYP,0, SAVE, HYP,1, STEP, LOAD,0);
}

extern uint64_t lea_scaled(uint64_t), lea_pair(uint64_t);
extern const uint8_t scaled_bytes[], pair_bytes[];

static void check_machine(void) {
    const uint8_t scaled[] = {0x48,0x8d,0x04,0x7d,0,0,0,0,0xc3};
    const uint8_t pair[] = {0x48,0x8d,0x04,0x3f,0xc3};
    CHECK(!memcmp(scaled, scaled_bytes, sizeof scaled));
    CHECK(!memcmp(pair, pair_bytes, sizeof pair));
    uint64_t x = 1;
    const uint64_t edge[] = {0,1,INT64_MAX,POS(31),UINT64_C(1)<<63,UINT64_MAX};
    for (unsigned i = 0; i < 100000; ++i) {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        uint64_t v = i < COUNT(edge) ? edge[i] : x;
        CHECK(lea_scaled(v) == (v << 1));
        CHECK(lea_pair(v) == (v + v));
        uint64_t y = x * UINT64_C(37);
        CHECK((v+y < v) == (~v < y));
    }
}

static void check_bitvectors(void) {
    Goal g = overflow;
    g.goal.pos = 2;
    const uint8_t add_flag[] = {BLAST,1,0x81};
    CHECK(VERIFY(g,add_flag));
    g = overflow;
    BAD_FIELDS(g, carries,
        EDIT(g.word[3].op,ADD), EDIT(g.word[1].a,4), EDIT(g.word[3].a,3),
        EDIT(g.word[2].b,2), EDIT(g.word[4].op,DOUBLE), EDIT(g.word[0].op,255),
        EDIT(g.atom[0].a,0), EDIT(g.atom[0].a,6));
    BAD(overflow, BLAST,0,0x80); /* missing first tuple */
    BAD(overflow, BLAST,0,1); /* not closed under carry-out */
    BAD(x86, BLAST,0,0x19); /* nonexistent carry slot */
    g = x86; g.word[2].op = SUB; REJECT(g,scale);
    g = (Goal){.words=6, .atoms=1, .goal={1,0},
        .word={VAR(0), VAR(1), WORD(AND,0,1), WORD(XOR,0,2),
               WORD(NOT,1,0), WORD(AND,0,4)}, .atom={ATOM(WORD_EQ,3,5)}};
    const uint8_t mask[] = {BLAST,0,1};
    CHECK(VERIFY(g,mask));
    g.word[3].op = OR; REJECT(g,mask);
    g = (Goal){.words=4, .atoms=1, .goal={1,0}, .atom={ATOM(WORD_EQ,3,0)},
        .word={VAR(0), {.op=CONST,.constant=0xa1230000b4567890ULL},
               WORD(ADD,0,1), WORD(SUB,2,1)}};
    CHECK(VERIFY(g,scale)); /* (x+c)-c = x */
    g.word[3].b = 0;
    Goal wrong = overflow;
    wrong.word[5].b = 0; /* ~x <u x is not the overflow test */
    for (unsigned i = 0; i < 256; ++i) {
        const uint8_t p[] = {BLAST,0,i};
        CHECK(!VERIFY(g,p));
        CHECK(!VERIFY(wrong,p));
    }
    puts("false_equation_masks_rejected=512 x86_hardware_pairs=100000");
}

/* A carry from adding c and a borrow from subtracting the same c
   coincide at every bit, in either order. Flipping just one bit in
   the second constant gives a nonzero difference even for input zero. */
static void check_inverse_words(void) {
    const uint64_t values[]={0,UINT64_MAX,UINT64_C(0xaaaaaaaa55555555),UINT64_C(1)<<63};
    size_t before=negatives;
    for (unsigned sub=0; sub<=1; ++sub) for (size_t i=0; i<COUNT(values); ++i) {
        Goal g={.words=5,.atoms=1,.atom={ATOM(WORD_EQ,4,0)},.goal={1,0},
            .word={VAR(0),{.op=CONST,.constant=values[i]},WORD(sub ? SUB : ADD,0,1),
                   {.op=CONST,.constant=values[i]},WORD(sub ? ADD : SUB,2,3)}};
        CHECK(VERIFY(g,scale)==1);
        for (unsigned bit=0; bit<64; ++bit) {
            g.word[3].constant=values[i] ^ (UINT64_C(1)<<bit);
            REJECT(g,scale);
        }
    }
    CHECK(negatives-before==2*COUNT(values)*64);
}

/* (x << 1) - x = x modulo 2^64. The shifted-out bit and the borrow
   are identical at every position, including the final flag. Only
   tuples 00 and 11 may occur, and each is reachable. */
static void check_shift_borrow(void) {
    Goal g={.words=5,.atoms=2,.word={VAR(0),{.op=CONST},WORD(XOR,0,1),
            WORD(DOUBLE,0,0),WORD(SUB,3,2)},.atom={ATOM(WORD_EQ,4,0),ATOM(FLAG_EQ,3,4)}};
    size_t before=negatives;
    for (unsigned id=0; id<2; ++id) {
        g.goal.pos=POS(id);
        g.word[1].constant=0;
        for (unsigned mask=0; mask<256; ++mask) {
            uint8_t p[]={BLAST,id,mask};
            if (mask==9) CHECK(VERIFY(g,p)==1);
            else REJECT(g,p);
        }
        /* x=0 witnesses both failed claims for each nonzero subtrahend. */
        const uint8_t p[]={BLAST,id,9};
        for (unsigned i=0; i<64; ++i) {
            g.word[1].constant=UINT64_C(1)<<i;
            REJECT(g,p);
        }
    }
    CHECK(negatives-before==2*(255+64));
}

/* Exercise bytecode dispatch and index checks against known false goals.
   A countermodel for the first has P,Q,R,S,T all true. For the second,
   x=y=0 satisfies the weakened assumptions. */
static void mutations(void) {
    Goal logic = resolution, lia = arithmetic;
    logic.goal = (Clause){0,16};
    lia.atom[2].linear[0] = -1;
    const Fixture invalid[] = {EXAMPLE(logic,resolve), EXAMPLE(lia,bounds)};
    unsigned count = 0;
    for (unsigned i = 0; i < COUNT(invalid); ++i) {
        Fixture f = invalid[i];
        uint8_t buf[sizeof resolve];
        CHECK(f.size <= sizeof buf);
        memcpy(buf, f.proof, f.size);
        for (unsigned j = 0; j < f.size; ++j) {
            for (unsigned v = 0; v < 256; ++v) if (v != f.proof[j]) {
                buf[j] = v;
                CHECK(!check_goal(f.goal, buf, f.size, &arena));
                ++count;
            }
            buf[j] = f.proof[j];
        }
    }
    CHECK(count >= 9435);
    printf("false_goal_mutations_rejected=%u\n", count);
}

static int holds(Clause c, unsigned model) {
    return (c.pos & model) || (c.neg & ~model);
}

/* Six facts feed five binary conjunctions. A gate consumes each child
   separately and saves the partially resolved clause between them.
   Complementing an atom reverses the required operand order at its use. */
static void check_resolution_tree(void) {
    const unsigned children[][2]={{0,1},{2,3},{4,5},{6,7},{8,9}};
    enum { LEAVES=6, NODES=11, ROOT=NODES-1 };
    size_t before=negatives;
    for (unsigned sign=0; sign<POS(NODES); ++sign) {
        Goal g={.atoms=NODES,.hyps=NODES};
        uint8_t p[3*NODES+7*ROOT+2];
        unsigned slot[NODES], uses[ROOT], n=0, saved=0, edges=0;
        for (unsigned i=0; i<NODES; ++i) {
            g.atom[i].op=PROP;
            Clause row={POS(i),0};
            p[n++]=HYP; p[n++]=i; p[n++]=SAVE;
            slot[i]=saved++;
            if (i>=LEAVES) for (unsigned j=0; j<2; ++j) {
                unsigned k=children[i-LEAVES][j];
                row.neg |= POS(k);
                unsigned reversed=sign & POS(k);
                uses[edges++]=n;
                p[n++]=LOAD; p[n++]=reversed ? slot[i] : slot[k];
                p[n++]=LOAD; p[n++]=reversed ? slot[k] : slot[i];
                p[n++]=RES; p[n++]=k; p[n++]=SAVE;
                slot[i]=saved++;
            }
            unsigned flip=sign & (row.pos|row.neg);
            g.hyp[i]=(Clause){row.pos^flip,row.neg^flip};
        }
        g.goal=(Clause){POS(ROOT) & ~sign,POS(ROOT) & sign};
        p[n++]=LOAD; p[n++]=slot[ROOT];
        CHECK(n==sizeof p && edges==ROOT && VERIFY(g,p)==63);
        for (unsigned i=0; i<edges; ++i) {
            uint8_t *at=p+uses[i];
            BAD_FIELDS(g,p,EDIT(at[1],at[3]),EDIT(at[3],at[1]),EDIT(at[5],ROOT));
        }
        /* Reverse one conclusion. Evaluate all gates in source order,
           independently of the proof slots, to witness a false root. */
        for (unsigned cut=0; cut<NODES; ++cut) {
            unsigned values=0;
            for (unsigned i=0; i<NODES; ++i) {
                if (i==cut) continue;
                if (i<LEAVES || ((values & POS(children[i-LEAVES][0])) &&
                                 (values & POS(children[i-LEAVES][1])))) values |= POS(i);
            }
            Clause row=g.hyp[cut];
            g.hyp[cut]=(Clause){row.pos^POS(cut),row.neg^POS(cut)};
            CHECK(!holds(g.goal,values^sign));
            for (unsigned i=0; i<NODES; ++i) CHECK(holds(g.hyp[i],values^sign));
            REJECT(g,p);
            g.hyp[cut]=row;
        }
    }
    CHECK(negatives-before==POS(NODES)*(3*ROOT+NODES));
    printf("resolution_trees=%u tree_rejected=%zu\n",POS(NODES),negatives-before);
}

/* Prove A => D once, then use it together with E => A and E => !D to
   derive !E. Both saved slots must be loaded in order. Every premise
   literal is essential: exhibit a model of the altered set with E true. */
static void check_learned_rup(void) {
    const unsigned id[]={31,0,16,15,7};
    const Clause chain[]={{2,1},{4,1},{8,6},{1,16},{0,24}};
    size_t before=negatives;
    Goal g={.atoms=MAX,.hyps=5};
    for (unsigned i=0; i<MAX; ++i) g.atom[i].op=PROP;
    for (unsigned sign=0; sign<32; ++sign) {
        uint8_t lit[5];
        uint32_t models[32]={0};
        for (unsigned i=0; i<5; ++i) {
            lit[i]=id[i] | (sign & POS(i) ? NEG : 0);
            for (unsigned m=0; m<32; ++m) if (m & POS(i)) models[m] |= POS(id[i]);
        }
        for (unsigned i=0; i<5; ++i) {
            unsigned used=chain[i].pos | chain[i].neg;
            g.hyp[i]=(Clause){models[chain[i].pos ^ (sign & used)],
                              models[chain[i].neg ^ (sign & used)]};
        }
        g.goal=(Clause){models[sign & 16],models[~sign & 16]};
        uint8_t p[]={HYP,3,SAVE,HYP,0,HYP,1,HYP,2,RUP,3,2,lit[0]^NEG,lit[3],SAVE,
                     LOAD,0,LOAD,1,HYP,4,RUP,3,1,lit[4]^NEG};
        CHECK(VERIFY(g,p)==11);
        BAD_FIELDS(g,p,EDIT(p[16],1),EDIT(p[18],0),EDIT(p[18],2),
                   EDIT(p[12],lit[0]),EDIT(p[13],lit[3]^NEG));
        for (unsigned i=0; i<5; ++i) for (unsigned j=0; j<5; ++j) {
            uint32_t b=POS(id[j]);
            Clause saved=g.hyp[i];
            if (!(b & (saved.pos | saved.neg))) continue;
            g.hyp[i]=(Clause){saved.pos ^ b,saved.neg ^ b};
            int witness=0;
            for (unsigned m=0; m<32; ++m) {
                int valid=!holds(g.goal,models[m]);
                for (unsigned k=0; k<5; ++k) valid &= holds(g.hyp[k],models[m]);
                witness |= valid;
            }
            CHECK(witness);
            REJECT(g,p);
            g.hyp[i]=saved;
        }
    }
    CHECK(negatives-before==32*(5+11));
}

/* Learn !A or E and !B or E from two separate forks. With each learned
   clause false, its first two premises are units and the third is binary.
   The same holds for the final three hints under !E. Only the binary
   clause cannot start a hint list. Check every order at all three sites. */
static void check_joined_rup(void) {
    const Clause rows[]={{4,1},{8,1},{64,12},{16,2},{32,2},{64,48},{3,0}};
    const uint8_t order[][3]={{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}};
    Goal g={.atoms=7,.hyps=7};
    size_t valid=0, before=negatives;
    for (unsigned sign=0; sign<128; ++sign) {
        for (unsigned i=0; i<7; ++i) {
            unsigned flip=sign & (rows[i].pos | rows[i].neg);
            g.hyp[i]=(Clause){rows[i].pos ^ flip,rows[i].neg ^ flip};
            g.atom[i].op=PROP;
        }
        g.goal=(Clause){64 & ~sign,64 & sign};
        uint8_t e=sign & 64 ? NEG|6 : 6;
        for (unsigned a=0; a<6; ++a)
        for (unsigned b=0; b<6; ++b)
        for (unsigned c=0; c<6; ++c) {
            /* Do not count permutations of unreachable later proofs. */
            if (order[a][0]==2 && (b || c)) continue;
            if (order[b][0]==2 && c) continue;
            uint8_t p[]={HYP,0,HYP,0,HYP,0,RUP,3,2,sign & 1 ? 0 : NEG,e,SAVE,
                         HYP,0,HYP,0,HYP,0,RUP,3,2,sign & 2 ? 1 : NEG|1,e,SAVE,
                         LOAD,0,LOAD,1,HYP,6,RUP,3,1,e};
            for (unsigned i=0; i<3; ++i) {
                p[1+2*i]=order[a][i];
                p[13+2*i]=3+order[b][i];
                unsigned hint=order[c][i];
                p[24+2*i]=hint==2 ? HYP : LOAD;
                p[25+2*i]=hint==2 ? 6 : hint;
            }
            if (order[a][0]==2 || order[b][0]==2 || order[c][0]==2) REJECT(g,p);
            else { CHECK(VERIFY(g,p)==14); ++valid; }
            if (!a && !b && !c)
                BAD_FIELDS(g,p,EDIT(p[25],1),EDIT(p[27],0),EDIT(p[27],2),EDIT(p[29],5));
        }
    }
    CHECK(valid==128*64 && negatives-before==128*(2 + 4*2 + 16*2 + 4));
    printf("joined_rup=%zu joined_rejected=%zu\n",valid,negatives-before);
}

/* A or B, A => C, B => D, C => E, D => E, E => F. Start with the
   32 models of !F. Under a unit hint exactly half the live models
   survive. The final hint must remove the last one. This uses whole
   truth tables, not the checker's two partial-assignment masks. */
static void check_diamond(void) {
    const Clause rows[] = {{3,0},{4,1},{8,2},{16,4},{16,8},{32,16}};
    Goal g = {.atoms=6, .hyps=6};
    for (unsigned i=0; i<6; ++i) g.atom[i].op=PROP;
    size_t valid=0, before=negatives;
    for (unsigned sign=0; sign<64; ++sign) {
        uint64_t models[6]={0};
        for (unsigned i=0; i<6; ++i) {
            unsigned flip=sign & (rows[i].pos | rows[i].neg);
            g.hyp[i]=(Clause){rows[i].pos ^ flip,rows[i].neg ^ flip};
            for (unsigned m=0; m<64; ++m)
                if (holds(g.hyp[i],m)) models[i] |= UINT64_C(1)<<m;
        }
        g.goal=(Clause){32 & ~sign,32 & sign};
        uint64_t initial=0;
        for (unsigned m=0; m<64; ++m)
            if (!holds(g.goal,m)) initial |= UINT64_C(1)<<m;
        for (unsigned order=0; order<720; ++order) {
            uint8_t p[]={HYP,0,HYP,0,HYP,0,HYP,0,HYP,0,HYP,0,RUP,6,1,sign & 32 ? NEG|5 : 5};
            unsigned ids[]={0,1,2,3,4,5}, rank=order;
            uint64_t live=initial;
            int ok=1;
            for (unsigned n=6; n; --n) {
                unsigned k=rank%n, id=ids[k], left=0;
                ids[k]=ids[n-1]; rank/=n;
                p[2*(6-n)+1]=id;
                live &= models[id];
                for (uint64_t bits=live; bits; bits &= bits-1) ++left;
                if (left != (n==1 ? 0 : POS(n-2))) ok=0;
            }
            CHECK(live==0);
            if (ok) { CHECK(VERIFY(g,p)==7); ++valid; }
            else REJECT(g,p);
        }
    }
    CHECK(valid==64*16 && negatives-before==64*(720-16));
    printf("diamond_valid=%zu diamond_invalid=%zu\n",valid,negatives-before);
}

static Clause clause(unsigned i) {
    return (Clause){i & 3, i >> 2};
}

/* Exhaust all two-atom premise pairs and conclusions, including both
   tautological and empty clauses. Check accepted rules by truth table. */
static void truth_tables(void) {
    Goal g = {.atoms=2, .hyps=2, .atom={{.op=PROP}, {.op=PROP}}};
    unsigned accepted[3] = {0};
    for (unsigned i = 0; i < 4096; ++i) {
        g.hyp[0] = clause(i & 15);
        g.hyp[1] = clause((i >> 4) & 15);
        g.goal = clause(i >> 8);
        uint8_t r[] = {HYP,0, HYP,1, RES,0};
        uint8_t u[11] = {HYP,0, HYP,1, RUP,2,0};
        unsigned n = 7;
        for (unsigned j = 0; j < 2; ++j) {
            if (g.goal.pos & POS(j)) u[n++] = j;
            if (g.goal.neg & POS(j)) u[n++] = j | NEG;
        }
        u[6] = n-7;
        for (unsigned k = 0; k < 3; ++k) {
            r[5] = k;
            if (!(k == 2 ? check_goal(&g,u,n,&arena) : VERIFY(g,r))) continue;
            ++accepted[k];
            for (unsigned m = 0; m < 4; ++m)
                CHECK(!holds(g.hyp[0],m) || !holds(g.hyp[1],m) || holds(g.goal,m));
        }
    }
    CHECK(accepted[0] == 64 && accepted[1] == 64 && accepted[2]);
    printf("truth_table_checks=12288 res_accepted=128 rup_accepted=%u\n", accepted[2]);
}

/* Evaluate a signed inequality directly at a proposed counterexample. */
static int satisfied(const Atom *a, const int *point, int negated) {
    int64_t value=a->linear[0];
    for (unsigned i=1; i<=2*DIM; ++i) value+=(int64_t)a->linear[i]*point[i];
    return negated ? value<0 : value>=0;
}

/* The least point satisfying x >= t, y >= x+d, z >= y+e lies exactly
   on the excluded endpoint z < t+d+e. Relax each bound in turn and
   exhibit an integer solution before asking about the same deduction. */
static void check_three_coordinates(void) {
    const int scales[][4]={{2,3,5,7},{1,3,5,255}};
    const int offsets[]={-128,0,127};
    /* Keep room for two offsets and a one-unit change in either sign. */
    const int starts[]={INT32_MIN/255+257,0,INT32_MAX/255-257};
    size_t valid=0, before=negatives;
    for (size_t row=0; row<COUNT(scales); ++row)
    for (unsigned x=1; x<=2*DIM; ++x)
    for (unsigned y=1; y<=2*DIM; ++y) if (y!=x)
    for (unsigned z=1; z<=2*DIM; ++z) if (z!=x && z!=y)
    for (size_t i=0; i<COUNT(starts); ++i)
    for (size_t j=0; j<COUNT(offsets); ++j)
    for (size_t k=0; k<COUNT(offsets); ++k)
    for (unsigned signs=0; signs<16; ++signs) {
        const int *a=scales[row];
        int t=starts[i], d=offsets[j], e=offsets[k];
        int common=row ? 255 : 210;
        Goal g={.atoms=4, .hyps=4,
                .atom={GE(-a[0]*t),GE(-a[1]*d),GE(-a[2]*e),GE(a[3]*(t+d+e)-1)}};
        g.atom[0].linear[x]=a[0];
        g.atom[1].linear[x]=-a[1];
        g.atom[1].linear[y]=a[1];
        g.atom[2].linear[y]=-a[2];
        g.atom[2].linear[z]=a[2];
        g.atom[3].linear[z]=-a[3];
        uint8_t p[]={HYP,0,HYP,1,HYP,2,HYP,3,FARKAS,FALSE,4,
                     common/a[0],common/a[1],common/a[2],common/a[3]};
        for (unsigned n=0; n<4; ++n) {
            g.hyp[n].pos=POS(n);
            if (signs & POS(n)) {
                g.hyp[n]=(Clause){0,POS(n)};
                for (unsigned b=0; b<=2*DIM; ++b) g.atom[n].linear[b]*=-1;
                --g.atom[n].linear[0];
            }
        }
        CHECK(VERIFY(g,p)==5);
        ++valid;
        for (unsigned n=0; n<4; ++n) {
            int point[2*DIM+1]={0};
            point[x]=t-(n==0);
            point[y]=t+d-(n<=1);
            point[z]=t+d+e-(n<=2);
            int change=(g.hyp[n].neg ? -1 : 1)*(n==3 ? 1 : a[n]);
            CHECK(!satisfied(&g.atom[n],point,g.hyp[n].neg));
            g.atom[n].linear[0]+=change;
            for (unsigned m=0; m<4; ++m)
                CHECK(satisfied(&g.atom[m],point,g.hyp[m].neg));
            REJECT(g,p);
            g.atom[n].linear[0]-=change;
        }
    }
    CHECK(valid==103680 && negatives-before==4*valid);
    printf("coordinate_chains=%zu feasible_neighbors=%zu\n",valid,negatives-before);
}

/* Transfer a fixed amount between three counters. In coordinates measured
   from their initial values, the weighted change is zero. A one-unit
   relaxation of any initial or step bound breaks the invariant. */
static void check_transfers(void) {
    const int initial[]={-33011,1,4095};
    const int scales[][DIM]={{1,2,3},{127,128,255}};
    size_t valid=0, before=negatives;
    for (size_t row=0; row<COUNT(scales); ++row)
    for (unsigned x=0; x<DIM; ++x)
    for (unsigned y=0; y<DIM; ++y) if (x!=y)
    for (unsigned sign=0; sign<8; ++sign)
    for (unsigned neg=0; neg<64; ++neg) {
        const int *w=scales[row];
        unsigned axis[]={x+1,y+1,4-x-y};
        int point[2*DIM+1]={0};
        Goal g={.atoms=8,.hyps=6,.split=3,.goal={POS(6),0},.next=7};
        uint8_t p[]={HYP,0,HYP,1,HYP,2,FARKAS,6,3,w[0],w[1],w[2],STEP,
                     IH,HYP,3,HYP,4,HYP,5,FARKAS,7,4,1,w[0],w[1],w[2]};
        for (unsigned i=0; i<8; ++i) g.atom[i].op=GE;
        for (unsigned i=0; i<DIM; ++i) {
            unsigned a=axis[i];
            int direction=sign & POS(i) ? -1 : 1;
            int change=w[(i+1)%DIM]-w[(i+2)%DIM];
            point[a]=initial[i];
            point[a+DIM]=initial[i]+direction*change;
            g.atom[i].linear[a]=direction;
            g.atom[i].linear[0]=-direction*initial[i];
            g.atom[i+DIM].linear[a]=-direction;
            g.atom[i+DIM].linear[a+DIM]=direction;
            g.atom[i+DIM].linear[0]=-change;
            g.atom[6].linear[a]=g.atom[7].linear[a+DIM]=direction*w[i];
            g.atom[6].linear[0]-=direction*initial[i]*w[i];
        }
        g.atom[7].linear[0]=g.atom[6].linear[0];
        for (unsigned i=0; i<6; ++i) {
            g.hyp[i].pos=POS(i);
            if (neg & POS(i)) {
                g.hyp[i]=(Clause){0,POS(i)};
                for (unsigned j=0; j<=2*DIM; ++j) g.atom[i].linear[j]*=-1;
                --g.atom[i].linear[0];
            }
        }
        CHECK(VERIFY(g,p)==10);
        ++valid;
        for (unsigned i=0; i<6; ++i) {
            unsigned step=i/DIM, k=i%DIM, a=axis[k]+step*DIM;
            int direction=sign & POS(k) ? -1 : 1;
            int relax=g.hyp[i].neg ? -1 : 1;
            g.atom[i].linear[0]+=relax;
            point[a]-=direction;
            for (unsigned j=step*DIM; j<(step+1)*DIM; ++j)
                CHECK(satisfied(&g.atom[j],point,g.hyp[j].neg));
            if (step) CHECK(satisfied(&g.atom[6],point,0));
            CHECK(!satisfied(&g.atom[6+step],point,0));
            REJECT(g,p);
            point[a]+=direction;
            g.atom[i].linear[0]-=relax;
            BAD_FIELDS(g,p,EDIT(p[(step ? 24 : 9)+k],w[k]-1));
        }
        BAD_FIELDS(g,p,EDIT(g.split,2),EDIT(g.split,4),EDIT(p[23],2));
    }
    CHECK(valid==6144 && negatives-before==15*valid);
    printf("transfer_proofs=%zu transfer_rejected=%zu\n",valid,negatives-before);
}

static void check_induction(void) {
    Goal g = assoc;
    BAD_FIELDS(g, associativity,
        EDIT(g.formal,0), EDIT(g.formal,255), EDIT(g.formal,2),
        EDIT(g.zero,0), EDIT(g.zero,255), EDIT(g.successor,3), EDIT(g.successor,255),
        EDIT(g.obj[4].arg,1), EDIT(g.hyps,1), EDIT(g.split,1), EDIT(g.next,1),
        EDIT(g.base,2), EDIT(g.base,15),
        EDIT(g.obj[9].symbol,2), EDIT(g.obj[11].symbol,5),
        EDIT(g.obj[12].arg,3), EDIT(g.obj[13].arg,4),
        EDIT(g.obj[16].symbol,0), EDIT(g.obj[18].arg,7),
        EDIT(g.obj[1].op,LIST), EDIT(g.obj[0].op,ZERO));
    g = append;
    BAD_FIELDS(g, length_append,
        EDIT(g.obj[13].op,LIST), EDIT(g.obj[14].arg,1),
        EDIT(g.obj[14].symbol,14), EDIT(g.obj[19].arg,0));
    g.obj[20].arg = 19; g.obj[19].symbol = 14; REJECT(g,length_append);
    g = append;
    BAD_FIELDS(g, length_append,
        EDIT(g.obj[21].arg,7), EDIT(g.obj[22].arg,7), EDIT(g.obj[25].arg,7));
    BAD(symmetry,HYP,0,INST,0,0,1); // assumptions cannot be generalized
    BAD(reflexive,REFL,0,INST,0,255,0);
    BAD(reflexive,REFL,0,INST,0,0,255);
    BAD(reflexive,DEF,0);
    // Substitution must reach beneath applications and must preserve symbols.
    g=(Goal){.objects=4,.atoms=2,.obj={{.op=OBJ},{.op=OBJ},{APP,1,0},{APP,1,1}},
             .atom={E(2,2),E(3,3)},.goal={2,0}};
    uint8_t inst[]={REFL,0,INST,1,0,1};
    CHECK(VERIFY(g,inst));
    g.obj[3].symbol=2; REJECT(g,inst);
    g.obj[3].symbol=1; g.obj[3].arg=0; REJECT(g,inst);
}

#define FALSE_TRACE(v,p) do { CHECK(!refute(&(v),p,COUNT(p),&replay)); ++negatives; } while (0)
#define BAD_TRACE(v,name,edit) do { v = name##_vc; v.edit; FALSE_TRACE(v,name##_p); } while (0)

static size_t check_trace(Trace f) {
    memset(&replay,0xff,sizeof replay);
    size_t steps=refute(f.vc,f.data,f.n,&replay);
    CHECK(steps);
    for (size_t n=0; n<f.n; ++n) {
        CHECK(!refute(f.vc,f.data,n,&replay));
        ++prefixes;
    }
    int bad[64];
    CHECK(f.n+1<=COUNT(bad));
    memcpy(bad,f.data,f.n*sizeof(int)); bad[f.n]=0;
    CHECK(!refute(f.vc,bad,f.n+1,&replay));
    for (size_t j=0; j<f.n; ++j) {
        bad[j]=INT32_MIN;
        CHECK(!refute(f.vc,bad,f.n,&replay));
        bad[j]=f.data[j];
    }
    return steps;
}

/* Four nested reads select the original cell (term 2) instead of an
   unrelated value (term 1). Vary the signs of the stored guards and
   which side preserves the old cell independently at each write. */
static void check_frame_reads(void) {
    size_t before=negatives;
    for (unsigned signs=0; signs<16; ++signs)
    for (unsigned left=0; left<16; ++left) {
        Circuit g={.n=6,.nt=6,.nh=5,.gate={[6]={G_EQ,2,6,0}},.hyp={[4]=-6}};
        int p[]={EXPLAIN,6,READ,3,0,READ,4,0,READ,5,0,READ,6,0,0,
                 CHAIN,7,0,2,0,3,0,4,0,5,-6,6,0};
        for (int j=0; j<4; ++j) {
            int guard=signs & POS(j) ? -(j+2) : j+2;
            int side=left & POS(j) ? 1 : -1;
            g.term[j+3]=(Term){0,side>0 ? j+2 : 1,side<0 ? j+2 : 1,guard};
            p[4+3*j]=side;
            p[17+2*j]=g.hyp[j]=side*guard;
        }
        CHECK(refute(&g,p,COUNT(p),&replay)==2);
        for (int j=0; j<4; ++j) {
            Circuit bad=g;
            bad.term[j+3].x=bad.term[j+3].y=1; FALSE_TRACE(bad,p);
            bad=g; bad.term[j+3].guard*=-1; FALSE_TRACE(bad,p);
            bad=g; bad.hyp[j]*=-1; FALSE_TRACE(bad,p);
            p[4+3*j]*=-1; FALSE_TRACE(g,p);
            p[4+3*j]*=-1;
        }
    }
    CHECK(negatives-before==16*16*4*4);
}

/* Three difference bounds sum to -1, but relaxing the last one by a
   single unit allows equality. Encode any subset of the edges as negated
   reverse inequalities. Their integer complements must include the -1. */
static void check_order_cycles(void) {
    const int nodes[] = {0, TERMS-1, 1, 0};
    const int cost[] = {INT32_MAX, INT32_MIN, 0};
    for (unsigned signs=0; signs<8; ++signs) {
        Circuit g = {.n=4, .nh=3};
        int p[] = {CYCLE,2,3,4,0, CHAIN,5,2,2,3,3,4,4,0};
        for (unsigned j=0; j<3; ++j) {
            int id=j+2, x=nodes[j], y=nodes[j+1];
            int neg=!!(signs & POS(j));
            g.gate[id] = neg ? (Gate){G_DIFF,y,x,-1-cost[j]} : (Gate){G_DIFF,x,y,cost[j]};
            p[1+j] = p[7+2*j] = g.hyp[j] = neg ? -id : id;
        }
        CHECK(check_trace((Trace){&g,p,COUNT(p)}) == 2);
        Circuit bad=g;
        bad.gate[4].k += signs & 4 ? -1 : 1;
        FALSE_TRACE(bad,p);
        bad=g;
        bad.gate[3].x=2; /* edges no longer balance */
        FALSE_TRACE(bad,p);
        p[7] = -p[7]; /* wrong sign for the learned clause's first pivot */
        FALSE_TRACE(g,p);
    }
}

static void check_traces(void) {
    size_t goal_prefixes=prefixes;
    for (size_t i=0; i<COUNT(traces); ++i) check_trace(traces[i]);
    Circuit g;
    BAD_TRACE(g, slice, gate[4].k = 0);
    BAD_TRACE(g, slice, gate[4].x = 1);
    BAD_TRACE(g, slice, gate[4].op = 4);
    BAD_TRACE(g, paths, term[6].f++);
    BAD_TRACE(g, paths, term[6].y--);
    BAD_TRACE(g, paths, term[6].x = 6);
    BAD_TRACE(g, frame, term[6].guard = 0);
    BAD_TRACE(g, frame, term[6].guard = -2);
    BAD_TRACE(g, frame, term[6].y = 3);
    BAD_TRACE(g, copy, term[7].x = 6);
    BAD_TRACE(g, copy, term[8].guard = INT32_MIN);
    BAD_TRACE(g, copy, gate[1].op = 4);
    BAD_TRACE(g, copy, n = BVARS+1);
    BAD_TRACE(g, copy, nt = TERMS+1);
    BAD_TRACE(g, copy, nh = -1);
    printf("trace_fixtures=%zu trace_prefixes_rejected=%zu\n",COUNT(traces),prefixes-goal_prefixes);
}

/* Exercise the largest variable ID and replay a learned clause. A true
   conjunction implies both inputs; a false XOR needs equal inputs. */
static void check_wide_gates(void) {
    Circuit g = {.n=BVARS, .nh=2, .hyp={BVARS, -(BVARS-1)},
                 .gate={[BVARS]={G_AND, BVARS-1, BVARS-2, 0}}};
    const int derive[] = {CHAIN,5,-BVARS,2,0, CHAIN,7,-(BVARS-1),6,0};
    CHECK(check_trace((Trace){&g,derive,COUNT(derive)})==2);
    g.hyp[1] = BVARS-1;
    FALSE_TRACE(g,derive);

    g.gate[BVARS].op = G_XOR;
    g.nh = 3;
    g.hyp[0] = -BVARS; g.hyp[1] = -(BVARS-1); g.hyp[2] = BVARS-2;
    const int mismatch[] = {CHAIN,5,-BVARS,6,-(BVARS-1),7,BVARS-2,8,0};
    CHECK(check_trace((Trace){&g,mismatch,COUNT(mismatch)})==1);
    g.hyp[2] = -(BVARS-2);
    FALSE_TRACE(g,mismatch);
}

/* The last saved slot is the only proof of Q. Reuse the same arena to
   ensure a shorter proof cannot see the previous proof's final save. */
static void check_saved_slots(void) {
    Goal g = {.atoms=2, .hyps=2, .atom={{.op=PROP},{.op=PROP}},
              .hyp={{1,0},{2,0}}, .goal={2,0}};
    uint8_t p[3*STACK+2];
    for (unsigned i=0; i<STACK; ++i) {
        p[3*i] = HYP;
        p[3*i+1] = i == STACK-1;
        p[3*i+2] = SAVE;
    }
    p[3*STACK] = LOAD;
    p[3*STACK+1] = STACK-1;
    CHECK(VERIFY(g,p) == 2*STACK+1);
    CHECK(!check_goal(&g,p+3,sizeof p-3,&arena));
    ++negatives;
    p[3*STACK+1] = STACK-2; REJECT(g,p);
    p[3*STACK+1] = STACK; REJECT(g,p);
    p[3*STACK+1] = STACK-1;
    CHECK(VERIFY(g,p) == 2*STACK+1);
}

/* Clause 1 is true, 2 is its negation. Copy clause 1 until the empty
   resolvent occupies exactly the last slot, then exceed it by one. */
static size_t copy_chain(int last, int reference) {
    int p[3*(CLAUSES-2)+5];
    size_t n = 0;
    CHECK(last <= CLAUSES);
    for (int id=3; id<=last; ++id) {
        p[n++] = CHAIN; p[n++] = id == 3 ? 1 : id-1; p[n++] = 0;
    }
    int end[] = {CHAIN,reference,-1,2,0};
    memcpy(p+n,end,sizeof end);
    Circuit g = {.n=1, .nh=1, .hyp={-1}};
    return refute(&g,p,n+COUNT(end),&replay);
}

static void check_clause_limit(void) {
    CHECK(copy_chain(CLAUSES-1,CLAUSES-1) == CLAUSES-2);
    CHECK(!copy_chain(CLAUSES-2,CLAUSES-1)); /* stale or forward reference */
    CHECK(!copy_chain(CLAUSES,CLAUSES));     /* no room for the resolvent */
    negatives += 2;
    CHECK(copy_chain(CLAUSES-2,CLAUSES-2) == CLAUSES-3);
}

/* a=b, c=b, c=d and P(h(f(a))) entail P(h(f(d))). A saved a=c
   connects the reversed edge to both function applications. Exercise
   equal and distinct symbol IDs, including both byte endpoints. */
static void check_nested_congruence(void) {
    size_t before=negatives, valid=0;
    for (unsigned a=0; a<8; ++a)
    for (unsigned b=0; b<8; ++b) if (b!=a)
    for (unsigned c=0; c<8; ++c) if (c!=a && c!=b)
    for (unsigned d=0; d<8; ++d) if (d!=a && d!=b && d!=c)
    for (unsigned symbols=0; symbols<4; ++symbols) {
        unsigned f=symbols & 1 ? 255 : 0, h=symbols & 2 ? 255 : 0;
        Goal g={.objects=12,.atoms=10,.hyps=4,.goal={POS(9),0},
                .hyp={{1,0},{2,0},{16,0},{POS(8),0}},
                .obj={[8]={APP,f,a},{APP,f,d},{APP,h,8},{APP,h,9}},
                .atom={E(a,b),E(c,b),E(b,c),E(a,c),E(c,d),E(a,d),E(8,9),E(10,11),
                       ATOM(PRED,17,10),ATOM(PRED,17,11)}};
        for (unsigned i=0; i<8; ++i) g.obj[i].op=OBJ;
        uint8_t p[]={HYP,0,HYP,1,SYM,2,TRANS,3,SAVE,LOAD,0,HYP,2,TRANS,5,
                     CONG,6,CONG,7,HYP,3,SUBST,9};
        CHECK(VERIFY(g,p)==12);
        ++valid;
        BAD_FIELDS(g,p,EDIT(p[3],0),EDIT(p[5],1),EDIT(p[10],1),EDIT(p[14],3),
                   EDIT(g.atom[4].a,b),EDIT(g.atom[5].b,c),
                   EDIT(g.obj[9].symbol,f^1),EDIT(g.obj[9].arg,b),
                   EDIT(g.obj[11].symbol,h^1),EDIT(g.obj[11].arg,8),
                   EDIT(g.atom[9].a,18),EDIT(g.atom[9].b,10));
    }
    CHECK(valid==6720 && negatives-before==12*valid);
    printf("nested_congruence=%zu nested_congruence_rejected=%zu\n",valid,negatives-before);
}

/* Apply two independent substitutions to S(x)+y=S(x+y) and its list
   analogue. Either order gives the same goal, but its intermediate
   equality must change both copies of exactly the selected variable. */
static void check_two_binders(void) {
    size_t valid=0, before=negatives;
    for (unsigned x=0; x<6; ++x)
    for (unsigned y=0; y<6; ++y) if (y!=x)
    for (unsigned u=0; u<6; ++u) if (u!=x && u!=y)
    for (unsigned v=0; v<6; ++v) if (v!=x && v!=y && v!=u)
    for (unsigned list=0; list<2; ++list)
    for (unsigned right=0; right<2; ++right) {
        Goal g={.objects=20,.atoms=3,.goal={4,0},.atom={E(9,11),E(13,15),E(17,19)}};
        for (unsigned i=0; i<6; ++i) g.obj[i].op=list ? LIST : NAT;
        g.obj[6].op=g.obj[7].op=OBJ;
        unsigned ctor=list ? CONS : SUCC, op=list ? CAT : PLUS;
        for (unsigned step=0; step<3; ++step) {
            unsigned first=step>right ? u : x, second=step>(1-right) ? v : y;
            unsigned base=8+4*step;
            g.obj[base]=(Object){ctor,6,first};
            g.obj[base+1]=(Object){op,second,base};
            g.obj[base+2]=(Object){op,second,first};
            g.obj[base+3]=(Object){ctor,6,base+2};
        }
        uint8_t p[]={DEF,0,INST,1,right ? y : x,right ? v : u,
                            INST,2,right ? x : y,right ? u : v};
        CHECK(VERIFY(g,p)==3);
        ++valid;
        BAD_FIELDS(g,p,EDIT(p[3],2),EDIT(p[4],p[8]),EDIT(p[5],p[9]),EDIT(p[5],6),
                   EDIT(p[7],1),EDIT(p[8],p[4]),EDIT(p[9],p[5]),EDIT(p[9],7),
                   EDIT(g.obj[13].arg,8+right),EDIT(g.obj[15].arg,10),
                   EDIT(g.obj[16].arg,x),EDIT(g.obj[17].symbol,y),
                   EDIT(g.obj[18].arg,x),EDIT(g.obj[18].symbol,y));
    }
    CHECK(valid==1440 && negatives-before==14*valid);
    printf("two_binders=%zu two_binders_rejected=%zu\n",valid,negatives-before);
}

/* x>=a, y>=b and z>=x+y+c imply a tight lower bound on
   128x+65y+127z. Lowering x or y also lowers the attainable z.
   Verify a concrete counterexample for each one-unit relaxation. */
static void check_joined_bounds(void) {
    const int rows[][3]={{-1,0,1},{4096,-65536,3},{INT32_MAX/256,INT32_MIN/256,-17}};
    size_t valid=0, before=negatives;
    for (unsigned x=1; x<=2*DIM; ++x)
    for (unsigned y=1; y<=2*DIM; ++y) if (x!=y)
    for (unsigned z=1; z<=2*DIM; ++z) if (z!=x && z!=y)
    for (unsigned signs=0; signs<16; ++signs)
    for (size_t row=0; row<COUNT(rows); ++row) {
        int a=rows[row][0], b=rows[row][1], c=rows[row][2];
        Goal g={.atoms=4,.hyps=3,.atom={GE(-a),GE(-b),GE(-c),GE(0)}};
        g.atom[0].linear[x]=g.atom[1].linear[y]=g.atom[2].linear[z]=1;
        g.atom[2].linear[x]=g.atom[2].linear[y]=-1;
        g.atom[3].linear[x]=128;
        g.atom[3].linear[y]=65;
        g.atom[3].linear[z]=127;
        g.atom[3].linear[0]=-128*a-65*b-127*(a+b+c);
        uint8_t p[]={HYP,0,HYP,1,HYP,2,FARKAS,3,3,255,192,127};
        for (unsigned i=0; i<4; ++i) {
            Clause *clause=i==3 ? &g.goal : &g.hyp[i];
            if (signs & POS(i)) {
                clause->neg=POS(i);
                for (unsigned j=0; j<=2*DIM; ++j) g.atom[i].linear[j]*=-1;
                --g.atom[i].linear[0];
            } else clause->pos=POS(i);
        }
        if (g.goal.neg) p[7]|=NEG;
        CHECK(VERIFY(g,p)==4);
        ++valid;
        for (unsigned i=0; i<4; ++i) {
            int point[2*DIM+1]={0};
            point[x]=a-(i==0);
            point[y]=b-(i==1);
            point[z]=point[x]+point[y]+c-(i==2);
            int delta=i==3 ? -1 : 1;
            if (signs & POS(i)) delta=-delta;
            g.atom[i].linear[0]+=delta;
            for (unsigned j=0; j<3; ++j) CHECK(satisfied(&g.atom[j],point,g.hyp[j].neg));
            CHECK(!satisfied(&g.atom[3],point,g.goal.neg));
            REJECT(g,p);
            g.atom[i].linear[0]-=delta;
        }
        for (unsigned i=0; i<3; ++i)
            BAD_FIELDS(g,p,EDIT(p[2*i+1],(i+1)%3),EDIT(p[9+i],p[9+i]-1));
    }
    CHECK(valid==5760 && negatives-before==10*valid);
    printf("joined_bounds=%zu joined_bounds_rejected=%zu\n",valid,negatives-before);
}

/* The first two edges exceed INT32_MAX before the last two cancel
   them to -1. The learned cycle must resolve with exactly the four
   signed premises, including when the last legal term is an endpoint. */
static void check_signed_chains(void) {
    const int nodes[]={0,1,2,TERMS-2,TERMS-1};
    const int costs[]={INT32_MAX,1,-1,INT32_MIN};
    size_t valid=0, before=negatives, cuts=prefixes;
    for (unsigned a=0; a<COUNT(nodes); ++a)
    for (unsigned b=0; b<COUNT(nodes); ++b) if (b!=a)
    for (unsigned c=0; c<COUNT(nodes); ++c) if (c!=a && c!=b)
    for (unsigned d=0; d<COUNT(nodes); ++d) if (d!=a && d!=b && d!=c)
    for (unsigned signs=0; signs<16; ++signs) {
        int cycle[]={nodes[a],nodes[b],nodes[c],nodes[d],nodes[a]};
        Circuit g={.n=5,.nh=4};
        int p[]={CYCLE,2,3,4,5,0,CHAIN,6,2,2,3,3,4,4,5,5,0};
        for (int i=0; i<4; ++i) {
            int id=2+i, neg=!!(signs & POS(i));
            g.gate[id]=neg ? (Gate){G_DIFF,cycle[i+1],cycle[i],-1-costs[i]}
                           : (Gate){G_DIFF,cycle[i],cycle[i+1],costs[i]};
            p[1+i]=p[8+2*i]=g.hyp[i]=neg ? -id : id;
        }
        CHECK(check_trace((Trace){&g,p,COUNT(p)})==2);
        ++valid;
        for (int i=0; i<4; ++i) {
            Gate *edge=&g.gate[i+2];
            int old=edge->x;
            edge->x=edge->y;
            FALSE_TRACE(g,p);
            edge->x=old;
            p[8+2*i]*=-1;
            FALSE_TRACE(g,p);
            p[8+2*i]*=-1;
            p[9+2*i]=2+(i+1)%4;
            FALSE_TRACE(g,p);
            p[9+2*i]=2+i;
            g.hyp[i]*=-1;
            FALSE_TRACE(g,p);
            g.hyp[i]*=-1;
        }
        g.gate[3].k+=signs & 2 ? -1 : 1;
        FALSE_TRACE(g,p);
    }
    CHECK(valid==1920 && negatives-before==17*valid && prefixes-cuts==17*valid);
    printf("signed_chains=%zu signed_chains_rejected=%zu\n",valid,negatives-before);
}

/* Two equalities feed four guarded reads. Both argument pairs must be
   established before the inner application can justify the outer one.
   Keep term 5 unrelated, even if both function symbols coincide. */
static void check_guarded_applications(void) {
    size_t valid=0, before=negatives;
    for (unsigned signs=0; signs<16; ++signs)
    for (unsigned sides=0; sides<16; ++sides)
    for (unsigned layout=0; layout<4; ++layout)
    for (unsigned symbols=0; symbols<4; ++symbols) {
        int f=symbols & 1 ? 255 : 1, h=symbols & 2 ? 255 : 1;
        Circuit g={.n=8,.nt=TERMS,.nh=7,.hyp={2,3,[6]=-8},
                   .gate={[2]={G_EQ,1,2,0},{G_EQ,3,4,0},[8]={G_EQ,TERMS-1,TERMS,0}}};
        int p[]={EXPLAIN,8,MERGE,2,MERGE,3,READ,6,0,READ,7,0,READ,8,0,READ,9,0,
                 SAME_FN,10,11,SAME_FN,TERMS-1,TERMS,0,
                 CHAIN,9,2,2,3,3,0,4,0,5,0,6,0,7,-8,8,0};
        for (int i=0; i<4; ++i) {
            int guard=signs & POS(i) ? -(4+i) : 4+i, side=sides & POS(i) ? 1 : -1;
            g.term[6+i]=(Term){0,side>0 ? i+1 : 5,side<0 ? i+1 : 5,guard};
            p[8+i*3]=side;
            p[31+i*2]=g.hyp[2+i]=side*guard;
        }
        for (int i=0; i<2; ++i) {
            int x=6+i, y=8+i, z=10+i;
            g.term[z]=layout & 1 ? (Term){f,y,x,0} : (Term){f,x,y,0};
            g.term[TERMS-1+i]=layout & 2 ? (Term){h,x,z,0} : (Term){h,z,x,0};
        }
        CHECK(check_trace((Trace){&g,p,COUNT(p)})==2);
        ++valid;
        for (int i=0; i<4; ++i) {
            Term *read=&g.term[6+i], saved=*read;
            read->x=read->y=5; FALSE_TRACE(g,p);
            *read=saved;
            read->guard*=-1; FALSE_TRACE(g,p); *read=saved;
            p[8+i*3]*=-1; FALSE_TRACE(g,p); p[8+i*3]*=-1;
            g.hyp[2+i]*=-1; FALSE_TRACE(g,p); g.hyp[2+i]*=-1;
            Term *app=&g.term[i<2 ? 10+i : TERMS-3+i];
            saved=*app;
            app->f=17; FALSE_TRACE(g,p); *app=saved;
            app->x=5; FALSE_TRACE(g,p); *app=saved;
            app->y=5; FALSE_TRACE(g,p); *app=saved;
        }
        for (int i=0; i<2; ++i) {
            p[3+2*i]=3-i; FALSE_TRACE(g,p); p[3+2*i]=2+i;
            p[28+2*i]=3-i; FALSE_TRACE(g,p); p[28+2*i]=2+i;
        }
    }
    CHECK(valid==4096 && negatives-before==32*valid);
    printf("guarded_apps=%zu guarded_apps_rejected=%zu\n",valid,negatives-before);
}

/* Resolve two independently learned difference clauses on an unassumed
   comparison. Its positive and negative branches each close at cost -1.
   Split a bound into two extreme weights without narrowing their sum. */
static void check_split_cycles(void) {
    const int nodes[]={0,1,2,TERMS-2,TERMS-1};
    const int bounds[]={INT32_MIN,-1,0,INT32_MAX};
    size_t valid=0, before=negatives;
    for (unsigned a=0; a<COUNT(nodes); ++a)
    for (unsigned b=0; b<COUNT(nodes); ++b) if (b!=a)
    for (unsigned c=0; c<COUNT(nodes); ++c) if (c!=a && c!=b)
    for (unsigned d=0; d<COUNT(nodes); ++d) if (d!=a && d!=b && d!=c)
    for (unsigned signs=0; signs<16; ++signs)
    for (unsigned row=0; row<COUNT(bounds); ++row) {
        int k=bounds[row], pivot=k<0 ? INT32_MIN : INT32_MAX;
        int path[]={nodes[b],nodes[c],nodes[a],nodes[d],nodes[b]};
        int cost[]={-1-pivot,pivot-k,pivot,k-pivot};
        Circuit g={.n=6,.nh=4,.gate={[2]={G_DIFF,nodes[a],nodes[b],k}}};
        int p[]={CYCLE,2,0,0,0,CYCLE,-2,0,0,0,CHAIN,6,2,7,0,2,0,3,0,4,0,5,0};
        for (int i=0; i<4; ++i) {
            int id=3+i, neg=!!(signs & POS(i));
            g.gate[id]=neg ? (Gate){G_DIFF,path[i+1],path[i],-1-cost[i]}
                           : (Gate){G_DIFF,path[i],path[i+1],cost[i]};
            p[(i<2 ? 2 : 5)+i]=p[14+i*2]=g.hyp[i]=neg ? -id : id;
        }
        CHECK(check_trace((Trace){&g,p,COUNT(p)})==3);
        ++valid;
        for (int i=0; i<4; ++i) {
            Gate *edge=&g.gate[3+i];
            int x=edge->x;
            edge->x=edge->y; FALSE_TRACE(g,p); edge->x=x;
            p[14+i*2]*=-1; FALSE_TRACE(g,p); p[14+i*2]*=-1;
            p[15+i*2]=2+(i+1)%4; FALSE_TRACE(g,p); p[15+i*2]=2+i;
        }
        /* Misidentify either parent, invert the pivot, or use the clause
           under construction. None may read stale state from a prior run. */
        p[11]=7; FALSE_TRACE(g,p); p[11]=6;
        p[12]=-2; FALSE_TRACE(g,p); p[12]=2;
        p[13]=6; FALSE_TRACE(g,p); p[13]=8; FALSE_TRACE(g,p);
    }
    CHECK(valid==7680 && negatives-before==16*valid);
    printf("split_cycles=%zu split_cycles_rejected=%zu\n",valid,negatives-before);
}

/* At the object limit, instantiate the head and both tails of
   cat(cons(h,x),y)=cons(h,cat(x,y)). The replacement tails themselves
   contain h. A later head substitution must update every shared use. */
static void check_shared_binders(void) {
    const unsigned order[][3]={{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}};
    size_t valid=0, before=negatives;
    for (unsigned x=0; x<6; ++x)
    for (unsigned y=0; y<6; ++y) if (y!=x)
    for (unsigned u=0; u<6; ++u) if (u!=x && u!=y)
    for (unsigned v=0; v<6; ++v) if (v!=x && v!=y && v!=u)
    for (unsigned row=0; row<COUNT(order); ++row) {
        Goal g={.objects=MAX,.atoms=4,.goal={POS(3),0}};
        for (int i=0; i<MAX; ++i) g.obj[i].op=i<6 ? LIST : OBJ;
        for (int h=0; h<2; ++h) {
            g.obj[8+h]=(Object){CONS,6+h,u};
            g.obj[10+h]=(Object){CONS,6+h,v};
        }
        uint8_t p[]={DEF,0,SAVE,LOAD,0,INST,1,0,0,SAVE,LOAD,1,INST,2,0,0,
                     SAVE,LOAD,2,INST,3,0,0};
        unsigned formal[]={6,x,y}, changed=0;
        for (unsigned step=0; step<=3; ++step) {
            unsigned head=changed & 1, base=16+4*step;
            unsigned first=changed & 2 ? 8+head : x, second=changed & 4 ? 10+head : y;
            g.obj[base]=(Object){CONS,6+head,first};
            g.obj[base+1]=(Object){CAT,second,base};
            g.obj[base+2]=(Object){CAT,second,first};
            g.obj[base+3]=(Object){CONS,6+head,base+2};
            g.atom[step]=(Atom)E(base+1,base+3);
            if (step==3) break;
            unsigned which=order[row][step];
            p[7+7*step]=formal[which];
            p[8+7*step]=which ? 6+2*which+head : 7;
            changed|=POS(which);
        }
        CHECK(VERIFY(g,p)==10);
        ++valid;
        for (unsigned step=0; step<3; ++step) {
            unsigned off=7*step, root=23+4*step;
            BAD_FIELDS(g,p,EDIT(p[4+off],step+1),EDIT(p[6+off],step),
                       EDIT(p[7+off],MAX-1),EDIT(p[8+off],p[7+off]==6 ? 5 : 7),
                       EDIT(g.atom[step+1].b,root-4),EDIT(g.obj[root].symbol,13-g.obj[root].symbol));
        }
    }
    CHECK(valid==2160 && negatives-before==18*valid);
    printf("shared_binders=%zu shared_binders_rejected=%zu\n",valid,negatives-before);
}

/* Model each link of a tagged hash chain as an opaque unary function.
   Only forward congruence is needed: equal inputs and equal tags give
   equal outputs. The final symmetry uses the highest legal atom bit.
   Poisoned and stale saved facts must never stand in for the prior link. */
static void check_tagged_chains(void) {
    enum { links=MAX/2-1 };
    size_t before=negatives, cuts=prefixes;
    for (unsigned tag=0; tag<256; ++tag) {
        Goal g={.objects=MAX,.atoms=MAX,.hyps=1,.hyp={{1,0}},.goal={POS(MAX-1),0},
                .obj={{.op=OBJ},{.op=OBJ}},.atom={E(0,1),E(1,0)}};
        uint8_t p[4+5*links]={HYP,0};
        for (unsigned i=0; i<links; ++i) {
            unsigned left=2*i+2, right=left+1;
            uint8_t symbol=(uint8_t)(tag+17*i);
            g.obj[left]=(Object){APP,symbol,left-2};
            g.obj[right]=(Object){APP,symbol,right-2};
            g.atom[left]=(Atom)E(left,right);
            g.atom[right]=(Atom)E(right,left);
            uint8_t step[]={SAVE,LOAD,i,CONG,left};
            memcpy(p+2+5*i,step,sizeof step);
        }
        p[sizeof p-2]=SYM;
        p[sizeof p-1]=MAX-1;
        CHECK(VERIFY(g,p)==2+3*links);
        for (unsigned i=0; i<links; ++i) {
            unsigned left=2*i+2, right=left+1, off=2+5*i;
            BAD_FIELDS(g,p,EDIT(g.obj[right].symbol,g.obj[left].symbol^1),
                       EDIT(g.obj[right].arg,left-2),EDIT(g.obj[left].arg,right-2),
                       EDIT(p[off+2],i+1),EDIT(p[off+4],right));
            if (i) BAD_FIELDS(g,p,EDIT(p[off+2],i-1));
        }
        for (size_t n=0; n<sizeof p; ++n) {
            CHECK(!check_goal(&g,p,n,&arena));
            ++prefixes;
        }
        CHECK(VERIFY(g,p)==2+3*links);
    }
    CHECK(negatives-before==256*(6*links-1) && prefixes-cuts==256*(4+5*links));
    printf("tagged_chains=256 links=%d tagged_chains_rejected=%zu\n",links,negatives-before);
}

/* Prove (x+x) - (x<<1) = 0 for low and high slices of every width.
   The add and shift carry together, and subtraction never borrows.
   Toggle one bit of the second addend or the subtrahend. At x=0 the result is
   then +/-2^bit, nonzero even if only the sign bit changed. */
static void check_slice_carries(void) {
    size_t before=negatives, valid=0;
    for (unsigned width=1; width<=64; ++width)
    for (unsigned high=0; high<(width==64 ? 1u : 2u); ++high) {
        unsigned shift=64-width;
        uint64_t mask=high ? UINT64_MAX<<shift : UINT64_MAX>>shift;
        Goal g={.words=11,.atoms=1,.atom={ATOM(WORD_EQ,9,10)},.goal={1,0},
            .word={VAR(0),{.op=CONST,.constant=mask},WORD(AND,0,1),
                   {.op=CONST},WORD(XOR,2,3),WORD(ADD,2,4),WORD(DOUBLE,2,0),
                   {.op=CONST},WORD(XOR,6,7),WORD(SUB,5,8),{.op=CONST}}};
        CHECK(VERIFY(g,scale)==1);
        ++valid;
        for (unsigned bit=0; bit<64; ++bit) {
            for (unsigned i=3; i<=7; i+=4) {
                g.word[i].constant=UINT64_C(1)<<bit;
                REJECT(g,scale);
                g.word[i].constant=0;
            }
        }
        BAD(g,BLAST,0,8);  /* no initial tuple */
        BAD(g,BLAST,0,25); /* admits a spurious borrow */
        /* Only a carry produced at bit 63 may leave the invariant. */
        const uint8_t zero[]={BLAST,0,1};
        if (mask==(UINT64_C(1)<<63)) CHECK(VERIFY(g,zero)==1);
        else REJECT(g,zero);
    }
    CHECK(valid==127 && negatives-before==131*valid-1);
    printf("slice_carries=%zu slice_carries_rejected=%zu\n",valid,negatives-before);
}

/* Induct on x to show cat(x,nil)=x. The base is a specialization of
   cat(nil,y)=y. The step needs a head fresh for the theorem and may
   neither reuse a saved base fact nor generalize the hypothesis. */
static void check_induction_scope(void) {
    size_t before=negatives, valid=0;
    for (unsigned x=1; x<=11; ++x)
    for (unsigned y=1; y<=11; ++y) if (x!=y)
    for (unsigned head=16; head<=28; ++head) {
        Goal g={.objects=MAX,.atoms=6,.formal=x+1,.zero=12,.successor=29,
            .base=1,.next=4,.goal={POS(5),0},
            .obj={[12]={.op=NIL},{CAT,12,x},{CAT,12,12},{CAT,y,12},
                  [29]={CONS,head,x},{CAT,12,29},{CONS,head,13}},
            .atom={E(15,y),E(14,12),E(30,31),E(31,29),E(30,29),E(13,x)}};
        g.obj[0].op=OBJ;
        for (int i=1; i<=11; ++i) g.obj[i].op=LIST;
        for (int i=16; i<=28; ++i) g.obj[i].op=OBJ;
        uint8_t p[]={DEF,0,SAVE,LOAD,0,INST,1,y,12,STEP,DEF,2,IH,CONG,3,TRANS,4};
        CHECK(VERIFY(g,p)==9);
        ++valid;
        BAD_FIELDS(g,p,EDIT(g.formal,y+1),EDIT(g.successor,MAX),EDIT(g.base,0),
                   EDIT(g.next,2),EDIT(g.obj[29].arg,y),EDIT(g.obj[31].arg,14),
                   EDIT(g.obj[31].symbol,head==16 ? 28 : head-1),EDIT(p[7],x),EDIT(p[8],x));
        BAD(g,DEF,2,SAVE,DEF,1,STEP,LOAD,0,IH,CONG,3,TRANS,4);
        BAD(g,DEF,1,STEP,DEF,2,IH,INST,5,x,x,CONG,3,TRANS,4);
        /* Substituting the successor into IH would prove the goal in one step. */
        BAD(g,DEF,1,STEP,IH,INST,4,x,29);
        /* Replace both heads once per variable pair with a nonfresh object. */
        if (head==16) {
            g.obj[29].symbol=g.obj[31].symbol=0;
            REJECT(g,p);
        }
    }
    CHECK(valid==1430 && negatives-before==12*valid+110);
    printf("induction_scope=%zu induction_scope_rejected=%zu\n",valid,negatives-before);
}

/* Lift a=b and b=c through nine unary applications. Before the cut
   keep two saved equalities per level, then compose by transitivity and
   carry one equality to the final predicate. Each row uses a distinct
   sequence of the two extreme function labels. */
static void check_congruence_cuts(void) {
    enum { links=9, last=3*links };
    const unsigned cuts[]={0,1,4,links-1,links};
    size_t before=negatives, valid=0, lifts=0;
    for (unsigned labels=0; labels<POS(links); ++labels)
    for (unsigned row=0; row<COUNT(cuts); ++row) {
        unsigned cut=cuts[row];
        Goal g={.objects=last+3,.atoms=MAX,.hyps=3,.goal={POS(31),0},
            .hyp={{1,0},{2,0},{POS(30),0}},
            .atom={[30]=ATOM(PRED,255,last),ATOM(PRED,255,last+2)}};
        uint8_t p[6+10*links+7+6]={HYP,0,SAVE,HYP,1,SAVE};
        unsigned n=6, slots=2, join=0;
        for (unsigned i=0; i<=links; ++i) {
            unsigned a=3*i;
            for (unsigned j=a; j<a+3; ++j)
                g.obj[j]=i ? (Object){APP,labels & POS(i-1) ? 255 : 0,j-3}
                           : (Object){.op=OBJ};
            g.atom[a]=(Atom)E(a,a+1);
            g.atom[a+1]=(Atom)E(a+1,a+2);
            g.atom[a+2]=(Atom)E(a,a+2);
            unsigned width=i<=cut ? 2 : 1;
            if (i) for (unsigned j=0; j<width; ++j) {
                uint8_t lift[]={LOAD,slots-width,CONG,a+(width==2 ? j : 2),SAVE};
                memcpy(p+n,lift,sizeof lift);
                n+=sizeof lift;
                ++slots;
            }
            if (i==cut) {
                uint8_t compose[]={LOAD,slots-2,LOAD,slots-1,TRANS,a+2,SAVE};
                join=n;
                memcpy(p+n,compose,sizeof compose);
                n+=sizeof compose;
                ++slots;
            }
        }
        uint8_t end[]={LOAD,slots-1,HYP,2,SUBST,31};
        memcpy(p+n,end,sizeof end);
        Fixture f={&g,p,n+sizeof end};
        CHECK(check_goal(f.goal,p,f.size,&arena)==11+3*(links+cut));
        ++valid;
        for (unsigned off=6; off<n; ) {
            if (off==join) { off+=7; continue; }
            Atom eq=g.atom[p[off+3]];
            Edit edits[]={EDIT(p[off+1],p[off+1]+1),EDIT(p[off+1],255),
                          EDIT(p[off+3],p[off+3]-3),EDIT(g.obj[eq.b].symbol,17),
                          EDIT(g.obj[eq.a].arg,eq.b-3),EDIT(g.obj[eq.b].arg,eq.a-3)};
            reject_edits(f,edits,COUNT(edits));
            ++lifts;
            off+=5;
        }
        Edit edits[]={EDIT(p[join+1],p[join+3]),EDIT(p[join+3],p[join+1]),
                      EDIT(p[join+5],3*cut),EDIT(p[n+1],slots),
                      EDIT(g.atom[31].a,0),EDIT(g.atom[31].b,last+1)};
        reject_edits(f,edits,COUNT(edits));
    }
    CHECK(valid==2560 && lifts==34304 && negatives-before==6*(valid+lifts));
    printf("congruence_cuts=%zu congruence_cuts_rejected=%zu\n",valid,negatives-before);
}

/* From A or B or C and three two-edge paths to T, learn A => T,
   B => T, C => T separately. Under !T two of these are needed before
   the ternary premise becomes unit. The third can go on either side
   of that premise. No single edge can replace an entire learned path. */
static void check_three_way_rup(void) {
    const unsigned id[]={0,15,31,1,16,30,7};
    const unsigned order[][3]={{0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}};
    size_t valid=0, before=negatives, cuts=prefixes;
    Goal g={.atoms=MAX,.hyps=7};
    for (unsigned i=0; i<MAX; ++i) g.atom[i].op=PROP;
    for (unsigned signs=0; signs<128; ++signs) {
        uint8_t lit[7];
        uint32_t flipped=0;
        for (unsigned i=0; i<7; ++i) {
            lit[i]=id[i] | (signs & POS(i) ? NEG : 0);
            if (lit[i] & NEG) flipped|=POS(id[i]);
        }
        g.hyp[0]=(Clause){POS(id[0])|POS(id[1])|POS(id[2]),0};
        for (unsigned i=0; i<3; ++i) {
            g.hyp[1+2*i]=(Clause){POS(id[3+i]),POS(id[i])};
            g.hyp[2+2*i]=(Clause){POS(id[6]),POS(id[3+i])};
        }
        for (unsigned i=0; i<7; ++i) {
            Clause *row=&g.hyp[i];
            uint32_t changes=flipped & (row->pos|row->neg);
            row->pos^=changes; row->neg^=changes;
        }
        g.goal=(Clause){POS(id[6]) & ~flipped,POS(id[6]) & flipped};
        for (unsigned reverse=0; reverse<8; ++reverse)
        for (unsigned perm=0; perm<COUNT(order); ++perm)
        for (unsigned fork=2; fork<=3; ++fork) {
            uint8_t p[42];
            for (unsigned i=0; i<3; ++i) {
                unsigned base=1+2*i, back=(reverse>>i)&1;
                uint8_t learn[]={HYP,base+back,HYP,base+1-back,RUP,2,2,lit[i]^NEG,lit[6],SAVE};
                memcpy(p+10*i,learn,sizeof learn);
            }
            for (unsigned i=0; i<4; ++i) {
                p[30+2*i]=i==fork ? HYP : LOAD;
                p[31+2*i]=i==fork ? 0 : order[perm][i-(i>fork)];
            }
            p[38]=RUP; p[39]=4; p[40]=1; p[41]=lit[6];
            CHECK(VERIFY(g,p)==17);
            ++valid;
            for (unsigned i=0; i<4; ++i) {
                uint8_t *at=p+30+2*i, op=at[0], slot=at[1];
                /* Replacing one slot with another can produce
                   the same duplicate hint list from two permutations.
                   Only duplicate an earlier hint at a later position. */
                if (op==LOAD) for (unsigned j=0; j<i; ++j) if (p[30+2*j]==LOAD) {
                    at[1]=p[31+2*j];
                    REJECT(g,p);
                }
                at[0]=HYP;
                for (unsigned j=1; j<7; ++j) {
                    at[1]=j;
                    REJECT(g,p);
                }
                at[0]=op; at[1]=slot;
            }
            /* A missing or reversed edge has a concrete countermodel:
               activate just that path up to the changed implication. */
            if (!reverse && !perm && fork==2) for (unsigned i=0; i<7; ++i) {
                uint32_t model=flipped;
                if (i) {
                    unsigned path=(i-1)/2;
                    model^=POS(id[path]);
                    if (!(i&1)) model^=POS(id[3+path]);
                }
                Clause row=g.hyp[i];
                for (unsigned j=0; j<7; ++j) {
                    uint32_t bit=POS(id[j]);
                    if (!(bit & (row.pos|row.neg))) continue;
                    g.hyp[i]=(Clause){row.pos^bit,row.neg^bit};
                    CHECK(!holds(g.goal,model));
                    for (unsigned k=0; k<7; ++k) CHECK(holds(g.hyp[k],model));
                    REJECT(g,p);
                    g.hyp[i]=row;
                }
            }
            /* The first three hints uniquely determine the final one.
               Exercise earlier cuts once per signed premise set. */
            size_t first=(!reverse && !perm && fork==2) ? 0 : 36;
            for (size_t n=first; n<sizeof p; ++n) {
                CHECK(!check_goal(&g,p,n,&arena));
                ++prefixes;
            }
            CHECK(VERIFY(g,p)==17);
        }
    }
    CHECK(valid==12288 && negatives-before==27*valid+128*15);
    CHECK(prefixes-cuts==6*valid+128*36);
    printf("three_way_rup=%zu three_way_rejected=%zu\n",valid,negatives-before);
}

/* Flipping the sign bit of either operand flips the result sign bit
   for modular addition and subtraction. It need not preserve the final
   carry or borrow. Only the low 63 carry transitions must agree. */
static void check_sign_wrap(void) {
    const uint64_t sign=UINT64_C(1)<<63;
    size_t before=negatives, valid=0, flags=0;
    for (unsigned op=ADD; op<=SUB; ++op)
    for (unsigned right=0; right<2; ++right)
    for (unsigned bit=0; bit<=64; ++bit)
    for (unsigned invert=0; invert<2; ++invert) {
        uint64_t c=bit==64 ? 0 : UINT64_C(1)<<bit;
        if (invert) c=~c;
        Goal g={.words=8,.atoms=2,.goal={1,0},
            .word={VAR(0),{.op=CONST,.constant=c},{.op=CONST,.constant=sign},
                   WORD(XOR,right,2),WORD(op,0,1),WORD(op,right ? 0 : 3,right ? 3 : 1),
                   {.op=CONST,.constant=sign},WORD(XOR,4,6)},
            .atom={ATOM(WORD_EQ,5,7),ATOM(FLAG_EQ,4,5)}};
        const uint8_t equal[]={BLAST,0,9}, no_carry[]={BLAST,0,1}, flag[]={BLAST,1,c ? 9 : 1};
        CHECK(VERIFY(g,equal)==1);
        ++valid;
        if (c & (sign-1)) REJECT(g,no_carry);
        else CHECK(VERIFY(g,no_carry)==1);
        for (unsigned i=0; i<64; ++i) {
            g.word[6].constant=sign^(UINT64_C(1)<<i);
            REJECT(g,equal);
        }
        g.word[6].constant=sign;
        g.goal.pos=2;
        if (right || c) REJECT(g,flag);
        else { CHECK(VERIFY(g,flag)==1); ++flags; }
    }
    CHECK(valid==520 && flags==2 && negatives-before==66*valid-8-flags);
    printf("sign_wrap=%zu sign_wrap_rejected=%zu\n",valid,negatives-before);
}

/* A four-object equality path contradicts the disequality of the
   endpoints. Replay both associations, orient each edge independently
   and use the top atom bit for the final resolution. */
static void check_disequality(void) {
    const unsigned ids[]={0,1,2,MAX-2,MAX-1};
    size_t valid=0, before=negatives, cuts=prefixes, bytes=0;
    for (unsigned a=0; a<COUNT(ids); ++a)
    for (unsigned b=0; b<COUNT(ids); ++b) if (b!=a)
    for (unsigned c=0; c<COUNT(ids); ++c) if (c!=a && c!=b)
    for (unsigned d=0; d<COUNT(ids); ++d) if (d!=a && d!=b && d!=c)
    for (unsigned signs=0; signs<16; ++signs)
    for (unsigned right=0; right<2; ++right) {
        unsigned node[]={ids[a],ids[b],ids[c],ids[d]};
        Goal g={.objects=MAX,.atoms=MAX,.hyps=4,.hyp={[3]={0,POS(31)}}};
        for (unsigned i=0; i<MAX; ++i) {
            g.obj[i].op=OBJ;
            g.atom[i].op=PROP;
        }
        uint8_t proof[36];
        unsigned n=0, steps=13;
        for (unsigned i=0; i<3; ++i) {
            unsigned x=node[i], y=node[i+1];
            g.hyp[i].pos=POS(i);
            proof[n++]=HYP; proof[n++]=i;
            if (signs & POS(i)) {
                g.atom[i]=(Atom)E(y,x);
                g.atom[i+3]=(Atom)E(x,y);
                proof[n++]=SYM; proof[n++]=i+3;
                ++steps;
            } else g.atom[i]=(Atom)E(x,y);
            proof[n++]=SAVE;
        }
        g.atom[6]=(Atom)E(node[right],node[right+2]);
        g.atom[31]=(Atom)E(node[0],node[3]);
        unsigned slot[3];
        for (unsigned i=0; i<3; ++i) {
            proof[n++]=LOAD;
            slot[i]=n;
            proof[n++]=i;
            if (i==1+right) { proof[n++]=TRANS; proof[n++]=6; }
        }
        proof[n++]=TRANS; proof[n++]=31;
        if (signs & 8) {
            g.atom[7]=g.atom[31];
            g.atom[31]=(Atom)E(node[3],node[0]);
            proof[n-1]=7;
            proof[n++]=SYM; proof[n++]=31;
            ++steps;
        }
        proof[n++]=HYP; proof[n++]=3; proof[n++]=RES; proof[n++]=31;
        CHECK(check_goal(&g,proof,n,&arena)==steps);
        ++valid;
        bytes+=n;
        for (unsigned cut=0; cut<n; ++cut) {
            CHECK(!check_goal(&g,proof,cut,&arena));
            ++prefixes;
        }
        /* Object 3 is isolated from every path. Replacing any endpoint
           disconnects the path, including when an edge was reversed. */
        for (unsigned i=0; i<3; ++i) {
            Edit edits[]={EDIT(g.atom[i].a,3),EDIT(g.atom[i].b,3),
                          EDIT(proof[slot[i]],(i+1)%3),EDIT(proof[slot[i]],3),
                          EDIT(proof[slot[i]],255)};
            reject_edits((Fixture){&g,proof,n},edits,COUNT(edits));
        }
        Edit ends[]={EDIT(g.atom[31].a,3),EDIT(g.atom[31].b,MAX),
                     EDIT(proof[n-3],4),EDIT(proof[n-3],255),
                     EDIT(proof[n-1],30),EDIT(proof[n-1],MAX),EDIT(proof[n-1],255)};
        reject_edits((Fixture){&g,proof,n},ends,COUNT(ends));
        CHECK(check_goal(&g,proof,n,&arena)==steps);
    }
    CHECK(valid==3840 && negatives-before==22*valid && prefixes-cuts==bytes);
    printf("disequality_paths=%zu disequality_rejected=%zu\n",valid,negatives-before);
}

/* x-y+INT32_MAX >= 0 and y-z+INT32_MIN >= 0 imply x-z >= 1.
   Compose that saved strict bound with z >= x. Relaxing the second or
   third premise by one admits equality. Negation uses -1-c, not -c. */
static void check_strict_join(void) {
    const unsigned weights[]={1,128,255};
    size_t valid=0, before=negatives, cuts=prefixes;
    for (unsigned x=1; x<=2*DIM; ++x)
    for (unsigned y=1; y<=2*DIM; ++y) if (y!=x)
    for (unsigned z=1; z<=2*DIM; ++z) if (z!=x && z!=y)
    for (unsigned signs=0; signs<16; ++signs)
    for (unsigned w=0; w<COUNT(weights); ++w) {
        Goal g={.atoms=4,.hyps=3,.atom={GE(INT32_MAX),GE(INT32_MIN),GE(0),GE(-1)}};
        unsigned from[]={x,y,z,x}, to[]={y,z,x,z};
        for (unsigned i=0; i<4; ++i) {
            int neg=!!(signs & POS(i));
            int32_t *row=g.atom[i].linear;
            row[from[i]]=neg ? -1 : 1;
            row[to[i]]=neg ? 1 : -1;
            if (neg) row[0]=-1-row[0];
            if (i<3) g.hyp[i]=neg ? (Clause){0,POS(i)} : (Clause){POS(i),0};
        }
        uint8_t p[]={HYP,0,HYP,1,FARKAS,(signs & 8 ? NEG : 0)|3,2,1,1,
                     SAVE,HYP,2,LOAD,0,FARKAS,FALSE,2,weights[w],weights[w]};
        CHECK(VERIFY(g,p)==7);
        ++valid;
        for (unsigned cut=0; cut<sizeof p; ++cut) {
            CHECK(!check_goal(&g,p,cut,&arena));
            ++prefixes;
        }
        for (unsigned i=1; i<=2; ++i) {
            int point[2*DIM+1]={0};
            point[y]=INT32_MAX;
            point[z]=i==1 ? 0 : -1;
            int delta=g.hyp[i].neg ? -1 : 1;
            g.atom[i].linear[0]+=delta;
            for (unsigned j=0; j<3; ++j) CHECK(satisfied(&g.atom[j],point,g.hyp[j].neg));
            REJECT(g,p);
            g.atom[i].linear[0]-=delta;
        }
        BAD_FIELDS(g,p,EDIT(p[5],p[5]^NEG),EDIT(p[5],4),EDIT(p[6],3),
                   EDIT(p[7],0),EDIT(p[8],255),EDIT(p[13],1),EDIT(p[16],3),
                   EDIT(p[17],0),EDIT(p[18],weights[w]==1 ? 2 : weights[w]-1));
    }
    CHECK(valid==5760 && negatives-before==11*valid && prefixes-cuts==19*valid);
    printf("strict_joins=%zu strict_joins_rejected=%zu\n",valid,negatives-before);
}

/* Each premise excludes one of the 16 assignments unless Q holds.
   Resolve adjacent pairs, then pairs of pairs, up to the root. Reversing
   any literal in a leaf admits its assignment as a countermodel. */
static void check_assignment_tree(void) {
    const unsigned ids[]={0,1,7,8,15,16,30,31};
    size_t valid=0, before=negatives, cuts=prefixes;
    for (unsigned q=0; q<COUNT(ids); ++q)
    for (unsigned a=0; a<COUNT(ids); ++a) if (a!=q)
    for (unsigned b=0; b<COUNT(ids); ++b) if (b!=q && b!=a)
    for (unsigned c=0; c<COUNT(ids); ++c) if (c!=q && c!=a && c!=b)
    for (unsigned d=0; d<COUNT(ids); ++d) if (d!=q && d!=a && d!=b && d!=c) {
        const unsigned id[]={ids[a],ids[b],ids[c],ids[d],ids[q]};
        Goal g={.atoms=MAX,.hyps=16,.goal={POS(id[4]),0}};
        for (unsigned i=0; i<MAX; ++i) g.atom[i].op=PROP;
        uint8_t p[62];
        unsigned n=0;
        for (unsigned leaf=0; leaf<16; ++leaf) {
            Clause row={0,0};
            for (unsigned j=0; j<5; ++j) {
                if (leaf & POS(j)) row.neg|=POS(id[j]);
                else row.pos|=POS(id[j]);
            }
            g.hyp[leaf]=row;
            p[n++]=HYP; p[n++]=leaf;
            for (unsigned j=0; leaf & POS(j); ++j) {
                p[n++]=RES; p[n++]=id[j];
            }
        }
        CHECK(n==sizeof p && VERIFY(g,p)==31);
        ++valid;
        for (unsigned i=0; i<n; ++i) {
            CHECK(!check_goal(&g,p,i,&arena));
            ++prefixes;
        }
        for (unsigned i=0; i<n; i+=2) {
            if (p[i]==RES) {
                BAD_FIELDS(g,p,EDIT(p[i+1],id[4]),EDIT(p[i+1],MAX));
                continue;
            }
            unsigned leaf=p[i+1];
            BAD_FIELDS(g,p,EDIT(p[i+1],leaf^1));
            Clause row=g.hyp[leaf];
            unsigned model=row.neg;
            CHECK(!holds(g.goal,model));
            for (unsigned j=0; j<5; ++j) {
                uint32_t bit=POS(id[j]);
                g.hyp[leaf]=(Clause){row.pos^bit,row.neg^bit};
                for (unsigned h=0; h<16; ++h) CHECK(holds(g.hyp[h],model));
                REJECT(g,p);
            }
            g.hyp[leaf]=row;
        }
    }
    CHECK(valid==6720 && negatives-before==126*valid && prefixes-cuts==62*valid);
    printf("assignment_trees=%zu assignment_tree_rejected=%zu\n",valid,negatives-before);
}

/* Ax+By, -By+Cz and -Cz+Dw cannot all be nonnegative if Ax+Dw<0.
   Fill the certificate stack with 16 copies of each premise at weight
   255. Individual partial sums exceed 2^42 in both directions. */
static void check_full_width_sums(void) {
    size_t before=negatives, valid=0;
    for (unsigned x=1; x<=2*DIM; ++x)
    for (unsigned y=1; y<=2*DIM; ++y) if (y!=x)
    for (unsigned z=1; z<=2*DIM; ++z) if (z!=x && z!=y)
    for (unsigned w=1; w<=2*DIM; ++w) if (w!=x && w!=y && w!=z)
    for (unsigned signs=0; signs<4; ++signs) {
        int b=signs & 1 ? INT32_MAX : -INT32_MAX;
        int c=signs & 2 ? INT32_MAX : -INT32_MAX;
        Goal g={.atoms=4,.hyps=4,.hyp={{1,0},{2,0},{4,0},{0,8}},
                .atom={GE(0),GE(0),GE(0),GE(0)}};
        g.atom[0].linear[x]=g.atom[3].linear[x]=INT32_MIN;
        g.atom[0].linear[y]=b; g.atom[1].linear[y]=-b;
        g.atom[1].linear[z]=c; g.atom[2].linear[z]=-c;
        g.atom[2].linear[w]=g.atom[3].linear[w]=INT32_MIN;
        uint8_t p[3*STACK+3];
        unsigned n=0;
        for (unsigned i=0; i<STACK; ++i) {
            p[n++]=HYP; p[n++]=(x<y ? i : STACK-1-i)/(STACK/4);
        }
        p[n++]=FARKAS; p[n++]=FALSE; p[n++]=STACK;
        memset(p+n,255,STACK);
        CHECK(VERIFY(g,p)==STACK+1);
        ++valid;
        for (unsigned i=0; i<STACK; ++i) {
            BAD_FIELDS(g,p,EDIT(p[n+i],254),EDIT(p[2*i+1],p[2*i+1]^1));
        }
        BAD_FIELDS(g,p,EDIT(p[n-1],STACK+1),EDIT(p[n-1],STACK-1),EDIT(p[n],0));
        /* One unit of slack restores the simultaneous solution x=y=z=w=0. */
        int origin[2*DIM+1]={0};
        g.atom[3].linear[0]=-1;
        for (unsigned i=0; i<4; ++i) CHECK(satisfied(&g.atom[i],origin,i==3));
        REJECT(g,p);
    }
    CHECK(valid==1440 && negatives-before==132*valid);
    printf("full_width_sums=%zu full_width_rejected=%zu\n",valid,negatives-before);
}

/* Swap unequal bits before adding, or flip equal bits before subtracting.
   Neither the word nor its carry/borrow changes, even across a wrap.
   If only one side flips at bit k, the difference is +/-2^k instead. */
static void check_masked_pairs(void) {
    size_t valid=0, before=negatives;
    for (unsigned op=ADD; op<=SUB; ++op)
    for (unsigned lo=0; lo<64; ++lo)
    for (unsigned hi=lo; hi<64; ++hi) {
        uint64_t mask=(UINT64_MAX<<lo) & (UINT64_MAX>>(63-hi));
        unsigned match=op==ADD ? 2 : 3;
        Goal g={.words=14,.atoms=2,.goal={1,0},
            .word={VAR(0),VAR(1),WORD(XOR,0,1),WORD(NOT,2,0),
                   {.op=CONST,.constant=mask},{.op=CONST,.constant=mask},
                   WORD(AND,match,4),WORD(AND,match,5),WORD(XOR,0,6),WORD(XOR,1,7),
                   WORD(op,0,1),WORD(op,8,9),WORD(SUB,10,11),{.op=CONST}},
            .atom={ATOM(WORD_EQ,12,13),ATOM(FLAG_EQ,10,11)}};
        const uint8_t flags[]={BLAST,1,9};
        CHECK(VERIFY(g,scale)==1);
        g.goal.pos=2;
        CHECK(VERIFY(g,flags)==1);
        g.goal.pos=1;
        ++valid;
        BAD(g,BLAST,0,1);  /* forbidden carry or borrow */
        BAD(g,BLAST,0,25); /* spurious borrow in the difference */
        for (unsigned k=0; k<64; ++k) {
            uint64_t bit=UINT64_C(1)<<k, other=mask^bit;
            g.word[5].constant=other;
            /* x=0 and y=~0 for addition, x=y=0 for subtraction. */
            if (op==ADD) CHECK(mask+~other!=UINT64_MAX);
            else CHECK(mask-other!=0);
            REJECT(g,scale);
        }
    }
    CHECK(valid==4160 && negatives-before==66*valid);
    printf("masked_pairs=%zu masked_pairs_rejected=%zu\n",valid,negatives-before);
}

/* Project (0+x)+y = x+y through a field with an arbitrary byte label.
   With x:=y before y:=z, both occurrences become z. In reverse order
   only the second becomes z. A proof of one instance cannot substitute
   for the other even though both equalities hold. */
static void check_projection_order(void) {
    size_t before=negatives, valid=0;
    for (unsigned x=0; x<4; ++x)
    for (unsigned y=0; y<4; ++y) if (y!=x)
    for (unsigned z=0; z<4; ++z) if (z!=x && z!=y)
    for (unsigned tag=0; tag<=255; ++tag)
    for (unsigned reverse=0; reverse<2; ++reverse) {
        unsigned first=reverse ? 5 : 3, last=first+1;
        Goal g={.objects=29,.atoms=7,.goal={POS(last),0},
                .atom={E(5+x,x),E(9,10)}};
        g.obj[4].op=ZERO;
        for (unsigned i=0; i<4; ++i) {
            g.obj[i].op=NAT;
            g.obj[5+i]=(Object)FN(PLUS,4,i);
        }
        unsigned a[]={x,y,z,x,y}, b[]={y,y,z,z,z};
        for (unsigned i=0; i<5; ++i) {
            unsigned k=9+4*i;
            g.obj[k]=(Object)FN(PLUS,5+a[i],b[i]);
            g.obj[k+1]=(Object)FN(PLUS,a[i],b[i]);
            g.obj[k+2]=(Object){APP,tag,k};
            g.obj[k+3]=(Object){APP,tag,k+1};
            g.atom[2+i]=(Atom)E(k+2,k+3);
        }
        uint8_t p[]={DEF,0,CONG,1,CONG,2,SAVE,LOAD,0,
                     INST,first,reverse ? y : x,reverse ? z : y,SAVE,LOAD,1,
                     INST,last,reverse ? x : y,reverse ? y : z};
        CHECK(VERIFY(g,p)==9);
        ++valid;
        BAD_FIELDS(g,p,EDIT(p[8],1),EDIT(p[10],reverse ? 3 : 5),
                   EDIT(p[11],p[18]),EDIT(p[12],p[19]),EDIT(p[15],0),
                   EDIT(p[17],reverse ? 4 : 6),EDIT(p[18],p[11]),EDIT(p[19],p[12]));
        for (unsigned i=0; i<3; ++i) {
            Atom eq=g.atom[i ? first+i-1 : 2];
            Object *left=&g.obj[eq.a], *right=&g.obj[eq.b];
            BAD_FIELDS(g,p,EDIT(left->symbol,tag^1),EDIT(right->symbol,tag^128),
                       EDIT(left->arg,right->arg),EDIT(right->arg,left->arg),
                       EDIT(g.obj[right->arg].symbol,x));
        }
    }
    CHECK(valid==12288 && negatives-before==23*valid);
    printf("projection_orders=%zu projection_order_rejected=%zu\n",valid,negatives-before);
}

/* Split u into complementary masks. Subtracting both pieces from 2u
   leaves u. Conversely adding both to u must produce 2u, even on wrap.
   At any cut the shifted-out bit is the sum of the two carries or
   borrows, so the only possible tuples are 000, 011 and 101. */
static void check_split_borrows(void) {
    size_t before=negatives, valid=0;
    for (unsigned op=ADD; op<=SUB; ++op)
    for (unsigned lo=0; lo<64; ++lo)
    for (unsigned hi=lo; hi<64; ++hi)
    for (unsigned reverse=0; reverse<2; ++reverse) {
        uint64_t mask=(UINT64_MAX<<lo) & (UINT64_MAX>>(63-hi));
        if (reverse) mask=~mask;
        Goal g={.words=12,.atoms=1,.goal={1,0},.atom={ATOM(WORD_EQ,11,op==ADD ? 9 : 4)},
            .word={VAR(0),VAR(1),WORD(XOR,0,1),WORD(AND,0,1),WORD(OR,2,3),
                   {.op=CONST,.constant=mask},{.op=CONST,.constant=~mask},
                   WORD(AND,4,5),WORD(AND,4,6),WORD(DOUBLE,4,0),
                   WORD(op,op==ADD ? 4 : 9,7),WORD(op,10,8)}};
        const uint8_t p[]={BLAST,0,0x29};
        CHECK(VERIFY(g,p)==1);
        ++valid;
        BAD(g,BLAST,0,0x2b); /* A shift without a matching carry or borrow. */
        BAD(g,BLAST,0,0xa9); /* Both carries or borrows set. */
        if (mask & (UINT64_MAX>>1)) BAD(g,BLAST,0,0x21);
        if (~mask & (UINT64_MAX>>1)) BAD(g,BLAST,0,0x09);
        for (unsigned k=0; k<64; ++k) {
            uint64_t u=UINT64_C(1)<<k; /* x=y=u: omit or double-count this bit. */
            for (unsigned j=5; j<=6; ++j) {
                g.word[j].constant^=u;
                uint64_t split=(u&g.word[5].constant)+(u&g.word[6].constant);
                CHECK(op==ADD ? u+split!=u+u : u+u-split!=u);
                REJECT(g,p);
                g.word[j].constant^=u;
            }
        }
    }
    CHECK(valid==8320 && negatives-before==132*valid-12);
    printf("split_borrows=%zu split_borrow_rejected=%zu\n",valid,negatives-before);
}

/* Ten diamonds fill all 32 hypothesis and atom slots. Each fork loads
   the same saved literal twice, proves two new units by RUP and rejoins
   them by resolution. Vary the polarity of every join independently. */
static void check_rup_ladder(void) {
    size_t before=negatives, cuts=prefixes, valid=0;
    for (unsigned stride=1; stride<=31; stride+=30)
    for (unsigned signs=0; signs<1024; ++signs) {
        Goal g={.atoms=MAX,.hyps=MAX};
        uint8_t id[MAX], p[301]={HYP,0,SAVE};
        unsigned n=3;
        uint32_t flipped=0;
        for (unsigned i=0; i<MAX; ++i) {
            id[i]=(stride*i+(signs%MAX))%MAX;
            g.atom[i].op=PROP;
            if (i && i%3==0 && (signs & POS(i/3-1))) flipped|=POS(id[i]);
        }
        g.hyp[0].pos=POS(id[0]);
        g.goal.pos=POS(id[31]);
        for (unsigned i=1; i<MAX; i+=3) {
            uint32_t prev=POS(id[i-1]);
            for (unsigned j=i; j<=i+1 && j<MAX; ++j) {
                g.hyp[j]=(Clause){POS(id[j])|(prev&flipped),prev&~flipped};
                const uint8_t fork[]={LOAD,i-1,HYP,j,RUP,2,1,id[j]};
                memcpy(p+n,fork,sizeof fork);
                n+=sizeof fork;
                if (j!=31) p[n++]=SAVE;
            }
            if (i==31) break;
            uint32_t next=POS(id[i+2]);
            g.hyp[i+2]=(Clause){next&~flipped,POS(id[i])|POS(id[i+1])|(next&flipped)};
            const uint8_t join[]={LOAD,i,LOAD,i+1,HYP,i+2,RES,id[i+1],RES,id[i],SAVE};
            memcpy(p+n,join,sizeof join);
            n+=sizeof join;
        }
        CHECK(n==sizeof p && VERIFY(g,p)==145);
        ++valid;
        for (unsigned i=0; i<n; ++i) {
            CHECK(!check_goal(&g,p,i,&arena));
            ++prefixes;
        }
        for (unsigned i=3; i<n-8; i+=29) {
            BAD_FIELDS(g,p,EDIT(p[i+1],p[i+1]+1),EDIT(p[i+10],p[i+1]+1),
                       EDIT(p[i+7],p[i+7]^NEG),EDIT(p[i+16],p[i+16]^NEG),
                       EDIT(p[i+19],p[i+21]),EDIT(p[i+21],p[i+19]),
                       EDIT(p[i+25],p[i+27]),EDIT(p[i+27],p[i+25]));
        }
        /* Reverse one conclusion. All earlier outputs and the unaffected
           sibling hold; the failed join and all later outputs are false. */
        uint32_t earlier=0;
        for (unsigned i=0; i<MAX; ++i) {
            uint32_t bit=POS(id[i]), model=earlier^flipped;
            if (i%3==1 && i<31) model|=POS(id[i+1]);
            Clause row=g.hyp[i];
            g.hyp[i]=(Clause){row.pos^bit,row.neg^bit};
            CHECK(!holds(g.goal,model));
            for (unsigned j=0; j<MAX; ++j) CHECK(holds(g.hyp[j],model));
            REJECT(g,p);
            g.hyp[i]=row;
            earlier|=bit;
        }
    }
    CHECK(valid==2048 && negatives-before==112*valid && prefixes-cuts==301*valid);
    printf("rup_ladders=%zu rup_ladder_rejected=%zu\n",valid,negatives-before);
}

/* Project (a :: (nil ++ x)) ++ y = (a :: x) ++ y. Instantiate the
   element and both lists in all six orders. Changing y reuses the two
   cons nodes; the last projected root lands in the final object slot. */
static void check_projection_binders(void) {
    size_t before=negatives, valid=0;
    for (unsigned x=0; x<4; ++x)
    for (unsigned y=0; y<4; ++y) if (y!=x)
    for (unsigned z=0; z<4; ++z) if (z!=x && z!=y)
    /* Two different list formals can project onto the same actual.
       The second substitution must preserve the first one's result. */
    for (unsigned shared=0; shared<2; ++shared)
    for (unsigned tag=0; tag<=255; ++tag)
    for (unsigned first=0; first<3; ++first)
    for (unsigned second=0; second<3; ++second) if (first!=second) {
        unsigned order[]={first,second,3-first-second};
        unsigned arg[]={x,y,4}, actual[]={z,shared ? z : 6-x-y-z,5};
        Goal g={.objects=MAX,.atoms=7,.goal={POS(6),0},.atom={E(7,x),E(10,11),E(12,13)}};
        for (unsigned i=0; i<4; ++i) g.obj[i].op=LIST;
        g.obj[4].op=g.obj[5].op=OBJ;
        g.obj[6].op=NIL;
        g.obj[7]=(Object)FN(CAT,6,x);
        g.obj[8]=(Object)FN(CAT,6,z);
        g.obj[9].op=LIST; /* unused, but well sorted for substitutions */
        unsigned n=10, cons=0;
        uint8_t p[20]={DEF,0,CONG,1,CONG,2,CONG,3};
        for (unsigned i=0; i<4; ++i) {
            if (!i || order[i-1]!=1) {
                cons=n;
                g.obj[n++]=(Object)FN(CONS,arg[0]==x ? 7 : 8,arg[2]);
                g.obj[n++]=(Object)FN(CONS,arg[0],arg[2]);
            }
            g.obj[n]=(Object)FN(CAT,cons,arg[1]);
            g.obj[n+1]=(Object)FN(CAT,cons+1,arg[1]);
            g.obj[n+2]=(Object){APP,tag,n};
            g.obj[n+3]=(Object){APP,tag,n+1};
            g.atom[3+i]=(Atom)E(n+2,n+3);
            n+=4;
            if (i==3) break;
            unsigned j=order[i];
            uint8_t step[]={INST,4+i,arg[j],actual[j]};
            memcpy(p+8+4*i,step,sizeof step);
            arg[j]=actual[j];
        }
        CHECK(n==MAX && VERIFY(g,p)==7);
        ++valid;
        for (unsigned i=8; i<20; i+=4) {
            BAD_FIELDS(g,p,EDIT(p[i+1],p[i+1]-1),EDIT(p[i+2],p[i+3]),
                       EDIT(p[i+3],p[i+2]),EDIT(p[i+3],9),EDIT(p[i+3],MAX));
        }
        for (unsigned i=3; i<=6; ++i) {
            Object *left=&g.obj[g.atom[i].a], *right=&g.obj[g.atom[i].b];
            Object *cat=&g.obj[right->arg], *cell=&g.obj[cat->arg];
            BAD_FIELDS(g,p,EDIT(left->symbol,tag^128),EDIT(right->symbol,tag^1),
                       EDIT(left->arg,right->arg),EDIT(cat->symbol,9),
                       EDIT(cell->symbol,cell->symbol^1),EDIT(cell->arg,9));
        }
    }
    CHECK(valid==73728 && negatives-before==39*valid);
    printf("projection_binders=%zu projection_binder_rejected=%zu\n",valid,negatives-before);
}

/* Lift one saved equality along two independent paths. Both predicate
   substitutions are required to discharge the final clause. Move the
   fork between short and deep branches and vary each function label. */
static void check_forked_congruence(void) {
    enum { levels=13, left=14, right=16, target=18 };
    const unsigned split[]={2,6,11};
    size_t before=negatives, cuts=prefixes, valid=0;
    for (unsigned labels=0; labels<POS(levels); ++labels)
    for (unsigned row=0; row<COUNT(split); ++row) {
        Goal g={.objects=2+2*levels,.atoms=target+1,.hyps=4,
            .obj={{.op=OBJ},{.op=OBJ}}, .atom={E(0,1),[target]={.op=PROP}},
            .hyp={{1,0},{POS(left),0},{POS(right),0},
                  {POS(target),POS(left+1)|POS(right+1)}},.goal={POS(target),0}};
        uint8_t p[3+2*levels+12+6]={HYP,0,SAVE};
        unsigned n=3, start=0, lift[levels];
        for (unsigned side=0; side<2; ++side) {
            unsigned end=side ? levels : split[row], arg=0, pred=left+2*side;
            p[n++]=LOAD; p[n++]=0;
            for (unsigned i=start; i<end; ++i) {
                unsigned symbol=labels & POS(i) ? 255 : 0, id=2+2*i;
                g.obj[id]=(Object){APP,symbol,arg};
                g.obj[id+1]=(Object){APP,symbol,arg+1};
                g.atom[i+1]=(Atom)E(id,id+1);
                lift[i]=n;
                p[n++]=CONG; p[n++]=i+1;
                arg=id;
            }
            g.atom[pred]=(Atom)ATOM(PRED,side,arg);
            g.atom[pred+1]=(Atom)ATOM(PRED,side,arg+1);
            p[n++]=HYP; p[n++]=side+1; p[n++]=SUBST; p[n++]=pred+1;
            start=end;
        }
        uint8_t join[]={HYP,3,RES,right+1,RES,left+1};
        CHECK(n+sizeof join==sizeof p);
        memcpy(p+n,join,sizeof join);
        CHECK(VERIFY(g,p)==levels+11);
        ++valid;
        for (unsigned i=0; i<levels; ++i) {
            Object *l=&g.obj[2+2*i], *r=l+1;
            BAD_FIELDS(g,p,EDIT(l->arg,r->arg),EDIT(r->arg,l->arg),
                       EDIT(l->symbol,l->symbol^1),EDIT(p[lift[i]+1],i));
        }
        BAD_FIELDS(g,p,EDIT(p[4],1),EDIT(p[lift[split[row]]-1],1),
                   EDIT(g.atom[left+1].a,1),EDIT(g.atom[right+1].a,0),
                   EDIT(p[n+3],left+1),EDIT(p[n+5],right+1));
        for (unsigned i=0; i<sizeof p; ++i) {
            CHECK(!check_goal(&g,p,i,&arena));
            ++prefixes;
        }
    }
    CHECK(valid==24576 && negatives-before==(levels*4+6)*valid);
    CHECK(prefixes-cuts==47*valid);
    printf("congruence_forks=%zu fork_rejected=%zu fork_prefixes=%zu\n",
           valid,negatives-before,prefixes-cuts);
}

/* Descend from the last Boolean variable through a chain of conjunctions.
   On every link choose which CNF projection to resolve. The unused input
   is an independent literal and cannot support the next resolution. */
static void check_wide_chains(void) {
    const int depths[]={8,17,32,63};
    size_t before=negatives, cuts=prefixes, valid=0;
    for (unsigned k=0; k<COUNT(depths); ++k)
    for (unsigned phase=0; phase<4; ++phase) {
        int depth=depths[k], base=BVARS-depth, first=3*depth+2;
        Circuit g={.n=BVARS,.nh=2,.hyp={BVARS,-base}};
        int trace[5*64];
        for (int j=0; j<depth; ++j) {
            int i=BVARS-j, right=(phase>>(j%2))&1, other=j+2;
            if (j&1) other=-other;
            g.gate[i]=(Gate){G_AND,right ? other : i-1,right ? i-1 : other,0};
            int step[]={CHAIN,j ? first+1+j : first,-i,2+3*(i-base-1)+right,0};
            memcpy(trace+5*j,step,sizeof step);
        }
        int end[]={CHAIN,first+1+depth,-base,first+1,0};
        memcpy(trace+5*depth,end,sizeof end);
        size_t n=5*(depth+1);
        CHECK(refute(&g,trace,n,&replay)==(size_t)depth+1);
        ++valid;
        for (size_t i=0; i<n; ++i) {
            CHECK(!refute(&g,trace,i,&replay));
            ++prefixes;
            int saved=trace[i];
            trace[i]=INT32_MIN;
            CHECK(!refute(&g,trace,n,&replay));
            ++negatives;
            trace[i]=saved;
        }
        for (int j=0; j<depth; ++j) {
            int *id=trace+5*j+3, saved=*id;
            *id+=((phase>>(j%2))&1) ? -1 : 1;
            CHECK(!refute(&g,trace,n,&replay));
            *id=saved;
            ++negatives;
        }
        CHECK(refute(&g,trace,n,&replay)==(size_t)depth+1);
    }
    CHECK(valid==16 && prefixes-cuts==2480 && negatives-before==2960);
    printf("wide_chains=%zu chain_rejected=%zu chain_prefixes=%zu\n",
           valid,negatives-before,prefixes-cuts);
}

/* Start from 0+x=x or nil++x=x and lift both sides under two
   applications. Two valid certificates save different intermediate
   instances in the same slot. The tails are not interchangeable. */
static void check_instance_splices(void) {
    size_t before=negatives, valid=0, splices=0;
    for (unsigned list=0; list<2; ++list)
    for (unsigned x=0; x<6; ++x)
    for (unsigned y=0; y<6; ++y) if (y!=x)
    for (unsigned w=y+1; w<6; ++w) if (w!=x)
    for (unsigned z=0; z<6; ++z) if (z!=x && z!=y && z!=w)
    for (unsigned tag=0; tag<=255; ++tag) {
        Goal g={.objects=27,.atoms=6,.goal={POS(5),0}};
        for (unsigned i=0; i<6; ++i) g.obj[i].op=list ? LIST : NAT;
        g.obj[6].op=list ? NIL : ZERO;
        unsigned vars[]={x,y,w,z};
        for (unsigned i=0; i<4; ++i) {
            unsigned t=7+5*i, v=vars[i];
            g.obj[t]=(Object){list ? CAT : PLUS,v,6};
            g.obj[t+1]=(Object){APP,tag,t};
            g.obj[t+2]=(Object){APP,tag,v};
            g.obj[t+3]=(Object){APP,255-tag,t+1};
            g.obj[t+4]=(Object){APP,255-tag,t+2};
            g.atom[i+2]=(Atom)E(t+3,t+4);
        }
        g.atom[0]=(Atom)E(7,x);
        g.atom[1]=(Atom)E(8,9);
        uint8_t cert[2][20];
        for (unsigned i=0; i<2; ++i) {
            unsigned v=vars[i+1];
            uint8_t p[]={DEF,0,CONG,1,CONG,2,SAVE,LOAD,0,INST,3+i,x,v,
                         SAVE,LOAD,1,INST,5,v,z};
            CHECK(VERIFY(g,p)==9);
            memcpy(cert[i],p,sizeof p);
            ++valid;
            BAD_FIELDS(g,p,EDIT(p[8],1),EDIT(p[10],4-i),EDIT(p[11],z),
                       EDIT(p[12],v+1),EDIT(p[15],0),EDIT(p[15],2),
                       EDIT(p[17],4),EDIT(p[19],z+1));
            /* A complete proof followed by another live fact, a misplaced
               phase change, or a truncated operand is not a certificate. */
            uint8_t tail[sizeof p+3];
            memcpy(tail,p,sizeof p);
            uint8_t suffix[][3]={{LOAD,1},{INST,5,z},{RUP,1,255},{STEP}};
            unsigned width[]={2,3,3,1};
            for (unsigned j=0; j<COUNT(suffix); ++j) {
                memcpy(tail+sizeof p,suffix[j],3);
                CHECK(!check_goal(&g,tail,sizeof p+width[j],&arena));
                ++negatives;
            }
        }
        for (unsigned i=0; i<2; ++i) {
            uint8_t p[20];
            memcpy(p,cert[i],14);
            memcpy(p+14,cert[1-i]+14,6);
            REJECT(g,p);
            ++splices;
        }
        /* Relabel both sides together. Local congruence still holds;
           the substituted instance must preserve both labels. */
        for (unsigned i=0; i<4; ++i)
        for (unsigned level=0; level<2; ++level) {
            unsigned a=8+5*i+2*level, path=i==2;
            g.obj[a].symbol^=0x81;
            g.obj[a+1].symbol^=0x81;
            REJECT(g,cert[path]);
            if (i==1 || i==2) CHECK(VERIFY(g,cert[1-path])==9);
            g.obj[a].symbol^=0x81;
            g.obj[a+1].symbol^=0x81;
        }
        CHECK(VERIFY(g,cert[0])==9 && VERIFY(g,cert[1])==9);
    }
    CHECK(valid==184320 && splices==valid && negatives-before==17*valid);
    printf("instance_paths=%zu splices=%zu instance_paths_rejected=%zu\n",
           valid,splices,negatives-before);
}

/* x>=2, y>=-3, z<=limit imply a(x-2)+b(y+3)>=z-limit.
   Each step increases x and y by at least one, z by at most a+b.
   Both bounds are tight, even when limit is near an int32 endpoint. */
static void check_weighted_steps(void) {
    size_t before=negatives, valid=0;
    for (int a=1; a<=255; ++a)
    for (int b=1; b<=255; ++b) if (a!=b) {
        int limit=(a&1) ? INT32_MIN+1024 : INT32_MAX-1024;
        int c=limit-2*a+3*b;
        Goal g={.atoms=8,.hyps=6,.split=3,.next=7,.goal={POS(3),0},
            .atom={GE(-2,1),GE(3,0,1),GE(limit,0,0,-1),GE(c,a,b,-1),
                   GE(-1,-1,0,0,1),GE(-1,0,-1,0,0,1),GE(a+b,0,0,1,0,0,-1),
                   GE(c,0,0,0,a,b,-1)},
            .hyp={{1,0},{2,0},{4,0},{16,0},{32,0},{64,0}}};
        uint8_t p[]={HYP,0,HYP,1,HYP,2,FARKAS,3,3,a,b,1,STEP,
                     IH,HYP,3,HYP,4,HYP,5,FARKAS,7,4,1,a,b,1};
        CHECK(VERIFY(g,p)==10);
        ++valid;
        BAD_FIELDS(g,p,EDIT(g.split,2),EDIT(g.split,4),EDIT(g.next,6),
                   EDIT(p[5],3),EDIT(p[8],2),EDIT(p[8],4),EDIT(p[9],a-1),
                   EDIT(p[10],b+1),EDIT(p[15],2),EDIT(p[22],3),EDIT(p[22],5),
                   EDIT(p[23],2),EDIT(p[24],a+1),EDIT(p[25],b-1));
        for (unsigned i=0; i<8; ++i) {
            /* Weaken each premise in isolation. */
            if (i==3 || i==7) continue;
            ++g.atom[i].linear[0];
            REJECT(g,p);
            --g.atom[i].linear[0];
        }
        /* Strengthen, then relax, both copies of the invariant. */
        --g.atom[3].linear[0];
        --g.atom[7].linear[0];
        REJECT(g,p);
        g.atom[3].linear[0]+=2;
        g.atom[7].linear[0]+=2;
        CHECK(VERIFY(g,p)==10);
    }
    CHECK(valid==255*254 && negatives-before==21*valid);
    printf("weighted_steps=%zu weighted_steps_rejected=%zu\n",valid,negatives-before);
}

/* A balanced tree of eight unit premises and seven binary implications.
   Check every choice of sign on all fifteen nodes. The layouts exercise
   low, high and interleaved atom masks independently of the save order. */
static void check_signed_trees(void) {
    const unsigned start[]={0,31,15}, stride[]={1,31,7};
    size_t before=negatives, valid=0, models=0;
    for (unsigned layout=0; layout<COUNT(start); ++layout)
    for (unsigned signs=0; signs<POS(15); ++signs) {
        Goal g={.atoms=MAX,.hyps=15};
        uint32_t bit[15], model=0;
        unsigned id[15];
        for (unsigned i=0; i<MAX; ++i) g.atom[i].op=PROP;
        for (unsigned i=0; i<15; ++i) {
            id[i]=(start[layout]+stride[layout]*i)%MAX;
            bit[i]=POS(id[i]);
            if (!(signs&POS(i))) model|=bit[i];
        }
        g.goal=(Clause){bit[0]&model,bit[0]&~model};
        uint8_t p[100];
        unsigned n=0;
        for (unsigned i=15; i--;) {
            uint32_t children=i<7 ? bit[2*i+1]|bit[2*i+2] : 0;
            g.hyp[i]=(Clause){(bit[i]&model)|(children&~model),
                              (bit[i]&~model)|(children&model)};
            if (i<7) {
                /* The descending order puts node j in slot 14-j. */
                uint8_t join[]={LOAD,13-2*i,LOAD,12-2*i,HYP,i,RUP,3,1,
                                id[i] | ((signs&POS(i)) ? NEG : 0)};
                memcpy(p+n,join,sizeof join);
                n+=sizeof join;
            } else {
                p[n++]=HYP; p[n++]=i;
            }
            if (i) p[n++]=SAVE;
        }
        CHECK(n==sizeof p && VERIFY(g,p)==50);
        ++valid;
        /* Reverse any literal in a row. Falsifying that node and its
           ancestors now satisfies every premise but not the goal. */
        for (unsigned i=0; i<15; ++i) {
            uint32_t witness=model;
            for (unsigned j=i+1; j; j/=2) witness^=bit[j-1];
            CHECK(!holds(g.goal,witness));
            Clause row=g.hyp[i];
            for (uint32_t left=row.pos|row.neg; left; left&=left-1) {
                uint32_t flip=left&-left;
                g.hyp[i]=(Clause){row.pos^flip,row.neg^flip};
                for (unsigned j=0; j<15; ++j) CHECK(holds(g.hyp[j],witness));
                REJECT(g,p);
                ++models;
                g.hyp[i]=row;
            }
        }
        /* The premises are valid again. Each join needs both distinct
           child slots and the correct polarity on its conclusion. */
        for (unsigned i=24; i<n; i+=11)
            BAD_FIELDS(g,p,EDIT(p[i+1],p[i+3]),EDIT(p[i+3],p[i+1]),
                       EDIT(p[i+9],p[i+9]^NEG));
        CHECK(VERIFY(g,p)==50);
    }
    CHECK(valid==3*32768 && models==29*valid && negatives-before==50*valid);
    printf("signed_trees=%zu tree_models=%zu tree_rejected=%zu\n",
           valid,models,negatives-before);
}

/* Units 0 and 1 seed a DAG in which each subsequent node needs both
   preceding nodes. Every interior result is shared by two later joins.
   Permute all 32 atom positions independently of the saved slot order. */
static void check_shared_windows(void) {
    size_t before=negatives, valid=0, models=0;
    for (unsigned stride=1; stride<16; stride+=2)
    for (uint32_t signs=0; signs<4096; ++signs) {
        Goal g={.atoms=MAX,.hyps=MAX};
        uint32_t bit[MAX], suffix=0, model=0;
        uint8_t p[6+11*(MAX-2)-1];
        unsigned n=0;
        for (unsigned i=0; i<MAX; ++i) {
            unsigned id=(stride*i+signs/128)%MAX;
            bit[i]=POS(id);
            g.atom[id].op=PROP;
            if (signs & POS(i%12)) model|=bit[i];
            uint32_t deps=i<2 ? 0 : bit[i-1]|bit[i-2];
            g.hyp[i]=(Clause){(bit[i]&model)|(deps&~model),
                              (bit[i]&~model)|(deps&model)};
            if (i<2) {
                p[n++]=HYP; p[n++]=i;
            } else {
                unsigned lit=id | (bit[i]&model ? 0 : NEG);
                uint8_t join[]={LOAD,i-2,LOAD,i-1,HYP,i,RUP,3,1,lit};
                memcpy(p+n,join,sizeof join);
                n+=sizeof join;
            }
            if (i+1<MAX) p[n++]=SAVE;
        }
        uint32_t last=bit[MAX-1];
        g.goal=(Clause){last&model,last&~model};
        CHECK(n==sizeof p && VERIFY(g,p)==153);
        ++valid;
        /* Flipping a dependency or the output breaks the first link at
           i. Invert the whole suffix: each later row has a false input. */
        for (unsigned i=MAX; i--;) {
            suffix|=bit[i];
            if (!i) suffix^=bit[1]; /* Independent second seed. */
            uint32_t witness=model^suffix;
            CHECK(!holds(g.goal,witness));
            Clause row=g.hyp[i];
            for (uint32_t bits=row.pos|row.neg; bits; bits&=bits-1) {
                uint32_t change=bits&-bits;
                g.hyp[i]=(Clause){row.pos^change,row.neg^change};
                for (unsigned j=0; j<MAX; ++j) CHECK(holds(g.hyp[j],witness));
                REJECT(g,p);
                ++models;
                g.hyp[i]=row;
            }
        }
        /* No circular imports from the current or a future save slot;
           neither can a join use the preceding implication as its own. */
        for (unsigned i=2; i<MAX; ++i) {
            unsigned j=6+11*(i-2);
            BAD_FIELDS(g,p,EDIT(p[j+1],i),EDIT(p[j+3],i+1),EDIT(p[j+5],i-1));
        }
        CHECK(VERIFY(g,p)==153);
    }
    CHECK(valid==32768 && models==92*valid && negatives-before==182*valid);
    printf("window_dags=%zu window_models=%zu window_rejected=%zu\n",
           valid,models,negatives-before);
}

/* Weighted difference of a signed and an unsigned 16-bit coordinate.
   Encode x >= -32768 and y <= 65535 using strict negated inequalities.
   The corner (-32768,65535) attains the exact bound for every weight. */
static void check_mixed_corners(void) {
    size_t before=negatives, valid=0;
    for (int a=1; a<=255; ++a)
    for (int b=1; b<=255; ++b) {
        int c=32768*a+65535*b;
        Goal g={.atoms=3,.hyps=2,.goal={4,0},
            .hyp={{0,1},{0,2}},
            .atom={GE(-32769,-1),GE(-65536,0,1),GE(c,a,-b)}};
        uint8_t p[]={HYP,0,HYP,1,FARKAS,2,2,a,b};
        CHECK(VERIFY(g,p)==3);
        ++valid;
        BAD_FIELDS(g,p,EDIT(p[1],1),EDIT(p[3],0),EDIT(p[5],NEG|2),
                   EDIT(p[7],a-1),EDIT(p[8],b-1),EDIT(p[7],a+1),EDIT(p[8],b+1));
        /* Relax either input by one, or tighten the conclusion by one.
           The adjacent corner witnesses each failed implication. */
        for (unsigned i=0; i<3; ++i) {
            --g.atom[i].linear[0];
            int x=-32768-(i==0), y=65535+(i==1);
            CHECK(g.atom[0].linear[0]-x<0 && g.atom[1].linear[0]+y<0);
            CHECK(g.atom[2].linear[0]+a*x-b*y<0);
            REJECT(g,p);
            ++g.atom[i].linear[0];
        }
        ++g.atom[2].linear[0];
        CHECK(VERIFY(g,p)==3);
    }
    CHECK(valid==65025 && negatives-before==10*valid);
    printf("mixed_corners=%zu corner_rejected=%zu\n",valid,negatives-before);
}

/* Ten layers of three facts, followed by one conclusion. Every fact
   requires all three facts in the previous layer. Rotate the witnesses
   independently of placement in the atom mask, including its top bit. */
static void check_triple_layers(void) {
    enum { width=3, rows=31, start=9, span=13 };
    size_t before=negatives, valid=0, models=0;
    for (unsigned stride=1; stride<16; stride+=2)
    for (unsigned signs=0; signs<4096; ++signs) {
        Goal g={.atoms=MAX,.hyps=rows};
        uint32_t bits[rows], positive=0, affected=0;
        uint8_t p[start+span*(rows-width)-1];
        unsigned n=0;
        for (unsigned i=0; i<MAX; ++i) g.atom[i].op=PROP;
        for (unsigned i=0; i<rows; ++i) {
            unsigned atom=(stride*i+signs/128)%MAX;
            bits[i]=POS(atom);
            if (signs & POS(i%12)) positive|=bits[i];
            uint32_t deps=0;
            if (i<width) {
                p[n++]=HYP; p[n++]=i;
            } else {
                unsigned base=i-i%width-width;
                for (unsigned j=0; j<width; ++j) {
                    unsigned k=base+(i+j+signs)%width;
                    deps|=bits[k];
                    p[n++]=LOAD; p[n++]=k;
                }
                p[n++]=HYP; p[n++]=i;
                p[n++]=RUP; p[n++]=4; p[n++]=1;
                p[n++]=atom | (positive&bits[i] ? 0 : NEG);
            }
            if (i+1<rows) p[n++]=SAVE;
            g.hyp[i]=(Clause){(bits[i]&positive)|(deps&~positive),
                              (bits[i]&~positive)|(deps&positive)};
        }
        uint32_t last=bits[rows-1];
        g.goal=(Clause){last&positive,last&~positive};
        CHECK(n==sizeof p && VERIFY(g,p)==173);
        ++valid;
        /* Changing a single literal admits a countermodel. Invert this
           row's result and all later layers, but not its siblings. */
        for (unsigned i=rows; i--;) {
            uint32_t witness=positive^affected^bits[i];
            CHECK(!holds(g.goal,witness));
            Clause row=g.hyp[i];
            for (uint32_t mask=row.pos|row.neg; mask; mask&=mask-1) {
                uint32_t change=mask&-mask;
                g.hyp[i]=(Clause){row.pos^change,row.neg^change};
                for (unsigned j=0; j<rows; ++j) CHECK(holds(g.hyp[j],witness));
                REJECT(g,p);
                ++models;
                g.hyp[i]=row;
            }
            if (i%width==0)
                for (unsigned k=i; k<i+width && k<rows; ++k) affected|=bits[k];
        }
        /* All three saved slots are necessary even when the same
           hypothesis supplied valid evidence for a sibling. */
        for (unsigned i=width; i<rows; ++i) {
            unsigned j=start+span*(i-width);
            BAD_FIELDS(g,p,EDIT(p[j+1],p[j+3]),EDIT(p[j+3],p[j+5]),
                       EDIT(p[j+5],p[j+1]),EDIT(p[j+7],i-1));
        }
        CHECK(VERIFY(g,p)==173);
    }
    CHECK(valid==32768 && models==115*valid && negatives-before==227*valid);
    printf("triple_dags=%zu triple_models=%zu triple_rejected=%zu\n",
           valid,models,negatives-before);
}

/* The first two rows force y >= 1. Their weighted constants and
   x-coefficients cancel only after products wider than 32 bits. The
   point (1,1,0) attains equality for every pair of positive weights. */
static void check_cancelling_products(void) {
    size_t before=negatives, valid=0;
    for (int a=1; a<=255; ++a)
    for (int b=1; b<=255; ++b) {
        if (a==b) continue;
        Goal g={.atoms=4,.hyps=3,.goal={8,0},.hyp={{1,0},{2,0},{4,0}},
            .atom={GE(INT32_MIN,INT32_MAX,1),GE(INT32_MAX,-INT32_MAX),
                   GE(0,0,0,-1),GE(-a,0,a,-b)}};
        uint8_t p[]={HYP,0,HYP,1,HYP,2,FARKAS,3,3,a,a,b};
        CHECK(VERIFY(g,p)==4);
        ++valid;
        /* Swapping the rows preserves the proof only if the matching
           weights move with them. */
        for (unsigned i=0; i<2; ++i) {
            p[2*i+1]=2; p[5]=i;
            REJECT(g,p);
            p[9+i]=b; p[11]=a;
            CHECK(VERIFY(g,p)==4);
            p[2*i+1]=i; p[5]=2;
            REJECT(g,p);
            p[9+i]=a; p[11]=b;
        }
        --g.atom[3].linear[0];
        REJECT(g,p);
    }
    CHECK(valid==255*254 && negatives-before==5*valid);
    printf("wide_products=%zu products_rejected=%zu\n",valid,negatives-before);
}

/* Two entry facts feed seven unrolled loop iterations and one exit.
   Each phi has its own guard and two incoming edges. The checker must
   join complementary branches even if both saved facts have the same
   sign. Use all 32 atoms: 17 states followed by 15 independent guards. */
static void check_phi_feedback(void) {
    enum { states=17, start=6, span=13 };
    size_t before=negatives, valid=0, models=0;
    for (unsigned signs=0; signs<32768; ++signs) {
        uint32_t truth=3u | (signs<<2), last=POS(states-1);
        Goal g={.atoms=MAX,.hyps=MAX,.hyp={{1,0},{2,0}},
                .goal={last&truth,last&~truth}};
        uint8_t p[start+(states-2)*span-1]={HYP,0,SAVE,HYP,1,SAVE};
        unsigned n=start;
        for (unsigned i=0; i<MAX; ++i) g.atom[i].op=PROP;
        for (unsigned i=2; i<states; ++i) {
            unsigned head=i-i%2, row=2*i-2;
            uint32_t result=POS(i), guard=POS(i+15);
            for (unsigned arm=0; arm<2; ++arm) {
                unsigned prev=head-2+arm;
                uint32_t source=POS(prev);
                g.hyp[row+arm]=(Clause){
                    (result&truth)|(source&~truth)|(arm ? 0 : guard),
                    (result&~truth)|(source&truth)|(arm ? guard : 0)};
                p[n++]=LOAD; p[n++]=prev;
            }
            p[n++]=HYP; p[n++]=row;
            p[n++]=HYP; p[n++]=row+1;
            p[n++]=RUP; p[n++]=4; p[n++]=1;
            p[n++]=i | (result&truth ? 0 : NEG);
            if (i+1<states) p[n++]=SAVE;
        }
        CHECK(n==sizeof p && VERIFY(g,p)==93);
        ++valid;
        /* Select the changed edge, falsify its result, then route both
           successors through that state. All later states can be false. */
        for (unsigned row=0; row<MAX; ++row) {
            unsigned state=row<2 ? row : 1+row/2;
            unsigned next=state-state%2+2;
            uint32_t later=(POS(states)-1)&~(POS(next)-1);
            uint32_t witness=truth^POS(state)^later;
            if (row>=2 && row%2) witness|=POS(state+15);
            if (state%2)
                for (unsigned j=next; j<next+2 && j<states; ++j) witness|=POS(j+15);
            CHECK(!holds(g.goal,witness));
            Clause h=g.hyp[row];
            for (uint32_t m=h.pos|h.neg; m; m&=m-1) {
                uint32_t flip=m&-m;
                g.hyp[row]=(Clause){h.pos^flip,h.neg^flip};
                for (unsigned k=0; k<MAX; ++k) CHECK(holds(g.hyp[k],witness));
                REJECT(g,p);
                ++models;
                g.hyp[row]=h;
            }
        }
        /* An aliased load or duplicated edge leaves one path open. */
        for (unsigned j=start; j<sizeof p; j+=span) {
            BAD_FIELDS(g,p,EDIT(p[j+1],p[j+3]),EDIT(p[j+3],p[j+1]),
                       EDIT(p[j+5],p[j+7]),EDIT(p[j+7],p[j+5]));
        }
        CHECK(VERIFY(g,p)==93);
    }
    CHECK(valid==32768 && models==92*valid && negatives-before==152*valid);
    printf("phi_loops=%zu phi_models=%zu phi_rejected=%zu\n",valid,models,negatives-before);
}

/* Negating the first inequality gives 2^31 * (x-1) >= 0. The second
   cancels all but one unit of that coefficient. The invariant is tight
   at (1,0,1) and after swapping the lower bounds on x and y. */
static void check_swapped_bounds(void) {
    size_t before=negatives, valid=0;
    for (int a=1; a<=255; ++a)
    for (int b=1; b<=255; ++b) if (a!=b) {
        Goal g={.atoms=8,.hyps=6,.split=3,.next=7,.goal={8,0},
            .hyp={{0,1},{2,0},{4,0},{16,0},{32,0},{64,0}},
            .atom={GE(INT32_MAX,INT32_MIN),GE(INT32_MAX,-INT32_MAX,1),
                   GE(1,0,0,-1),GE(b-a,a,a,-b),
                   GE(0,0,-1,0,1),GE(0,-1,0,0,0,1),GE(0,0,0,1,0,0,-1),
                   GE(b-a,0,0,0,a,a,-b)}};
        uint8_t p[]={HYP,0,HYP,1,HYP,2,FARKAS,3,3,a,a,b,STEP,
                     IH,HYP,3,HYP,4,HYP,5,FARKAS,7,4,1,a,a,b};
        CHECK(VERIFY(g,p)==10);
        ++valid;
        BAD_FIELDS(g,p,EDIT(p[9],b),EDIT(p[11],a),EDIT(p[15],4),EDIT(p[17],3),
                   EDIT(p[23],2),EDIT(p[24],b),EDIT(p[26],a));
        --g.atom[0].linear[0]; REJECT(g,p);
        ++g.atom[0].linear[0];
        /* Reusing the other incoming coordinate breaks conservation,
           even though the outgoing coordinates have equal weights. */
        for (unsigned i=1; i<=2; ++i) {
            Atom *step=&g.atom[3+i];
            step->linear[3-i]=0;
            step->linear[i]=-1;
            REJECT(g,p);
            step->linear[i]=0;
            step->linear[3-i]=-1;
        }
        CHECK(VERIFY(g,p)==10);
    }
    CHECK(valid==255*254 && negatives-before==10*valid);
    printf("swap_bounds=%zu swap_rejected=%zu\n",valid,negatives-before);
}

/* Unroll ten calls. Each frame saves an argument, then joins an early
   exit with a return that requires the nested result as well. The loop
   exit needs both the outermost argument and the final return. Atoms
   0..10 are inputs, 11..20 returns, 21..30 guards and 31 the exit. */
static void check_call_exits(void) {
    enum { depth=10, unwind=3+9*depth, exit_at=unwind+13*depth };
    size_t before=negatives, valid=0, models=0;
    for (uint32_t signs=0; signs<POS(15); ++signs) {
        uint32_t truth=(signs | (signs<<15)) & (POS(21)-1);
        if (signs&POS(6)) truth|=POS(31);
        Goal g={.atoms=MAX,.hyps=MAX,.goal={truth&POS(31),~truth&POS(31)}};
        uint8_t p[exit_at+10]={HYP,0,SAVE};
        unsigned n=3;
        for (unsigned i=0; i<MAX; ++i) g.atom[i].op=PROP;
        for (unsigned i=0; i<=depth; ++i) {
            uint32_t arg=POS(i), source=i ? POS(i-1) : 0;
            g.hyp[i]=(Clause){(arg&truth)|(source&~truth),(arg&~truth)|(source&truth)};
            if (i) {
                uint8_t call[]={LOAD,i-1,HYP,i,RUP,2,1,i | (arg&truth ? 0 : NEG),SAVE};
                memcpy(p+n,call,sizeof call);
                n+=sizeof call;
            }
        }
        for (unsigned i=0; i<depth; ++i) {
            unsigned arg=depth-i-1, ret=11+i, row=11+2*i;
            uint32_t result=POS(ret), guard=POS(21+i);
            for (unsigned arm=0; arm<2; ++arm) {
                uint32_t deps=POS(arg) | (arm ? POS(ret-1) : 0);
                g.hyp[row+arm]=(Clause){(result&truth)|(deps&~truth)|(arm ? 0 : guard),
                                        (result&~truth)|(deps&truth)|(arm ? guard : 0)};
            }
            uint8_t join[]={LOAD,arg,LOAD,ret-1,HYP,row,HYP,row+1,RUP,4,1,
                            ret | (result&truth ? 0 : NEG),SAVE};
            memcpy(p+n,join,sizeof join);
            n+=sizeof join;
        }
        uint32_t deps=POS(0)|POS(20);
        g.hyp[31]=(Clause){g.goal.pos|(deps&~truth),g.goal.neg|(deps&truth)};
        uint8_t leave[]={LOAD,0,LOAD,20,HYP,31,RUP,3,1,31 | (g.goal.pos ? 0 : NEG)};
        CHECK(n==exit_at);
        memcpy(p+n,leave,sizeof leave);
        CHECK(VERIFY(g,p)==106);
        ++valid;
        /* Take every nested return except a changed early exit. Reverse
           just the affected suffix of the call and return facts. */
        for (unsigned row=0; row<MAX; ++row) {
            unsigned first=row<=depth ? row : 11+(row-11)/2;
            uint32_t guards=POS(31)-POS(21);
            if (row>depth && row<31 && row%2) guards^=POS(first+10);
            uint32_t witness=(truth^(POS(21)-POS(first))^POS(31))|guards;
            CHECK(!holds(g.goal,witness));
            Clause h=g.hyp[row];
            for (uint32_t bits=h.pos|h.neg; bits; bits&=bits-1) {
                uint32_t flip=bits&-bits;
                g.hyp[row]=(Clause){h.pos^flip,h.neg^flip};
                for (unsigned k=0; k<MAX; ++k) CHECK(holds(g.hyp[k],witness));
                REJECT(g,p);
                ++models;
                g.hyp[row]=h;
            }
        }
        /* Forward arguments, aliased saves, repeated branches and
           returns from a different frame cannot stand in for this one. */
        for (unsigned j=3; j<unwind; j+=9)
            BAD_FIELDS(g,p,EDIT(p[j+1],p[j+1]+1),EDIT(p[j+3],p[j+3]-1),
                       EDIT(p[j+7],p[j+7]^NEG));
        for (unsigned j=unwind; j<exit_at; j+=13)
            BAD_FIELDS(g,p,EDIT(p[j+1],p[j+3]),EDIT(p[j+3],p[j+1]),
                       EDIT(p[j+5],p[j+7]),EDIT(p[j+7],p[j+5]),
                       EDIT(p[j+3],p[j+3]-2),EDIT(p[j+11],p[j+11]^NEG));
        BAD_FIELDS(g,p,EDIT(p[n+1],20),EDIT(p[n+3],0),EDIT(p[n+3],19));
        CHECK(VERIFY(g,p)==106);
    }
    CHECK(valid==32768 && models==94*valid && negatives-before==187*valid);
    printf("call_exits=%zu call_models=%zu call_rejected=%zu\n",valid,models,negatives-before);
}

/* x+c = ~(~x-c) with identical unsigned overflow and borrow. Use all
   circular runs of ones, including those crossing bit 63. For unequal
   constants, x at the last safe sum for the smaller constant separates the
   two flags and the two results, even when one constant is zero. */
static void check_complement_overflow(void) {
    size_t before=negatives, valid=0;
    for (unsigned width=0; width<=64; ++width)
    for (unsigned start=0; start<(width && width<64 ? 64u : 1u); ++start) {
        uint64_t low=width ? UINT64_MAX>>(64-width) : 0;
        uint64_t c=start ? (low<<start)|(low>>(64-start)) : low;
        Goal g={.words=7,.atoms=2,.goal={1,0},
            .word={VAR(0),{.op=CONST,.constant=c},WORD(ADD,0,1),WORD(NOT,0,0),
                   {.op=CONST,.constant=c},WORD(SUB,3,4),WORD(NOT,5,0)},
            .atom={ATOM(WORD_EQ,2,6),ATOM(FLAG_EQ,2,5)}};
        const uint8_t sum[]={BLAST,0,9}, overflow_proof[]={BLAST,1,9};
        CHECK(VERIFY(g,sum)==1);
        g.goal.pos=2;
        CHECK(VERIFY(g,overflow_proof)==1);
        ++valid;
        for (unsigned bit=0; bit<64; ++bit) {
            uint64_t d=c^(UINT64_C(1)<<bit), x=~(c<d ? c : d);
            CHECK(x+c!=~(~x-d) && (x+c<x)!=(~x<d));
            g.word[4].constant=d;
            g.goal.pos=1;
            REJECT(g,sum);
            g.goal.pos=2;
            REJECT(g,overflow_proof);
        }
    }
    CHECK(valid==4034 && negatives-before==128*valid);
    printf("complement_sums=%zu complement_rejected=%zu\n",valid,negatives-before);
}

/* Fifteen guarded calls can either leave the loop or pass control to
   the next body. Learn each return as an implication, not a unit: the
   outermost input is unavailable until the last propagation. */
static void check_early_exits(void) {
    enum { levels=15, span=12, end=3+levels*span };
    size_t before=negatives, valid=0, models=0;
    for (uint32_t signs=0; signs<POS(levels); ++signs) {
        uint32_t done=POS(31), activations=POS(16)-1;
        uint32_t truth=signs | ((signs&1) ? POS(15) : 0) | ((signs&2) ? done : 0);
        unsigned exit_lit=31 | (done&truth ? 0 : NEG);
        Goal g={.atoms=MAX,.hyps=MAX,.goal={done&truth,done&~truth}};
        uint8_t p[end+8]={HYP,31,SAVE};
        for (unsigned i=0; i<MAX; ++i) g.atom[i].op=PROP;
        g.hyp[0]=(Clause){1&truth,1&~truth};
        g.hyp[31]=(Clause){(done&truth)|(POS(15)&~truth),(done&~truth)|(POS(15)&truth)};
        for (unsigned i=levels; i--;) {
            uint32_t arg=POS(i), next=POS(i+1), guard=POS(i+16);
            unsigned row=2*i+1, slot=levels-i-1;
            g.hyp[row]=(Clause){(arg&~truth)|(done&truth)|guard,(arg&truth)|(done&~truth)};
            g.hyp[row+1]=(Clause){(arg&~truth)|(next&truth),(arg&truth)|(next&~truth)|guard};
            uint8_t join[]={HYP,row,HYP,row+1,LOAD,slot,RUP,3,2,
                            i | (arg&truth ? NEG : 0),exit_lit,SAVE};
            memcpy(p+3+slot*span,join,sizeof join);
        }
        uint8_t leave[]={HYP,0,LOAD,levels,RUP,2,1,exit_lit};
        memcpy(p+end,leave,sizeof leave);
        CHECK(VERIFY(g,p)==80);
        ++valid;
        /* Reach the damaged edge, take it, and falsify all later inputs
           plus the exit. Every polarity edit now has a countermodel. */
        for (unsigned row=0; row<MAX; ++row) {
            unsigned reached=(row+1)/2;
            uint32_t guards=done-POS(16);
            if (row%2 && row<31) guards^=POS(16+row/2);
            uint32_t suffix=activations&~(POS(reached)-1);
            uint32_t witness=(truth^suffix^done)|guards;
            CHECK(!holds(g.goal,witness));
            Clause h=g.hyp[row];
            for (uint32_t m=h.pos|h.neg; m; m&=m-1) {
                uint32_t flip=m&-m;
                g.hyp[row]=(Clause){h.pos^flip,h.neg^flip};
                for (unsigned k=0; k<MAX; ++k) CHECK(holds(g.hyp[k],witness));
                REJECT(g,p);
                ++models;
                g.hyp[row]=h;
            }
        }
        /* Neither arm can be omitted. The saved return must refer to
           the next input, and both literals must survive the join. */
        for (unsigned j=3; j<end; j+=span)
            BAD_FIELDS(g,p,EDIT(p[j+1],p[j+3]),EDIT(p[j+3],p[j+1]),
                       EDIT(p[j+5],p[j+5]+1),EDIT(p[j+3],31),
                       EDIT(p[j+9],p[j+9]+1),EDIT(p[j+9],p[j+9]^NEG),
                       EDIT(p[j+10],p[j+10]^NEG),EDIT(p[j+10],p[j+9]));
        BAD_FIELDS(g,p,EDIT(p[end+1],1),EDIT(p[end+3],levels-1));
        CHECK(VERIFY(g,p)==80);
    }
    CHECK(valid==32768 && models==93*valid && negatives-before==215*valid);
    printf("early_exits=%zu exit_models=%zu exit_rejected=%zu\n",valid,models,negatives-before);
}

/* Doubling and adding a word to itself agree on the result and on
   overflow. A changed bit at 63 only affects overflow. Any lower bit
   affects the result but leaves the two terminal carries equal, even
   with independent intermediate carries. Input zero witnesses both. */
static void check_double_overflow(void) {
    size_t before=negatives, valid=0;
    for (unsigned i=0; i<64; ++i)
    for (unsigned j=i; j<64; ++j) {
        uint64_t c=(UINT64_C(1)<<i)|(UINT64_C(1)<<j);
        Goal g={.words=7,.atoms=2,.goal={1,0},
            .word={VAR(0),{.op=CONST,.constant=c},WORD(XOR,0,1),WORD(ADD,2,2),
                   {.op=CONST,.constant=c},WORD(XOR,0,4),WORD(DOUBLE,5,0)},
            .atom={ATOM(WORD_EQ,3,6),ATOM(FLAG_EQ,3,6)}};
        const uint8_t value[]={BLAST,0,9}, flag[]={BLAST,1,15};
        CHECK(VERIFY(g,value)==1);
        g.goal.pos=2;
        CHECK(VERIFY(g,flag)==1);
        ++valid;
        for (unsigned bit=0; bit<64; ++bit) {
            uint64_t d=c^(UINT64_C(1)<<bit);
            g.word[4].constant=d;
            g.goal.pos=1;
            if (bit==63) {
                CHECK(c+c==(d<<1) && VERIFY(g,value)==1);
                CHECK((c+c<c)!=(d>>63));
                g.goal.pos=2;
                REJECT(g,flag);
            } else {
                CHECK(c+c!=(d<<1));
                REJECT(g,value);
                g.goal.pos=2;
                CHECK((c+c<c)==(d>>63) && VERIFY(g,flag)==1);
            }
        }
    }
    CHECK(valid==2080 && negatives-before==64*valid);
    printf("double_overflow=%zu double_rejected=%zu\n",valid,negatives-before);
}

/* Seven swaps use a single guard for both live values at each join.
   Resolve on the guard before propagating the two saved inputs. Neither
   value can be dropped: the exit requires the pair, not just one lane. */
static void check_guarded_swaps(void) {
    enum { states=16, start=6, span=15, exit_at=start+14*span };
    size_t before=negatives, models=0, valid=0;
    for (uint32_t truth=0; truth<POS(states); ++truth) {
        Goal g={.atoms=MAX,.hyps=31,.goal={POS(31),0}};
        uint8_t p[exit_at+10]={HYP,0,SAVE,HYP,1,SAVE};
        for (unsigned i=0; i<MAX; ++i) g.atom[i].op=PROP;
        for (unsigned i=0; i<2; ++i) g.hyp[i]=(Clause){POS(i)&truth,POS(i)&~truth};
        for (unsigned i=2; i<states; ++i) {
            unsigned row=2*i-2, pivot=states+i/2-1;
            uint32_t result=POS(i), guard=POS(pivot);
            for (unsigned arm=0; arm<2; ++arm) {
                uint32_t source=POS((i-2)^arm);
                g.hyp[row+arm]=(Clause){(result&truth)|(source&~truth)|(arm ? 0 : guard),
                                        (result&~truth)|(source&truth)|(arm ? guard : 0)};
            }
            uint8_t join[]={LOAD,i-2,LOAD,(i-2)^1,HYP,row,HYP,row+1,RES,pivot,
                            RUP,3,1,i | (result&truth ? 0 : NEG),SAVE};
            memcpy(p+start+(i-2)*span,join,sizeof join);
        }
        uint32_t pair=POS(14)|POS(15);
        g.hyp[30]=(Clause){POS(31)|(pair&~truth),pair&truth};
        uint8_t leave[]={LOAD,14,LOAD,15,HYP,30,RUP,3,1,31};
        memcpy(p+exit_at,leave,sizeof leave);
        CHECK(VERIFY(g,p)==106);
        ++valid;
        /* Select the damaged arm. Pass that lane through unchanged at
           every later join. Its sibling stays true under the shared guard. */
        for (unsigned row=0; row<g.hyps; ++row) {
            uint32_t witness=truth;
            if (row<30) {
                unsigned state=row<2 ? row : 1+row/2;
                for (unsigned i=state; i<states; i+=2) witness^=POS(i);
                if (row>=2 && row%2) witness|=POS(states+state/2-1);
            }
            CHECK(!holds(g.goal,witness));
            Clause h=g.hyp[row];
            for (uint32_t m=h.pos|h.neg; m; m&=m-1) {
                uint32_t flip=m&-m;
                g.hyp[row]=(Clause){h.pos^flip,h.neg^flip};
                for (unsigned k=0; k<g.hyps; ++k) CHECK(holds(g.hyp[k],witness));
                REJECT(g,p);
                ++models;
                g.hyp[row]=h;
            }
        }
        for (unsigned j=start; j<exit_at; j+=span)
            BAD_FIELDS(g,p,EDIT(p[j+1],p[j+3]),EDIT(p[j+3],p[j+1]),
                       EDIT(p[j+5],p[j+7]),EDIT(p[j+7],p[j+5]),
                       EDIT(p[j+9],p[j+9]+1),EDIT(p[j+13],p[j+13]^NEG));
        BAD_FIELDS(g,p,EDIT(p[exit_at+1],15),EDIT(p[exit_at+3],14));
        CHECK(VERIFY(g,p)==106);
    }
    CHECK(valid==65536 && models==89*valid && negatives-before==175*valid);
    printf("guarded_swaps=%zu swap_models=%zu swap_join_rejected=%zu\n",
           valid,models,negatives-before);
}

/* Sorting each pair of bits with AND and OR preserves the full sum
   and every carry. Use sparse and dense masks, including both ends of
   the word. The last safe input for the smaller addend separates flags. */
static void check_sorted_addends(void) {
    size_t before=negatives, valid=0;
    for (unsigned i=0; i<64; ++i)
    for (unsigned j=i+1; j<64; ++j)
    for (unsigned dense=0; dense<2; ++dense) {
        uint64_t pair=(UINT64_C(1)<<i)|(UINT64_C(1)<<j), c=dense ? ~pair : pair;
        Goal g={.words=7,.atoms=2,.goal={1,0},
            .word={VAR(0),{.op=CONST,.constant=c},WORD(OR,0,1),WORD(AND,0,1),
                   WORD(ADD,2,3),{.op=CONST,.constant=c},WORD(ADD,0,5)},
            .atom={ATOM(WORD_EQ,4,6),ATOM(FLAG_EQ,4,6)}};
        const uint8_t sum[]={BLAST,0,9}, flag[]={BLAST,1,9};
        CHECK(VERIFY(g,sum)==1);
        g.goal.pos=2;
        CHECK(VERIFY(g,flag)==1);
        ++valid;
        for (unsigned bit=0; bit<64; ++bit) {
            uint64_t d=c^(UINT64_C(1)<<bit), x=~(c<d ? c : d);
            uint64_t a=x|c, b=x&c;
            CHECK(a+b!=x+d && (a+b<a)!=(x+d<x));
            g.word[5].constant=d;
            g.goal.pos=1;
            REJECT(g,sum);
            g.goal.pos=2;
            REJECT(g,flag);
        }
        /* At x=~c, aliasing the first AND input to c changes zero
           to c and forces a carry from the all-ones OR result. */
        g.word[5].constant=c;
        uint64_t x=~c, a=x|c;
        CHECK(a+(x&c)==x+c && a+c<a && a+c!=x+c);
        BAD_FIELDS(g,flag,EDIT(g.word[3].a,1));
        g.goal.pos=1;
        BAD_FIELDS(g,sum,EDIT(g.word[3].a,1));
    }
    CHECK(valid==4032 && negatives-before==130*valid);
    printf("sorted_addends=%zu sorted_rejected=%zu\n",valid,negatives-before);
}

/* Sixteen alternatives lead to one exit through pairwise merges. At
   each merge the parent literal inserted by the first resolution must
   not be lost when the second inserts it again. Check the same theorem
   in the opposite direction by propagating a false exit to every leaf. */
static void check_merge_exits(void) {
    enum { leaves=16, start=3, span=7, end=start+31*span };
    size_t before=negatives, valid=0, models=0;
    for (uint32_t signs=0; signs<POS(leaves); ++signs) {
        uint32_t truth=signs|(signs<<leaves), exit_bit=POS(31);
        Goal g={.atoms=MAX,.hyps=MAX,.goal={exit_bit&truth,exit_bit&~truth}};
        uint8_t p[end+2]={HYP,0,SAVE}, q[2*MAX+4];
        for (unsigned i=0; i<MAX; ++i) {
            g.atom[i].op=PROP;
            q[2*i]=HYP;
            q[2*i+1]=31-i;
        }
        uint32_t choices=POS(leaves)-1;
        g.hyp[0]=(Clause){choices&truth,choices&~truth};
        for (unsigned i=0; i<31; ++i) {
            uint32_t child=POS(i), parent=POS(leaves+i/2);
            g.hyp[i+1]=(Clause){(child&~truth)|(parent&truth),(child&truth)|(parent&~truth)};
            /* RES expects its positive pivot on the left. */
            unsigned pos=child&truth;
            uint8_t step[]={pos ? LOAD : HYP,pos ? i : i+1,pos ? HYP : LOAD,
                            pos ? i+1 : i,RES,i,SAVE};
            memcpy(p+start+i*span,step,sizeof step);
        }
        p[end]=LOAD;
        p[end+1]=31;
        uint8_t leave[]={RUP,MAX,1,31 | (exit_bit&truth ? 0 : NEG)};
        memcpy(q+2*MAX,leave,sizeof leave);
        CHECK(VERIFY(g,p)==127 && VERIFY(g,q)==33);
        ++valid;
        /* Make only the path from a leaf to the broken edge true. For
           a broken choice clause, every leaf can stay false instead. */
        for (unsigned row=0; row<MAX; ++row) {
            uint32_t witness=~truth;
            if (row) {
                unsigned i=row-1;
                witness^=POS(i);
                while (i>=leaves) {
                    i=2*(i-leaves);
                    witness^=POS(i);
                }
            }
            CHECK(!holds(g.goal,witness));
            Clause h=g.hyp[row];
            for (uint32_t m=h.pos|h.neg; m; m&=m-1) {
                uint32_t flip=m&-m;
                g.hyp[row]=(Clause){h.pos^flip,h.neg^flip};
                for (unsigned i=0; i<MAX; ++i) CHECK(holds(g.hyp[i],witness));
                REJECT(g,p);
                REJECT(g,q);
                ++models;
                g.hyp[row]=h;
            }
        }
        for (unsigned i=0; i<31; ++i) {
            BAD_FIELDS(g,p,EDIT(p[start+i*span+5],leaves+i/2));
            BAD_FIELDS(g,q,EDIT(q[2*i+1],q[2*i+3]));
        }
        CHECK(VERIFY(g,p)==127 && VERIFY(g,q)==33);
    }
    CHECK(valid==65536 && models==78*valid && negatives-before==218*valid);
    printf("merge_exits=%zu merge_models=%zu merge_rejected=%zu\n",valid,models,negatives-before);
}

/* Carry a predicate down eight equalities either by substitution at
   every link or by composing the links first. Each equality may point
   backwards and each new term can be a variable or its image under f. */
static void check_predicate_transport(void) {
    enum { links=8, objects=2*links+1, chain=2*links, pred=chain+links-1, bytes=2*(3*links+1) };
    size_t valid=0, models=0, before=negatives;
    for (unsigned mask=0; mask<POS(2*links); ++mask) {
        Goal g={.objects=objects,.atoms=MAX,.hyps=links+1,.goal={POS(pred+links),0}};
        uint8_t term[links+1]={0}, edge[links], p[bytes], q[bytes];
        unsigned n=0, m=0;
        for (unsigned i=0; i<=links; ++i) {
            g.obj[i].op=OBJ;
            if (i) {
                g.obj[i+links]=(Object){APP,255,i};
                term[i]=mask&POS(links+i-1) ? i+links : i;
            }
            g.atom[pred+i]=(Atom)ATOM(PRED,0,term[i]);
        }
        g.hyp[links].pos=POS(pred);
        for (unsigned i=0; i<links; ++i) {
            g.atom[i]=(Atom)E(term[i],term[i+1]);
            g.atom[links+i]=(Atom)E(term[i+1],term[i]);
            edge[i]=mask&POS(i) ? links+i : i;
            g.hyp[i].pos=POS(edge[i]);
            if (i) g.atom[chain+i-1]=(Atom)E(term[0],term[i+1]);
        }
        /* SUBST consumes its equality below the predicate. Stack those
           edges in reverse order, unlike the left fold with TRANS. */
        for (unsigned i=0; i<links; ++i) {
            unsigned j=links-1-i;
            p[n++]=HYP; p[n++]=i;
            if (edge[i]!=i) { p[n++]=SYM; p[n++]=i; }
            if (i) { p[n++]=TRANS; p[n++]=chain+i-1; }
            q[m++]=HYP; q[m++]=j;
            if (edge[j]!=j) { q[m++]=SYM; q[m++]=j; }
        }
        p[n++]=HYP; p[n++]=links; p[n++]=SUBST; p[n++]=pred+links;
        q[m++]=HYP; q[m++]=links;
        for (unsigned i=1; i<=links; ++i) { q[m++]=SUBST; q[m++]=pred+i; }
        CHECK(n==m && check_goal(&g,p,n,&arena)==n/2 && check_goal(&g,q,m,&arena)==m/2);
        ++valid;
        for (unsigned cut=0; cut<links; ++cut) {
            /* Interpret f as identity and P as the true half of the cut.
               Replacing either endpoint with any term on the opposite
               side satisfies all premises while leaving P(last) false. */
            unsigned value[objects];
            for (unsigned i=0; i<=links; ++i) value[i]=i<=cut;
            for (unsigned i=links+1; i<g.objects; ++i) value[i]=value[g.obj[i].arg];
            Atom *a=&g.atom[edge[cut]];
            for (unsigned j=0; j<=links; ++j) {
                uint8_t *part=value[a->a]==value[term[j]] ? &a->b : &a->a;
                uint8_t old=*part;
                *part=term[j];
                for (unsigned i=0; i<links; ++i) {
                    Atom e=g.atom[edge[i]];
                    CHECK(value[e.a]==value[e.b]);
                }
                CHECK(value[g.atom[pred].b] && !value[g.atom[pred+links].b]);
                CHECK(!check_goal(&g,p,n,&arena) && !check_goal(&g,q,m,&arena));
                negatives+=2;
                ++models;
                *part=old;
            }
        }
        CHECK(check_goal(&g,p,n,&arena)==n/2 && check_goal(&g,q,m,&arena)==m/2);
    }
    CHECK(valid==65536 && models==72*valid && negatives-before==2*models);
    printf("transport_paths=%zu transport_models=%zu transport_rejected=%zu\n",
           valid,models,negatives-before);
}

/* Each fact after the first two needs both of its predecessors. Derive
   every unit by resolution, then check the final unit independently by
   propagation. A reference to a later fact creates a circular premise. */
static void check_circular_premises(void) {
    enum { facts=16, last=facts-1 };
    size_t before=negatives, valid=0, models=0;
    for (uint32_t flipped=0; flipped<POS(last); ++flipped) {
        Goal g={.atoms=facts,.hyps=facts,.goal={POS(last),0}};
        uint8_t p[2*3+(facts-2)*11+2], q[2*facts+4];
        unsigned n=0;
        for (unsigned i=0; i<facts; ++i) {
            g.atom[i].op=PROP;
            uint32_t need=i<2 ? 0 : POS(i-2)|POS(i-1);
            g.hyp[i]=(Clause){(POS(i)&~flipped)|(need&flipped),
                              (POS(i)&flipped)|(need&~flipped)};
            unsigned first=i<2 ? i : i-2;
            q[2*i]=HYP;
            q[2*i+1]=i;
            /* Positive units go below the rule. Resolve those in reverse
               order before loading the negative units above it. */
            for (unsigned j=first; j<i; ++j)
                if (!(flipped&POS(j))) { p[n++]=LOAD; p[n++]=j; }
            p[n++]=HYP; p[n++]=i;
            for (unsigned j=i; j>first; --j)
                if (!(flipped&POS(j-1))) { p[n++]=RES; p[n++]=j-1; }
            for (unsigned j=first; j<i; ++j)
                if (flipped&POS(j)) { p[n++]=LOAD; p[n++]=j; p[n++]=RES; p[n++]=j; }
            p[n++]=SAVE;
        }
        p[n++]=LOAD; p[n++]=last;
        uint8_t prove[]={RUP,facts,1,last};
        memcpy(q+2*facts,prove,sizeof prove);
        CHECK(n==sizeof p && VERIFY(g,p)==89 && VERIFY(g,q)==17);
        ++valid;
        for (unsigned i=2; i<last; ++i) {
            /* Only facts before the circular rule are true. */
            uint32_t witness=(POS(i)-1)^flipped;
            Clause old=g.hyp[i];
            for (unsigned j=i-2; j<i; ++j)
            for (unsigned k=i+1; k<facts; ++k) {
                uint32_t change=POS(j)|POS(k);
                g.hyp[i]=(Clause){old.pos^(change&flipped),old.neg^(change&~flipped)};
                for (unsigned row=0; row<facts; ++row) CHECK(holds(g.hyp[row],witness));
                CHECK(!holds(g.goal,witness));
                REJECT(g,p);
                REJECT(g,q);
                ++models;
            }
            g.hyp[i]=old;
        }
        CHECK(VERIFY(g,p)==89 && VERIFY(g,q)==17);
    }
    CHECK(valid==32768 && models==182*valid && negatives-before==2*models);
    printf("circular_rules=%zu circular_models=%zu circular_rejected=%zu\n",
           valid,models,negatives-before);
}

/* A choice starts one of two independent paths. Each implication
   advances by two atoms, so the last pair must contain a true literal.
   Test whether a third literal can excuse any one of these steps. */
static void check_optional_edges(void) {
    enum { atoms=16, rows=atoms-1 };
    size_t before=negatives, valid=0, models=0;
    for (uint32_t flipped=0; flipped<POS(atoms); ++flipped) {
        uint32_t ends=POS(atoms-2)|POS(atoms-1);
        Goal g={.atoms=atoms,.hyps=rows,.goal={ends&~flipped,ends&flipped}};
        g.hyp[0]=(Clause){3&~flipped,3&flipped};
        for (unsigned i=0; i<atoms; ++i) g.atom[i].op=PROP;
        for (unsigned i=0; i<atoms-2; ++i) {
            uint32_t from=POS(i), to=POS(i+2);
            g.hyp[i+1]=(Clause){(from&flipped)|(to&~flipped),(from&~flipped)|(to&flipped)};
        }
        uint8_t p[2*rows+5];
        for (unsigned i=0; i<rows; ++i) {
            p[2*i]=HYP;
            p[2*i+1]=rows-1-i;
        }
        uint8_t prove[]={RUP,rows,2,(atoms-2) | (flipped&POS(atoms-2) ? NEG : 0),
                                    (atoms-1) | (flipped&POS(atoms-1) ? NEG : 0)};
        memcpy(p+2*rows,prove,sizeof prove);
        CHECK(VERIFY(g,p)==rows+1);
        ++valid;
        for (unsigned i=0; i<atoms-2; ++i) {
            /* Follow just one path through the source of the edited edge.
               Choose the extra literal's sign to satisfy the new clause. */
            uint32_t witness=flipped;
            for (unsigned j=i%2; j<=i; j+=2) witness^=POS(j);
            Clause old=g.hyp[i+1];
            CHECK(!holds(old,witness) && !holds(g.goal,witness));
            for (unsigned j=0; j<atoms; ++j) {
                if (j==i || j==i+2) continue;
                uint32_t extra=POS(j);
                g.hyp[i+1]=(Clause){old.pos|(extra&witness),old.neg|(extra&~witness)};
                for (unsigned row=0; row<rows; ++row) CHECK(holds(g.hyp[row],witness));
                REJECT(g,p);
                ++models;
            }
            g.hyp[i+1]=old;
        }
        CHECK(VERIFY(g,p)==rows+1);
    }
    CHECK(valid==65536 && models==14*14*valid && negatives-before==models);
    printf("optional_paths=%zu optional_models=%zu optional_rejected=%zu%c",
           valid,models,negatives-before,10);
}

static int literal_value(const int values[], int lit) {
    return lit>0 ? values[lit] : !values[-lit];
}

/* Resolve the opposite of a parity bit backwards through all its XORs.
   Replacing one operand with a different wire of the opposite value flips
   the final bit. Evaluate the whole circuit to witness satisfiability. */
static void check_parity_wires(void) {
    /* Hypotheses follow the constant clause and four clauses per XOR. */
    enum { inputs=16, last=2*inputs, first=2+4*(inputs-1) };
    size_t before=negatives, valid=0, models=0;
    for (uint32_t bits=0; bits<POS(inputs); ++bits) {
        Circuit g={.n=last,.nh=inputs+1};
        int values[last+1]={0,1};
        int p[4*(inputs-1)+5]={CHAIN,first+inputs};
        for (int i=0; i<inputs; ++i) {
            int b=(bits>>i)&1;
            values[i+2]=b;
            g.hyp[i]=b ? i+2 : -(i+2);
            if (!i) continue;
            int out=inputs+1+i, left=i==1 ? 2 : out-1;
            g.gate[out]=(Gate){G_XOR,left,i+2,0};
            int parity=values[left]^b;
            values[out]=parity;
            /* The four clause rows correspond to 00, 11, 10 and 01. */
            int row=2+4*(i-1)+2*parity+b;
            int pair[]={parity ? out : -out,row,g.hyp[i],first+i};
            memcpy(p+2+4*(inputs-1-i),pair,sizeof pair);
        }
        g.hyp[inputs]=values[last] ? -last : last;
        p[COUNT(p)-3]=g.hyp[0];
        p[COUNT(p)-2]=first;
        CHECK(refute(&g,p,COUNT(p),&replay)==1);
        ++valid;
        for (int i=1; i<inputs; ++i) {
            Gate *link=&g.gate[inputs+1+i];
            for (int j=1; j<inputs; ++j) if (i!=j) {
                link->y=values[i+2]==values[j+2] ? -(j+2) : j+2;
                for (int k=inputs+2; k<=last; ++k) {
                    Gate t=g.gate[k];
                    values[k]=values[t.x]^literal_value(values,t.y);
                }
                for (int k=0; k<g.nh; ++k) CHECK(literal_value(values,g.hyp[k]));
                CHECK(!refute(&g,p,COUNT(p),&replay));
                ++negatives;
                ++models;
            }
            link->y=i+2;
        }
        CHECK(refute(&g,p,COUNT(p),&replay)==1);
    }
    CHECK(valid==65536 && models==210*valid && negatives-before==models);
    printf("parity_chains=%zu parity_models=%zu parity_rejected=%zu\n",
           valid,models,negatives-before);
}

int main(int argc, char **argv) {
    if (argc >= 2) {
        FILE *f = fopen(argv[1], "wb");
        if (argc==3) {
            CHECK(f && fwrite(&copy_vc,sizeof copy_vc,1,f)==1 && !fclose(f));
            CHECK(fwrite(copy_p,sizeof copy_p,1,stdout)==1);
            return 0;
        }
        CHECK(f && fwrite(&invariant,sizeof invariant,1,f)==1 && !fclose(f));
        CHECK(fwrite(induct, sizeof induct, 1, stdout) == 1);
        return 0;
    }
    check_structure();
    check_saved_slots();
    check_clause_limit();
    check_induction();
    check_traces();
    check_wide_gates();
    check_logic();
    check_arithmetic();
    check_machine();
    check_bitvectors();
    mutations();
    truth_tables();
    CHECK(negatives >= 142 && prefixes >= 313);
    size_t before=negatives, cuts=prefixes;
    check_rup_orders();
    check_order_cycles();
    CHECK(negatives == before + 128*(720-32) + 3*8 && prefixes == cuts + 8*14);
    check_fork();
    check_intervals();
    check_shared_instances();
    check_diamond();
    check_translated_intervals();
    check_inverse_words();
    check_learned_rup();
    check_scaled_post();
    check_length_instances();
    check_frame_reads();
    check_joined_rup();
    check_shift_borrow();
    check_box_posts();
    CHECK(negatives >= 263500);
    check_transfers();
    CHECK(negatives >= 355660);
    check_resolution_tree();
    CHECK(negatives >= 439628);
    check_nested_congruence();
    check_two_binders();
    check_joined_bounds();
    check_signed_chains();
    CHECK(negatives >= 630668);
    check_guarded_applications();
    check_split_cycles();
    check_shared_binders();
    check_tagged_chains();
    CHECK(negatives >= 946284);
    check_slice_carries();
    check_induction_scope();
    check_congruence_cuts();
    CHECK(negatives >= 1200000);
    check_three_way_rup();
    CHECK(negatives >= 1500000);
    check_three_coordinates();
    CHECK(negatives >= 1900000);
    check_sign_wrap();
    check_disequality();
    check_strict_join();
    check_assignment_tree();
    check_full_width_sums();
    check_masked_pairs();
    check_projection_order();
    check_split_borrows();
    check_rup_ladder();
    check_projection_binders();
    check_forked_congruence();
    check_wide_chains();
    check_instance_splices();
    check_weighted_steps();
    check_signed_trees();
    check_shared_windows();
    check_mixed_corners();
    check_triple_layers();
    check_cancelling_products();
    check_phi_feedback();
    check_swapped_bounds();
    check_call_exits();
    check_complement_overflow();
    check_early_exits();
    check_double_overflow();
    check_guarded_swaps();
    check_sorted_addends();
    check_merge_exits();
    check_predicate_transport();
    check_circular_premises();
    check_optional_edges();
    check_parity_wires();
    CHECK(negatives>=125000000);
    printf("attacks_rejected=%zu strict_prefixes_rejected=%zu\n", negatives, prefixes);
    return 0;
}
