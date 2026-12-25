/* Untrusted certificates. Macros expand to literal prefix-encoded bytes. */
#include "k1.h"
#define K(n) 'K',1,n
#define U TYPE,0
#define V(n) VAR,n
#define D(n) DEF,n
#define For(t) PI,t
#define Fn(t) LAM,t
#define Ap(f,x) APP,f,x
#define Eq(t,x,y) EQ,t,x,y

/* S : forall A B C, (A -> B -> C) -> (A -> B) -> A -> C */
#define S1 PI,V(2),PI,V(2),V(2)
#define S2 PI,V(3),V(3)
static const uint8_t prop[] = {
    K(0), For(U), For(U), For(U), For(S1), For(S2), For(V(4)), V(3),
    Fn(U), Fn(U), Fn(U), Fn(S1), Fn(S2), Fn(V(4)),
    Ap(Ap(V(2),V(0)), Ap(V(1),V(0)))
};

/* forall A (P Q:A->Type), (forall x, P x -> Q x) ->
 *                          (forall x, P x) -> forall x, Q x */
#define PTYPE PI,V(0),U
#define QTYPE PI,V(1),U
#define IMP PI,V(2),PI,Ap(V(2),V(0)),Ap(V(2),V(1))
#define ALLP PI,V(3),Ap(V(3),V(0))
static const uint8_t pred[] = {
    K(0), For(U), For(PTYPE), For(QTYPE), For(IMP), For(ALLP),
        For(V(4)), Ap(V(3),V(0)),
    Fn(U), Fn(PTYPE), Fn(QTYPE), Fn(IMP), Fn(ALLP), Fn(V(4)),
        Ap(Ap(V(2),V(0)), Ap(V(1),V(0)))
};

/* Equality is symmetric for every small type, via transport. */
#define XY Eq(V(2),V(1),V(0))
static const uint8_t sym[] = {
    K(0), For(U), For(V(0)), For(V(1)), For(XY), Eq(V(3),V(1),V(2)),
    Fn(U), Fn(V(0)), Fn(V(1)), Fn(XY),
        SUBST,Fn(V(3)),Eq(V(4),V(0),V(3)),V(0),REFL,V(2)
};

/* Closed definitions: Nat, add x y (recursing on x), succ congruence. */
#define N D(0)
#define PLUS(x,y) APP,APP,D(1),x,y
#define NATDEF IND,PI,V(0),V(1)
#define ADDDEF Fn(N),Fn(N),REC,Fn(N),N,V(0),Fn(N),Fn(N),SUCC,V(0),V(1)
#define Succ(t) SUCC,t
#define CONGDEF Fn(N),Fn(N),Fn(Eq(N,V(1),V(0))), \
    SUBST,Fn(N),Eq(N,Succ(V(3)),Succ(V(0))),V(0),REFL,SUCC,V(2)
#define CONG(a,b,e) APP,APP,APP,D(2),a,b,e

/* forall x y z, (x + y) + z = x + (y + z), by induction on x. */
#define LEFT(x,y,z) APP,APP,D(1),APP,APP,D(1),x,y,z
#define RIGHT(x,y,z) APP,APP,D(1),x,APP,APP,D(1),y,z
#define ASSOC_N Eq(N,LEFT(V(0),V(2),V(1)),RIGHT(V(0),V(2),V(1)))
static const uint8_t assoc[] = {
    K(3), NATDEF, ADDDEF, CONGDEF,
    For(N), For(N), For(N), Eq(N,LEFT(V(2),V(1),V(0)),RIGHT(V(2),V(1),V(0))),
    Fn(N), Fn(N), Fn(N), REC,
        Fn(N), ASSOC_N,
        REFL, PLUS(V(1),V(0)),
        Fn(N), Fn(ASSOC_N), CONG(LEFT(V(1),V(3),V(2)),RIGHT(V(1),V(3),V(2)),V(0)),
        V(2)
};

/* List Word, length, append; step arguments are tail, IH, head. */
#define LISTDEF IND,PI,WORD,PI,V(1),V(2)
#define L D(3)
#define LENDEF Fn(L),REC,Fn(L),N,ZERO,N,Fn(L),Fn(N),Fn(WORD),SUCC,V(1),V(0)
#define CATDEF Fn(L),Fn(L),REC,Fn(L),L,V(0),Fn(L),Fn(L),Fn(WORD),CONS,V(1),V(0),V(1)
#define LENGTH(x) APP,D(4),x
#define LEN_CAT(x,y) APP,D(4),APP,APP,D(5),x,y
#define LEN_PLUS(x,y) APP,APP,D(1),APP,D(4),x,APP,D(4),y
#define LEN_N Eq(N,LEN_CAT(V(0),V(1)),LEN_PLUS(V(0),V(1)))
static const uint8_t length_append[] = {
    K(6), NATDEF, ADDDEF, CONGDEF, LISTDEF, LENDEF, CATDEF,
    For(L), For(L), Eq(N,LEN_CAT(V(1),V(0)),LEN_PLUS(V(1),V(0))),
    Fn(L), Fn(L), REC,
        Fn(L), LEN_N,
        REFL, LENGTH(V(0)),
        Fn(L), Fn(LEN_N), Fn(WORD), CONG(LEN_CAT(V(2),V(3)),LEN_PLUS(V(2),V(3)),V(1)),
        V(1)
};

/* For every pair of input words, CF(x+y) iff wrapped x+y < x. */
#define CF CARRY,V(1),V(0)
#define OVER ULT,ADD,V(1),V(0),V(1)
static const uint8_t overflow[] = {
    K(0), For(WORD), For(WORD), Eq(BIT,CF,OVER),
    Fn(WORD), Fn(WORD), DECIDE,CF,OVER
};

/* x86-64 ADD rax,rax vs SHL rax,1: register and carry projections.
 * No assertion about other flags (in particular AF). */
#define DOUBLE ADD,V(0),V(0)
#define SHIFT SHL1,V(0)
#define ADCF CARRY,V(0),V(0)
#define SHCF MSB,V(0)
static const uint8_t rax[] = {
    K(0), For(WORD), Eq(WORD,DOUBLE,SHIFT), Fn(WORD), DECIDE,DOUBLE,SHIFT
};
static const uint8_t carry[] = {
    K(0), For(WORD), Eq(BIT,ADCF,SHCF), Fn(WORD), DECIDE,ADCF,SHCF
};
