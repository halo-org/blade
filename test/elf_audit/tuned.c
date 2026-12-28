/* Non-executing witnesses for the compiler's tuned Release paths. Check
   individual instruction contracts in the function table, not whole-program
   safety. In particular this does not extend verify.c's accepted subset. */
#include "decode.h"
#include <stdio.h>
#include <stdlib.h>

enum Program { SCAN, DOT, SORT, SHA, PROGRAMS };
enum { FIRST_FRAME=168, PROLOGUE=11, STUB=28, ROW=16, FOOTER=16, CT_POLICY=8 };
typedef struct {
    enum Program program;
    unsigned count;
    unsigned char prefix[5];
    unsigned len, rex;
    int reg, base, index, displacement;
} Form;
/* Prefixes include the opcode, not ModRM. Displacements are encoded units
   (EVEX compressed disp8 uses the tuple scale). NO_REG as base denotes a
   register source. */
static const Form forms[] = {
    {SCAN,2,{0xc5,0xfe,0x6f},3,0, 5,SI,CX,0},        /* vmovdqu load */
    {SCAN,2,{0xc5,0xfe,0x7f},3,0, 7,DI,CX,0},        /* vmovdqu store */
    {DOT,1,{0xc5,0xf8,0x10},3,0, 0,SI,NO_REG,0},     /* vmovups */
    {DOT,1,{0xc5,0xf8,0x59},3,0, 0,DI,NO_REG,0},     /* vmulps */
    {SORT,1,{0x62,0xf2,0xfd,0x48,0x59},5,0, 0,BP,NO_REG,2},
    {SORT,1,{0x62,0xf1,0xfe,0x48,0x6f},5,0, 1,DI,NO_REG,0},
    {SORT,1,{0x62,0xf1,0xfe,0x48,0x6f},5,0, 2,SI,NO_REG,-1},
    {SHA,1,{0xf3,0x0f,0x6f},3,0, 3,AX,NO_REG,0},     /* state loads */
    {SHA,1,{0xf3,0x0f,0x6f},3,0, 2,AX,NO_REG,16},
    {SHA,1,{0xf3,0x0f,0x7f},3,0, 1,AX,NO_REG,0},     /* state stores */
    {SHA,1,{0xf3,0x0f,0x7f},3,0, 2,AX,NO_REG,16},
    {SHA,16,{0x0f,0x38,0xcb},3,0, 2,NO_REG,1,0},     /* sha256rnds2 */
    {SHA,16,{0x0f,0x38,0xcb},3,0, 1,NO_REG,2,0}
};
enum Result { INVALID, SAFE, DEPENDENT };
static unsigned mismatched, pairs, dependent_pairs;
static unsigned witnesses, altered, truncated, dependent, guards;
static unsigned bit(int r) { return r < 0 ? 0 : 1u << r; }

static enum Result inspect(const Form *f, const uint8_t *p, unsigned left,
                           unsigned labels, unsigned *length) {
    if (left < f->len || memcmp(p, f->prefix, f->len)) return INVALID;
    Cursor c = {p, left < 15 ? left : 15, f->len, f->rex};
    int reg;
    Arg a = modrm(&c, &reg);
    /* The dot unroll uses a disp8 even for the first lane at +0. */
    unsigned disp = f->displacement != 0 || f->program == DOT;
    unsigned sib = f->base != NO_REG && f->index != NO_REG;
    if (c.n > c.left || c.n != f->len+1+disp+sib || reg != f->reg) return INVALID;
    *length = c.n;
    if (f->base == NO_REG) return a.r == f->index ? SAFE : INVALID;
    if (a.r != MEMORY) return INVALID;
    if (labels & (bit(a.base) | bit(a.index))) return DEPENDENT;
    if (a.base != f->base || a.index != f->index || a.val != (uint64_t)f->displacement)
        return INVALID;
    if (a.index != NO_REG && a.scale != 1) return INVALID;
    return SAFE;
}

static int controls(const Form *f, const uint8_t *p, unsigned n) {
    uint8_t edit[15];
    unsigned size;
    if (n < 2 || n > sizeof edit) return 0;
    memcpy(edit, p, n);
    for (unsigned i = 0; i < n; ++i) {
        if (inspect(f,p,i,0,&size) != INVALID) return 0;
        ++truncated;
        for (unsigned b = 1; b < 256; b <<= 1) {
            edit[i] ^= b;
            if (inspect(f,edit,n,0,&size) == SAFE) return 0;
            edit[i] ^= b;
            ++altered;
        }
    }
    /* Label one general register at a time. A vector register with the
       same number is not an address dependency. No CPU features required. */
    for (int r = 0; r < 16; ++r) {
        int used = f->base != NO_REG && (r == f->base || r == f->index);
        if (inspect(f,p,n,bit(r),&size) != (used ? DEPENDENT : SAFE)) return 0;
        dependent += used;
    }
    /* The prefix alone does not identify the instruction witness. Try
       every other contract with that exact prefix, including both
       register orders and neighboring lane displacements. */
    for (size_t i = 0; i < sizeof forms / sizeof *forms; ++i) {
        const Form *other = forms+i;
        if (f == other || f->len != other->len || memcmp(f->prefix,other->prefix,f->len))
            continue;
        if (inspect(other,p,n,0,&size) != INVALID) return 0;
        ++mismatched;
    }
    /* Independently combine two labels. The dependency must survive
       when just one address register is marked alongside an unrelated
       register, and two unrelated labels must not create a dependency. */
    for (int i = 0; i < 16; ++i) for (int j = i+1; j < 16; ++j) {
        int address = f->base != NO_REG &&
            (i == f->base || j == f->base || i == f->index || j == f->index);
        enum Result expected = address ? DEPENDENT : SAFE;
        if (inspect(f,p,n,bit(i) | bit(j),&size) != expected) return 0;
        ++pairs;
        dependent_pairs += address;
    }
    edit[0] = edit[1] = 0;
    if (inspect(f,edit,n,0,&size) != INVALID) return 0;
    ++witnesses;
    return 1;
}

/* Replay just the feature test and branch with two synthetic RET exits.
   This exercises the C policy engine on real emitted bytes without taking
   either optional path. Only the label on the selector should matter. */
static int feature_guard(const uint8_t *p, size_t n, unsigned mask) {
    static Image branch;
    static uint8_t code[4096];
    if (n < 14 || le(p,3) != 0xc6f741 || le(p+3,4) != mask || le(p+7,2) != 0x840f)
        return 0;
    uint64_t target = 13 + le(p+9,4);
    if (target <= 13 || target >= n || target >= sizeof code) return 0;
    memcpy(code,p,13);
    code[13] = code[target] = 0xc3;
    branch.data = code;
    branch.length = target+1;
    branch.count = 1;
    branch.rx[0].size = branch.length;
    Proof public = verify(&branch,&(Policy){.secret=bit(R13)});
    Proof secret = verify(&branch,&(Policy){.secret=bit(R14)});
    ++guards;
    return certified(public) && public.paths == 2 && secret.error == VALID &&
           secret.leak == SECRET_BRANCH && secret.leak_pc == 7;
}

/* replay.blade reads a header and the original ELF for each program. The
   invalid two-byte prefix exists only in a private, non-executable copy. */
typedef struct { uint64_t size, count, sites[36]; } Record;
_Static_assert(sizeof(Record) == 304, "replay layout");
static Image image;
static uint8_t bytes[MAX_FILE+1];
static int check(enum Program program, const char *path, FILE *tape) {
    FILE *fp = fopen(path,"rb");
    if (!fp) return 0;
    size_t n = fread(bytes,1,sizeof bytes,fp);
    int complete = feof(fp) && !ferror(fp);
    if (fclose(fp) || !complete || n < FIRST_FRAME+STUB+FOOTER+ROW || !parse(&image,bytes,n)) return 0;
    if (image.count != 1 || image.rx[0].off || image.rx[0].size != n ||
        memcmp(bytes+n-8,"BLADETV1",8)) return 0;
    uint64_t rows = le(bytes+n-FOOTER,8);
    if (!rows || rows > 4096 || rows > (n-FIRST_FRAME-STUB-FOOTER)/ROW) return 0;
    size_t table = n-FOOTER-ROW*rows, stub = table-STUB;
    if (le(bytes+table,4) != FIRST_FRAME) return 0;
    if (program == SORT || program == SHA) {
        size_t end = rows > 1 ? le(bytes+table+ROW,4) : stub;
        size_t guard = FIRST_FRAME+PROLOGUE;
        unsigned mask = program == SORT ? 1u << 16 : 1u << 29;
        if (end <= guard || end > stub || !feature_guard(bytes+guard,end-guard,mask)) return 0;
    }
    Record record = {.size=n};
    for (size_t j = 0; j < sizeof forms / sizeof forms[0]; ++j) {
        const Form *f = &forms[j];
        if (f->program != program) continue;
        unsigned hits = 0;
        for (size_t i = 0; i < rows; ++i) {
            const uint8_t *row = bytes+table+ROW*i;
            size_t first = le(row,4), end = i+1 < rows ? le(row+ROW,4) : stub;
            if (end <= first || end > stub) return 0;
            if (le(row+4,2) != (program == SHA ? CT_POLICY : 0)) continue;
            for (size_t pc = first; pc < end; ++pc) {
                unsigned size;
                if (inspect(f,bytes+pc,end-pc,0,&size) != SAFE) continue;
                if (!controls(f,bytes+pc,size)) return 0;
                if (record.count >= sizeof record.sites / sizeof record.sites[0]) return 0;
                record.sites[record.count++] = pc;
                ++hits;
            }
        }
        if (hits != f->count) {
            fprintf(stderr,"form %zu: got %u, expected %u\n",j,hits,f->count);
            return 0;
        }
    }
    return !tape || (fwrite(&record,sizeof record,1,tape) == 1 && fwrite(bytes,n,1,tape) == 1);
}

int main(int argc, char **argv) {
    if (argc != PROGRAMS+1 && argc != PROGRAMS+2) return 1;
    FILE *tape = NULL;
    if (argc == PROGRAMS+2 && !(tape = fopen(argv[PROGRAMS+1],"wb"))) return 1;
    for (int i = 0; i < PROGRAMS; ++i)
        if (!check(i,argv[i+1],tape)) {
            fprintf(stderr,"invalid tuned fixture: %s\n",argv[i+1]);
            return 1;
        }
    if (tape && fclose(tape)) return 1;
    if (mismatched != 38 || pairs != 5400 || dependent_pairs != 251) return 1;
    printf("tuned_mismatches=%u labelled_pairs=%u dependent_pairs=%u\n",
           mismatched,pairs,dependent_pairs);
    printf("tuned_witnesses=%u instruction_bit_flips=%u truncated=%u labelled_addresses=%u feature_branches=%u\n",
           witnesses,altered,truncated,dependent,guards);
    return 0;
}
