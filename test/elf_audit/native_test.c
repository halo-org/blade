/* Test the structural auditor on fresh images, never executing edited bytes.
   Edits preserve the parsed RX segment except for explicit length tests,
   which resize and reparse the single segment. The CLI replays saved cases. */
#include "native.h"
#include "decode.h"
#include <stdio.h>
#include <stdlib.h>

static Image image;
static uint8_t file[MAX_FILE+1];
static unsigned rejected;
static const char *directory;
static void check(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr,"native check failed: %s%c",what,10);
        exit(1);
    }
}
static void save_image(const char *name, size_t length) {
    if (directory) {
        char path[1024];
        int size = snprintf(path,sizeof path,"%s/%s",directory,name);
        check(size > 0 && (size_t)size < sizeof path,name);
        FILE *f = fopen(path,"wbx");
        check(f && fwrite(file,1,length,f) == length && !fclose(f),name);
    }
}
static void record_rejection(const char *name, size_t length) {
    ++rejected;
    save_image(name,length);
}
static void control(const char *name) {
    Native out;
    check(audit_native(&image,&out) == !name,name ? name : "valid native control");
    if (name) record_rejection(name,image.length);
}

/* Every proper prefix of the tiered compiler products is incomplete:
   the single load includes the frame table and footer. Replay cuts at
   header, row and footer boundaries through both command-line verifiers
   as well. The older small samples replay every cut after the header. */
static unsigned tier_prefixes, package_prefixes;
static unsigned short_reads(const char *path, size_t length, size_t table) {
    const char *base = strrchr(path,'/');
    base = base ? base+1 : path;
    int package = !strncmp(base,"pkg-",4);
    int tier = package || !strncmp(base,"tier-",5);
    if (!tier && strcmp(base,"specialize.elf") && strcmp(base,"meter.elf") && strcmp(base,"loops.elf"))
        return 0;
    check(length > 120 && image.count == 1 && image.rx[0].size == length,base);
    unsigned before = rejected;
    for (size_t n = tier ? 0 : 120; n < length; ++n) {
        check(!parse(&image,file,n),base);
        if (tier) {
            if (package) ++package_prefixes;
            else ++tier_prefixes;
            int header = n <= 1 || n == 63 || n == 64 || n == 119 || n == 120;
            int frame = n >= table && ((n-table)%16 == 0 || (n-table)%16 == 15);
            if (!header && !frame && n < length-16) continue;
        }
        char name[64];
        int size = snprintf(name,sizeof name,"incomplete-%s-%zu",base,n);
        check(size > 0 && (size_t)size < sizeof name,base);
        record_rejection(name,n);
    }
    check(parse(&image,file,length),base);
    return rejected-before;
}

static void change(const char *name, size_t at, const uint8_t *bytes, unsigned n) {
    uint8_t original[16];
    check(at >= 120 && at < image.length && n <= sizeof original && n <= image.length-at,name);
    memcpy(original,file+at,n);
    memcpy(file+at,bytes,n);
    control(name);
    memcpy(file+at,original,n);
}
static void replace(const char *name, size_t at, unsigned n, uint64_t v) {
    uint8_t bytes[8];
    check(n <= sizeof bytes,name);
    for (unsigned i = 0; i < n; ++i) bytes[i] = v >> (8*i);
    change(name,at,bytes,n);
}
static size_t locate(uint64_t pattern, unsigned width, size_t table) {
    for (size_t i = le(file+table,4); i+width <= table-28; ++i)
        if (le(file+i,width) == pattern) return i;
    check(0,"missing compiler instruction witness");
    return 0;
}

/* Change one field in a reachable instruction in a verified source image.
   Match bytes rather than compiler-dependent offsets and require each
   witness to be present. No malformed image is ever executed. */
static unsigned exercised;
static void damage(size_t table, const char *name, unsigned byte, unsigned value,
                   const uint8_t *witness, size_t n) {
    check(n <= 8 && byte < n && value != witness[byte],name);
    replace(name,locate(le(witness,n),n,table)+byte,1,value);
}
/* Check the actual control transfer, not just the presence of the
   comparison. Each malformed target is one byte into the trap stub. */
static void trap_target(size_t field, const char *name) {
    uint64_t disp = le(file+field,4);
    check(disp == (uint32_t)(141-(field+4)),name);
    replace(name,field,4,disp+1);
}
static void index_guard(size_t table, const char *name, const uint8_t *cmp, unsigned n) {
    size_t branch = locate(le(cmp,n),n,table)+n;
    check(le(file+branch,2) == 0x830f,name);
    trap_target(branch+2,name);
}
static void trap_edge(size_t table, const char *name, const uint8_t *prefix, unsigned n) {
    trap_target(locate(le(prefix,n),n,table)+n,name);
}
/* Resolve the forward exit inside its own frame. Reaching the next
   function is invalid even though its first instruction is well formed. */
static void home_exit(size_t table, unsigned row, const char *name,
                      const uint8_t *prefix, unsigned n) {
    check(le(file+image.length-16,8) > row+1,name);
    size_t first = le(file+table+16*row,4), end = le(file+table+16*(row+1),4);
    unsigned width = prefix[n-1] & 0x80 ? 4 : 1;
    for (size_t pc = first; pc+n+width <= end; ++pc) {
        if (memcmp(file+pc,prefix,n)) continue;
        size_t field = pc+n, limit = end-(field+width);
        uint64_t span = le(file+field,width);
        check(span && span+2 <= limit && (width == 4 || limit <= 127),name);
        const uint8_t *target = file+field+width+span;
        check(row == 3 ? le(target,2) == 0xc031 : target[0] == 0x48,name);
        replace(name,field,width,limit);
        return;
    }
    check(0,name);
}
static void rotated(size_t table, const char *name, const uint8_t *cmp, unsigned n) {
    size_t next = locate(le(cmp,n),n,table)+n+2;
    unsigned disp = file[next-1];
    check(file[next-2] == 0x72 && disp >= 128 && next+disp >= 256,name);
    const uint8_t *body = file+(next+disp-256);
    /* The first move reads the accumulator from r8 or [rbp-8]. */
    check(cmp[0] == 0x49 ? le(body,3) == 0xc0894c : le(body,4) == 0xf8458b48,name);
    replace(name,next-1,1,disp+1);
}
#define EDGE(fn,name,...) \
    fn(table,name,(const uint8_t[]){__VA_ARGS__},sizeof (uint8_t[]){__VA_ARGS__})
#define HOME(row,name,...) \
    home_exit(table,row,name,(const uint8_t[]){__VA_ARGS__},sizeof (uint8_t[]){__VA_ARGS__})
#define DAMAGE(name,byte,value,...) \
    damage(table,name,byte,value,(const uint8_t[]){__VA_ARGS__},sizeof (uint8_t[]){__VA_ARGS__})
/* The nested calls in register_homes pop their saved left operand into
   RCX. Check both the pop and each reversed comparison's assertion edge. */
static void saved_left(size_t table, const char *profile) {
    const uint8_t cond[] = {0x86,0x87,0x8d,0x8c};
    char name[64];
    for (unsigned i = 0; i < sizeof cond; ++i) {
        uint8_t witness[] = {0x59,0x48,0x39,0xc8,0x0f,cond[i]};
        size_t pos = locate(le(witness,sizeof witness),sizeof witness,table);
        snprintf(name,sizeof name,"%s-compare-pop-%u",profile,i);
        replace(name,pos,1,0x5c);
        snprintf(name,sizeof name,"%s-compare-edge-%u",profile,i);
        trap_target(pos+sizeof witness,name);
    }
    const uint8_t ops[] = {0x01,0x21,0x09,0x31};
    for (unsigned i = 0; i < sizeof ops; ++i) {
        snprintf(name,sizeof name,"%s-saved-op-%u",profile,i);
        DAMAGE(name,0,0x5c,0x59,0x48,ops[i],0xc8);
    }
    snprintf(name,sizeof name,"%s-saved-product",profile);
    DAMAGE(name,0,0x5c,0x59,0x48,0x0f,0xaf,0xc1);
    snprintf(name,sizeof name,"%s-clear-counter",profile);
    DAMAGE(name,2,0x65,0x48,0x8d,0x7d,0xf8,0x31,0xc0,0x48,0xab);
}

/* A matching footer and RET adjustment still have to describe whole
   slots. Use the single-exit, two-argument narrow function in wide mode. */
static void partial_slots(size_t table) {
    check(le(file+image.length-16,8) > 8,"narrow cleanup frame");
    size_t row = table + 7*16, end = le(file+row+16,4);
    check(le(file+row+6,2)==16 && end>=4 && end<table &&
          le(file+end-4,4)==0x0010c2c9,"narrow two-word cleanup");
    for (unsigned n = 1; n < 8; ++n) {
        char name[64];
        snprintf(name,sizeof name,"partial-slot-%u",n);
        file[row+6] = 16+n;
        replace(name,end-2,2,16+n);
    }
    file[row+6] = 16;
    control(NULL);
}
/* Reuse the snapshot row's allocation and return convention. Temporary
   slots sit below this frame and cannot pay for its locals or arguments.
   The short ADD has a signed immediate, so sixteen words need imm32. */
static void slot_pops(size_t table, int wide) {
    unsigned before = rejected;
    size_t row = table+2*16;
    check(le(file+image.length-16,8) > 3,"snapshot row");
    size_t start = le(file+row,4), end = le(file+row+16,4);
    unsigned locals = wide ? 24 : 8, drop = wide ? 8 : 0;
    uint8_t saved[28];
    size_t body = start+(wide ? 8 : 11);
    check(body+sizeof saved <= end && end < table && le(file+row+6,2)==drop &&
          file[start+5]==(wide ? 0x83 : 0x81) &&
          le(file+start+7,wide ? 1 : 4)==locals,"snapshot frame");
    memcpy(saved,file+body,sizeof saved);
    unsigned depths[] = {1,2,7,15,16,17};
    for (unsigned i = 0; i < sizeof depths/sizeof *depths; ++i)
    for (unsigned size = 1; size <= 4; size *= 4) {
        unsigned words = depths[i], bytes = 8*words;
        if (size == 1 && bytes > 127) continue;
        memset(file+body,0x50,words);
        size_t op = body+words, ret = op+3+size;
        file[op] = 0x48; file[op+1] = size == 1 ? 0x83 : 0x81; file[op+2] = 0xc4;
        file[ret] = 0xc9; file[ret+1] = wide ? 0xc2 : 0xc3;
        if (wide) { file[ret+2] = drop; file[ret+3] = 0; }
        replace(NULL,op+3,size,bytes);
        unsigned wrong[] = {bytes-8,bytes-1,bytes+1,bytes+8};
        for (unsigned j = 0; j < sizeof wrong/sizeof *wrong; ++j) {
            char name[64];
            snprintf(name,sizeof name,"slots-%d-%u-%u-%u",wide,words,size,wrong[j]);
            replace(name,op+3,size,wrong[j]);
        }
    }
    memcpy(file+body,saved,sizeof saved);
    check(rejected-before == 40,"slot cleanup coverage");
    control(NULL);
}

static uint64_t frame_minimum(size_t table, size_t start, const char *sample) {
    check(start+11 <= table && file[start] == 0x55,sample);
    unsigned opcode = file[start+5];
    check(opcode == 0x81 || opcode == 0x83,sample);
    return 16+le(file+start+7,opcode == 0x81 ? 4 : 1);
}

/* The same source has a register and a stack calling convention. Check
   the metadata for every frame, including the unused wide helper. The
   saved frame pointer and return address alone cost two words in
   addition to the local allocation, before any calls or spills. */
static void frame_rows(size_t table, const char *profile) {
    unsigned count = le(file+image.length-16,8), before = rejected;
    check(count >= (le(file+table,4) == 198 ? 18u : 17u),"missing register homes frames");
    for (unsigned i = 0; i < count; ++i) {
        size_t row = table+16*i, start = le(file+row,4);
        unsigned drop = le(file+row+6,2);
        check(!(drop & 7),profile);
        uint64_t minimum = frame_minimum(table,start,profile);
        check(minimum <= le(file+row+8,8),profile);
        char name[64];
        snprintf(name,sizeof name,"%s-frame-start-%u",profile,i);
        replace(name,row,4,start+1);
        snprintf(name,sizeof name,"%s-frame-drop-%u",profile,i);
        replace(name,row+6,2,drop+1);
        snprintf(name,sizeof name,"%s-frame-minimum-%u",profile,i);
        replace(name,row+8,8,minimum-1);
    }
    check(rejected-before == 3*count,"frame metadata coverage");
    control(NULL);
}

/* Transpose adjacent stack declarations without changing the code,
   the frame boundaries or even the multiset of stack ceilings. Only
   select pairs where one prologue alone disproves its new ceiling.
   Raising the smaller bound in isolation must still be admissible. */
static void transposed_bounds(size_t table, const char *sample, unsigned minimum) {
    unsigned count = le(file+image.length-16,8), before = rejected;
    uint64_t previous = 0;
    for (unsigned i = 0; i < count; ++i) {
        size_t row = table+16*i, start = le(file+row,4);
        uint64_t frame = frame_minimum(table,start,sample);
        uint64_t bound = le(file+row+8,8);
        check(frame <= bound, sample);
        if (i && (previous > bound || frame > le(file+row-8,8))) {
            size_t high = previous > bound ? row-8 : row+8;
            size_t low = previous > bound ? row+8 : row-8;
            uint8_t saved[8];
            memcpy(saved,file+low,8);
            memcpy(file+low,file+high,8);
            control(NULL);
            char name[64];
            snprintf(name,sizeof name,"%s-transpose-%u",sample,i);
            change(name,high,saved,8);
            memcpy(file+low,saved,8);
        }
        previous = frame;
    }
    check(rejected-before >= minimum,"adjacent stack contracts");
    control(NULL);
}

/* Moving the spare bytes and one required byte to the next frame
   preserves the total stack budget. The extra space is harmless on its
   own. It cannot pay for the preceding frame's prologue. Also exchange
   distinct, aligned cleanup sizes while preserving both frame starts. */
static void paired_contracts(size_t table, const char *sample, unsigned minimum) {
    unsigned count = le(file+image.length-16,8), before = rejected, swapped = 0;
    for (unsigned i = 1; i < count; ++i) {
        size_t row = table+16*(i-1), start = le(file+row,4);
        uint64_t base = frame_minimum(table,start,sample);
        uint64_t left = le(file+row+8,8), right = le(file+row+24,8);
        check(base <= left && left <= UINT64_MAX-right,sample);
        uint64_t raised = right+(left-base)+1;
        uint8_t saved[8];
        memcpy(saved,file+row+24,8);
        for (unsigned k = 0; k < 8; ++k) file[row+24+k] = raised >> (8*k);
        control(NULL);
        char name[64];
        snprintf(name,sizeof name,"%s-pooled-stack-%u",sample,i);
        replace(name,row+8,8,base-1);
        memcpy(file+row+24,saved,8);

        unsigned a = le(file+row+6,2), b = le(file+row+22,2);
        if (a == b) continue;
        check(!((a|b) & 7),sample);
        memcpy(saved,file+row+6,2);
        memcpy(file+row+6,file+row+22,2);
        snprintf(name,sizeof name,"%s-cleanup-pair-%u",sample,i);
        change(name,row+22,saved,2);
        memcpy(file+row+6,saved,2);
        ++swapped;
    }
    check(swapped >= minimum && rejected-before == count-1+swapped,sample);
    control(NULL);
}

/* Keep the instruction bytes and frame starts fixed. Move the middle
   frame's spare capacity and one required word to its two neighbours.
   First check that both larger ceilings are acceptable without the cut.
   Separately rotate three distinct cleanup declarations in both orders:
   this preserves the entire multiset, not just the number of bytes. */
static void three_frame_contracts(size_t table, const char *sample, unsigned minimum) {
    unsigned count = le(file+image.length-16,8), before = rejected, triples = 0;
    check(count >= 3,sample);
    for (unsigned i = 0; i+2 < count; ++i) {
        size_t first = table+16*i, middle = first+16, last = middle+16;
        uint64_t base = frame_minimum(table,le(file+middle,4),sample);
        uint64_t bound = le(file+middle+8,8);
        uint64_t left = le(file+first+8,8), right = le(file+last+8,8);
        check(base >= 16 && base <= bound,sample);
        uint64_t extra = bound-(base-8), share = extra/2;
        check(left <= UINT64_MAX-share && right <= UINT64_MAX-(extra-share),sample);
        uint8_t saved[48];
        memcpy(saved,file+first,sizeof saved);
        for (unsigned k = 0; k < 8; ++k) {
            file[first+8+k] = (left+share) >> (8*k);
            file[last+8+k] = (right+(extra-share)) >> (8*k);
        }
        control(NULL);
        char name[64];
        snprintf(name,sizeof name,"%s-split-stack-%u",sample,i);
        replace(name,middle+8,8,base-8);
        memcpy(file+first,saved,sizeof saved);

        /* Skip repeated cleanup sizes rather than testing an unchanged
           row or rediscovering a two-frame swap. */
        unsigned j = i+1, k;
        const uint8_t *a = file+first+6;
        while (j < count && !memcmp(a,file+table+16*j+6,2)) ++j;
        if (j == count) continue;
        const uint8_t *b = file+table+16*j+6;
        for (k = j+1; k < count; ++k) {
            const uint8_t *c = file+table+16*k+6;
            if (memcmp(c,a,2) && memcmp(c,b,2)) break;
        }
        if (k == count) continue;
        size_t slots[] = {first+6,table+16*j+6,table+16*k+6};
        uint8_t drop[3][2];
        for (unsigned n = 0; n < 3; ++n) memcpy(drop[n],file+slots[n],2);
        for (unsigned rotation = 1; rotation <= 2; ++rotation) {
            for (unsigned n = 0; n < 3; ++n)
                memcpy(file+slots[n],drop[(n+rotation)%3],2);
            snprintf(name,sizeof name,"%s-rotate-cleanup-%u-%u",sample,i,rotation);
            control(name);
        }
        for (unsigned n = 0; n < 3; ++n) memcpy(file+slots[n],drop[n],2);
        ++triples;
    }
    check(triples >= minimum && rejected-before == count-2+2*triples,sample);
    control(NULL);
}

/* Pick the first four different cleanup sizes starting at each row.
   All six cycles change every selected frame while preserving the set
   of aligned cleanup sizes, frame starts and stack ceilings. The first
   changed row and the cycle identify a unique negative control. */
static void cleanup_cycles(size_t table, const char *sample, unsigned minimum) {
    static const unsigned cycles[][4] = {
        {0,1,2,3}, {0,1,3,2}, {0,2,1,3}, {0,2,3,1}, {0,3,1,2}, {0,3,2,1}
    };
    unsigned count = le(file+image.length-16,8), before = rejected, groups = 0;
    for (unsigned i = 0; i < count; ++i) {
        size_t slots[4];
        uint8_t saved[4][2];
        unsigned n = 0;
        for (unsigned j = i; j < count && n < 4; ++j) {
            size_t at = table+16*j+6;
            unsigned k = 0;
            while (k < n && memcmp(saved[k],file+at,2)) ++k;
            if (k < n) continue;
            check(!(le(file+at,2) & 7),sample);
            slots[n] = at;
            memcpy(saved[n++],file+at,2);
        }
        if (n < 4) break;
        for (unsigned j = 0; j < 6; ++j) {
            const unsigned *cycle = cycles[j];
            for (unsigned k = 0; k < 4; ++k)
                memcpy(file+slots[cycle[k]],saved[cycle[(k+1)%4]],2);
            char name[64];
            snprintf(name,sizeof name,"%s-cleanup-cycle-%u-%u",sample,i,j);
            control(name);
        }
        for (unsigned k = 0; k < 4; ++k) memcpy(file+slots[k],saved[k],2);
        ++groups;
    }
    check(groups >= minimum && rejected-before == 6*groups,sample);
    control(NULL);
}

static void encoded(const char *path, size_t table) {
    const char *file_name = strrchr(path,'/');
    file_name = file_name ? file_name+1 : path;
    if (!strcmp(file_name,"json.elf")) {
        transposed_bounds(table,"json",20);
        paired_contracts(table,"json",30);
        three_frame_contracts(table,"json",40);
        cleanup_cycles(table,"json",40);
    }
    if (!strcmp(file_name,"status.elf")) {
        transposed_bounds(table,"status",60);
        paired_contracts(table,"status",95);
        three_frame_contracts(table,"status",120);
        cleanup_cycles(table,"status",120);
    }
    if (!strcmp(file_name,"ct-crypto-rel-build.elf")) {
        DAMAGE("not-rsp",2,0xd4,0x48,0xf7,0xd0);
        DAMAGE("ror-ebp",1,0xcd,0xd3,0xc8);
        DAMAGE("shr-ebp",1,0xed,0xc1,0xe9,3);
        DAMAGE("bl-stack",1,0x1c,0x88,0x18,0x4c);
        DAMAGE("r13b-stack",2,0x2c,0x44,0x88,0x28);
        DAMAGE("r10b-rip",2,0x15,0x44,0x88,0x10);
        DAMAGE("r11b-frame",2,0x5d,0x44,0x88,0x18);
    } else if (!strcmp(file_name,"bench-sha256.elf")) {
        DAMAGE("not-ebp",1,0xd5,0xf7,0xd0,0x41,0x5b);
        DAMAGE("sha-mask",6,0x10,0x41,0xf7,0xc6,0,0,0,0x20);
        DAMAGE("sha-return",3,0xc2,0x31,0xc0,0xc9,0xc3,0x53);
        DAMAGE("probe-pop",3,0x5c,0x41,0x09,0xde,0x5b);
    } else if (!strcmp(file_name,"bench-btree_ops.elf")) {
        DAMAGE("store-index-rex",0,0x47,0x45,0x89,0x43,4);
        DAMAGE("store-r14-index",0,0x47,0x45,0x89,0x70,8);
        DAMAGE("store-immediate-rex",0,0x43,0x41,0xc7,1);
        DAMAGE("store-immediate-group",2,8,0x41,0xc7,0);
        DAMAGE("store-r12-sib",3,0x25,0x41,0xc7,0x44,0x24);
        DAMAGE("store-r13-group",2,0x4d,0x41,0xc7,0x45,0);
        DAMAGE("prefix-sign",4,2,0x66,0x0f,0x72,0xd1,1);
        DAMAGE("prefix-overlap",4,0x31,0xf3,0x0f,0x6f,0x56,0x30);
        DAMAGE("prefix-shift",2,12,0xc1,0xe2,11);
        DAMAGE("prefix-bounds",2,16,0x83,0xf8,15,0x0f,0x87);
    } else if (!strcmp(file_name,"bench-sexpr_parse.elf")) {
        DAMAGE("shl-rsp",2,0xe4,0x48,0xc1,0xe1);
        DAMAGE("cmp-bpl",2,0xe5,0x40,0x80,0xff);
        DAMAGE("store-esp",2,0x20,0x41,0x89,0x18);
        DAMAGE("store-ebp",2,0x68,0x41,0x89,0x58,4);
        DAMAGE("store-imm-group",2,0x50,0x41,0xc7,0x40,12);
    } else if (!strcmp(file_name,"bench-sat_tiny.elf")) {
        DAMAGE("sar-rbp",2,0xfd,0x48,0xd1,0xf9);
        DAMAGE("and-high-byte",1,0xd4,0x20,0xd0);
        DAMAGE("movsxd-rsp",2,0x64,0x49,0x63,0x44,0x8e);
    } else if (!strcmp(file_name,"bench-mini_compile.elf")) {
        DAMAGE("shl-esp",1,0xe4,0xc1,0xe6,8);
        DAMAGE("movzx-esp",2,0x24,0x0f,0xb7,0x3c,8);
        DAMAGE("or-high-byte",1,0xc4,8,0xc2);
        DAMAGE("imul-mismatch",2,0xd3,0x4d,0x6b,0xd2);
        DAMAGE("store-rip",1,0x15,0x89,0x11,0xe9);
    } else if (!strcmp(file_name,"bench-quicksort.elf")) {
        DAMAGE("partition-mask",5,2,0x41,0xf7,0xc6,0,0,1,0);
        DAMAGE("partition-tail",3,0x48,0x62,0xf3,0xe5,0x4b);
        DAMAGE("partition-exit",3,0x90,0xc5,0xf8,0x77,0xc9,0xc3);
        DAMAGE("probe-mask",3,0x10,0x81,0xe3,0,0,1,0);
    } else if (!strcmp(file_name,"bench-byte_scan.elf")) {
        DAMAGE("avx-restore",5,0x5d,0x53,0x31,0xc0,0x0f,0xa2,0x5b);
        DAMAGE("avx-xcr0",4,2,0x0f,0x01,0xd0,0x24,6,0x3c,6);
        DAMAGE("shuffle-count",3,1,0x48,0x81,0xfa,0,0,0,4);
        DAMAGE("shuffle-skip",1,79,0xe9,80,0,0,0);
        DAMAGE("shuffle-load",5,0xa8,0xc4,0xe2,0x7d,0x5a,5,0xa7);
        DAMAGE("shuffle-stride",2,16,0x83,0xc1,32,0x81,0xf9);
        DAMAGE("shuffle-loop",0,0x73,0x72,0xbb,0xc5,0xf8,0x77);
        size_t exit = locate(0xe977f8c5,4,table);
        replace("shuffle-reenter",exit+4,4,-9);
        replace("shuffle-scalar-middle",exit+4,4,1);
    } else if (!strcmp(file_name,"bench-simd_dot.elf")) {
        DAMAGE("dot-home",3,0xff,0x48,0x8d,0x45,0x80,0xc5,0x78,0x10,0x30);
        DAMAGE("dot-writeback",3,0x88,0x48,0x8d,0x45,0x80,0xc5,0x78,0x11,0x30);
        DAMAGE("dot-stride",3,0x90,0x48,0x83,0xee,0x80);
        DAMAGE("dot-branch",4,0x84,0x48,0x39,0xd6,0x72,0x83);
        DAMAGE("dot-exit",2,0x76,0xc5,0xf8,0x77,0xe9);
        DAMAGE("convert-modrm",4,0xc4,0xf3,0x48,0x0f,0x2a,0xc0);
        DAMAGE("movd-esp",3,0xc4,0x66,0x0f,0x7e,0xc0);
        DAMAGE("movd-source",3,0xc4,0x66,0x0f,0x6e,0xc0);
        DAMAGE("movd-memory",3,0x0c,0x66,0x0f,0x6e,0xc9);
        DAMAGE("divss-memory",3,1,0xf3,0x0f,0x5e,0xc1);
        DAMAGE("addss-memory",3,1,0xf3,0x0f,0x58,0xc1);
        DAMAGE("movups-ax",2,4,0x0f,0x10,0);
        DAMAGE("movups-ax-disp",3,17,0x0f,0x10,0x48,16);
        DAMAGE("movups-cx",2,0x15,0x0f,0x10,0x11);
        DAMAGE("movups-cx-disp",3,17,0x0f,0x10,0x59,16);
        DAMAGE("movups-stack",2,4,0x0f,0x11,0);
        DAMAGE("movups-frame",2,0x4d,0x0f,0x11,0x48,16);
        DAMAGE("mulps-xmm0",2,0xc4,0x0f,0x59,0xc2);
        DAMAGE("mulps-xmm1",2,0xcd,0x0f,0x59,0xcb);
        DAMAGE("addps-xmm0",2,0xc4,0x0f,0x58,0xc2);
        DAMAGE("addps-xmm1",2,0xcd,0x0f,0x58,0xcb);
    } else if (!strcmp(file_name,"indices.elf")) {
        EDGE(index_guard,"index-slice",0x48,0x3b,0x48,8);
        EDGE(index_guard,"index-127",0x48,0x83,0xf9,127);
        EDGE(index_guard,"index-128",0x48,0x81,0xf9,128,0,0,0);
    } else if (!strcmp(file_name,"loops.elf")) {
        EDGE(rotated,"register-127",0x49,0x83,0xf9,127);
        EDGE(rotated,"register-128",0x49,0x81,0xf9,128,0,0,0);
        EDGE(rotated,"register-max",0x49,0x81,0xf9,255,255,255,127);
        DAMAGE("quotient32",2,0xec,0x48,0xc1,0xe8,2);
        DAMAGE("quotient64",2,0xec,0x48,0xc1,0xe8,63);
        DAMAGE("remainder8",2,0xe4,0x48,0x83,0xe0,127);
        DAMAGE("remainder32",2,0xe4,0x48,0x81,0xe0,255,255,255,127);
        /* A mask wider than signed imm32 and a signed quotient still
           require division. Check the fallback paths separately. */
        DAMAGE("unsigned-wide",2,0xc9,0x48,0xf7,0xf1);
        DAMAGE("signed-default",2,0xc9,0x48,0xf7,0xf9);
    } else if (!strcmp(file_name,"loops-wide.elf")) {
        EDGE(rotated,"stack-127",0x48,0x83,0x7d,0xf0,127);
        EDGE(rotated,"stack-128",0x48,0x81,0x7d,0xe8,128,0,0,0);
        EDGE(rotated,"stack-max",0x48,0x81,0x7d,0xe0,255,255,255,127);
    } else if (!strcmp(file_name,"homes.elf")) {
        /* The immutable limit lives in a register. Rebinding the input in
           the second loop requires a distinct snapshot in the frame. */
        frame_rows(table,"compact");
        saved_left(table,"compact");
        slot_pops(table,0);
        DAMAGE("narrow-index+1",2,0x61,0x41,0x8d,0x49,0x01);
        DAMAGE("wide-index-127",2,0x61,0x49,0x8d,0x49,0x81);
        DAMAGE("wide-index+127",2,0x61,0x49,0x8d,0x49,0x7f);
        DAMAGE("index+128",1,0xc4,0x81,0xc0,0x80,0,0,0,0x48,0x89);
        HOME(1,"indexed-exit",0x4d,0x39,0xec,0x0f,0x83);
        HOME(2,"snapshot-exit",0x4c,0x3b,0x6d,0xf8,0x0f,0x83);
        HOME(3,"limit-exit",0x4c,0x3b,0x45,0x10,0x0f,0x82);
        DAMAGE("forward-add",2,0xc4,0x48,0x83,0xc0,4,0x49,0x89,0xc5);
        DAMAGE("forward-sub",2,0xe4,0x4c,0x29,0xe0,0x48,0x89,0xc3);
        DAMAGE("dispatch-arg",3,0x58,0x48,0x89,0xc3,0x50,0xe8);
        DAMAGE("signed-field",2,0x20,0x48,0x63,0x00,0x4c,0x39,0xc0);
    } else if (!strcmp(file_name,"homes-wide.elf")) {
        frame_rows(table,"wide");
        saved_left(table,"wide");
        partial_slots(table);
        slot_pops(table,1);
        DAMAGE("clear-array",2,0xa5,0x48,0x8d,0xbd,0xf8,0xfe,0xff,0xff,0x31);
        HOME(1,"wide-indexed",0x48,0x3b,0x45,0xe8,0x73);
        HOME(2,"wide-snapshot",0x48,0x3b,0x45,0xe8,0x73);
        HOME(3,"wide-limits",0x48,0x3b,0x45,0x10,0x72);
        DAMAGE("wide-argument",2,0xc4,0x48,0x89,0x45,0x10,0x48,0x8b);
        DAMAGE("wide-forward",6,0xc4,0x48,0x89,0x45,0xf8,0x48,0x83,0xc0,2);
        DAMAGE("wide-return",2,72,0xc9,0xc2,80,0);
    } else if (!strcmp(file_name,"guards.elf")) {
        EDGE(trap_edge,"word-short",0x48,0x83,0xea,8,0x0f,0x82);
        EDGE(trap_edge,"word-end",0x48,0x39,0xd1,0x0f,0x87);
        EDGE(trap_edge,"row-limit",0x48,0x83,0xf9,3,0x0f,0x83);
        DAMAGE("row-scale",2,0xe1,0x48,0x6b,0xc9,12,0x48,0x01,0xc8);
        DAMAGE("data-sib-dst",1,0x24,0x8b,0x04,0x88,0xc9,0xc2,16);
    } else if (!strcmp(file_name,"routes.elf")) {
        EDGE(trap_edge,"window-start",0x48,0x29,0xce,0x0f,0x82);
        EDGE(trap_edge,"window-length",0x48,0x39,0xd6,0x0f,0x82);
        EDGE(trap_edge,"payload-ok",0x48,0x85,0xc0,0x58,0x0f,0x85);
        EDGE(trap_edge,"payload-err",0x48,0x83,0xf8,1,0x58,0x0f,0x85);
        DAMAGE("payload-slot",1,0x60,0x8b,0x40,4,0x89,0x45,0xd0);
        DAMAGE("payload-byte",2,0x60,0x0f,0xb6,0x40,4,0x49,0x89,0xc0);
    } else return;
    ++exercised;
}
#undef HOME
#undef DAMAGE
#undef EDGE

/* Change each ELF and program-header bit in isolation. Some fields are
   unconstrained in general static images but fixed by the native ABI.
   Also shorten each directory prefix with a matching load extent: these
   are well-formed ELF files, not short reads of the original segment. */
static unsigned elf_headers, abi_headers, directory_cuts;
static void tier_headers(const char *base, size_t table) {
    size_t n = image.length;
    Native out;
    for (unsigned bit = 0; bit < 120*8; ++bit) {
        file[bit/8] ^= 1u << (bit%8);
        if (!parse(&image,file,n)) ++elf_headers;
        else {
            check(!audit_native(&image,&out),base);
            ++abi_headers;
        }
        file[bit/8] ^= 1u << (bit%8);
    }
    for (size_t end = table; end <= n; ++end) {
        for (unsigned k = 0; k < 8; ++k)
            file[96+k] = file[104+k] = (uint64_t)end >> (8*k);
        check(parse(&image,file,end),base);
        check(audit_native(&image,&out) == (end == n),base);
        directory_cuts += end != n;
    }
}

/* Keep every frame row in place, but give a pair of functions the same
   entry offset. Both starts are genuine instruction boundaries. Neither
   the earlier nor the later row may borrow the other's start. */
static unsigned aliases;
static void alias_starts(const char *base, size_t table, unsigned frames) {
    Native out;
    unsigned before = aliases;
    for (unsigned gap = 1; gap <= 8 && gap < frames; ++gap) {
        for (unsigned i = 0; i+gap < frames; ++i) {
            uint8_t *pair[] = {file+table+16*i,file+table+16*(i+gap)};
            check(le(pair[0],4) < le(pair[1],4),base);
            for (unsigned side = 0; side < 2; ++side) {
                uint8_t saved[4];
                memcpy(saved,pair[side],4);
                memcpy(pair[side],pair[1-side],4);
                check(!audit_native(&image,&out),base);
                if (gap == 1 && i+2 == frames) {
                    char name[96];
                    snprintf(name,sizeof name,"%s-alias-%u",base,side);
                    save_image(name,image.length);
                }
                memcpy(pair[side],saved,4);
                ++aliases;
            }
        }
    }
    unsigned reach = frames > 8 ? 8 : frames-1;
    check(aliases-before == reach*(2*frames-reach-1),base);
    rejected += aliases-before;
    control(NULL);
}

/* A frame header is one start, two 16-bit ABI fields and a budget.
   Check reserved policy bits, the alignment and range of each cleanup,
   and displaced whole records. Preserve every byte outside the table.
   Sample reordered frames through both CLI verifiers and check the full
   matrix independently in all three builds of this test. */
static unsigned directory_rejected, reordered;
static void directory_controls(const char *base, size_t table, unsigned frames) {
    Native out;
    unsigned before = directory_rejected;
    for (unsigned i = 0; i < frames; ++i) {
        uint8_t *row = file+table+16*i;
        for (unsigned bit = 0; bit < 32; ++bit) {
            /* Bits 4..15 of policy and 0..2,14..15 of cleanup are zero
               for both the narrow and the wide ABI. */
            if (bit < 4 || (bit >= 19 && bit < 30)) continue;
            uint8_t *field = row+4+bit/8;
            uint8_t mask = 1u << (bit%8);
            check(!(*field & mask),base);
            *field |= mask;
            check(!audit_native(&image,&out),base);
            *field ^= mask;
            ++directory_rejected;
        }
        for (unsigned gap = 1; gap <= 3 && i+gap < frames; ++gap) {
            uint8_t *next = row+16*gap, saved[16];
            memcpy(saved,row,16);
            memcpy(row,next,16);
            memcpy(next,saved,16);
            check(!audit_native(&image,&out),base);
            ++directory_rejected;
            ++reordered;
            if (i == 1 && gap == 1) {
                char name[96];
                snprintf(name,sizeof name,"%s-reordered",base);
                save_image(name,image.length);
            }
            memcpy(next,row,16);
            memcpy(row,saved,16);
        }
    }
    check(directory_rejected-before == 17*frames + (frames-1) +
          (frames > 2 ? frames-2 : 0) + (frames > 3 ? frames-3 : 0),base);
    rejected += directory_rejected-before;
    control(NULL);
}

/* Measure the smallest admissible budget of each row, including nested
   calls. Replay the simultaneous tight table and each one-byte deficit
   with both Blade verifiers. Transfer earlier tiers' budgets by source
   ordinal, never by machine-code offset. The extra wide helper has no
   counterpart in the single-module products. */
static unsigned tier_images, tight_rows, transferred, underfunded;
static unsigned package_images, package_rows, package_transfers;
static void tier_budgets(const char *base, size_t table, const Native *out, int package) {
    enum { TIERS = 6, ROWS = 256 };
    static uint64_t required[TIERS][ROWS], declared[ROWS];
    static unsigned common, entry;
    /* Linux and replay have different closures. Each gets its own set of
       Dev, checked and tuned budgets, without the wide helper variants. */
    directory_controls(base,table,out->frames);
    alias_starts(base,table,out->frames);
    unsigned tier = package ? package_images++ % 3 : tier_images++ % TIERS;
    if (!tier) {
        common = out->frames;
        entry = out->entry;
    }
    check(out->frames == common+(tier >= 3) && out->frames <= ROWS && out->entry == entry,base);
    for (unsigned i = 0; i < out->frames; ++i) {
        size_t row = table+16*i;
        uint64_t low = frame_minimum(table,le(file+row,4),base), high = le(file+row+8,8);
        if (!tier || i == common) declared[i] = high;
        check(declared[i] == high && low <= high,base);
        while (low < high) {
            uint64_t mid = low+(high-low)/2;
            memcpy(file+row+8,&mid,8);
            Native result;
            if (audit_native(&image,&result)) high = mid;
            else low = mid+1;
        }
        required[tier][i] = low;
        memcpy(file+row+8,&low,8);
    }
    check(required[tier][entry] == out->peak,base);
    control(NULL);
    char name[96];
    snprintf(name,sizeof name,"exact-%s",base);
    save_image(name,image.length);
    for (unsigned i = 0; i < out->frames; ++i) {
        snprintf(name,sizeof name,"%s-tight-row-%u",base,i);
        replace(name,table+16*i+8,8,required[tier][i]-1);
        if (package) ++package_rows;
        else ++tight_rows;
    }
    for (unsigned donor = 0; donor < tier; ++donor) {
        int enough = 1;
        for (unsigned i = 0; i < common; ++i) {
            memcpy(file+table+16*i+8,&required[donor][i],8);
            if (required[donor][i] < required[tier][i]) enough = 0;
        }
        snprintf(name,sizeof name,"%s%s-from-%u",enough ? "exact-" : "",base,donor);
        control(enough ? NULL : name);
        if (enough) save_image(name,image.length);
        else if (!package) ++underfunded;
        if (package) ++package_transfers;
        else ++transferred;
    }
    for (unsigned i = 0; i < out->frames; ++i)
        memcpy(file+table+16*i+8,&declared[i],8);
    control(NULL);
}

/* The root's declared budget covers the earlier bootstrap profile too.
   Tighten only the test image to the observed peak, then try one byte
   less. The other rows have a lower bound from the prologue alone. */
static unsigned profiles, measured_rows, shortened_rows;
static void profile_contracts(const char *path, size_t table, const Native *out, int compiler) {
    const char *base = strrchr(path,'/');
    base = base ? base+1 : path;
    if (!strncmp(base,"pkg-",4)) {
        tier_budgets(base,table,out,1);
        return;
    }
    if (!compiler && strncmp(base,"tier-",5) && strncmp(base,"opt-",4) &&
        strncmp(base,"bench-",6)) return;
    if (!strncmp(base,"tier-",5)) {
        tier_headers(base,table);
        tier_budgets(base,table,out,0);
    }
    ++profiles;
    size_t root = table+16*out->entry;
    uint64_t limit = le(file+root+8,8);
    check(out->peak <= limit,base);
    if (compiler) check(out->peak <= 266136 && limit <= 300168,"compiler stack");
    replace(NULL,root+8,8,out->peak);
    char name[96];
    unsigned before = rejected;
    for (unsigned i = 0; i < out->frames; ++i) {
        if (compiler && i != out->entry) continue;
        size_t row = table+16*i, start = le(file+row,4);
        uint64_t required = i == out->entry ? out->peak : frame_minimum(table,start,base);
        check(required >= 16 && required <= le(file+row+8,8),base);
        snprintf(name,sizeof name,"%s-short-row-%u",base,i);
        replace(name,row+8,8,required-1);
        ++measured_rows;
        if (compiler || i == 0) continue;
        /* Shrink this frame from both ends without changing the total
           extent or breaking the ordering of the frame starts. The last
           row ends at the fixed entry shim and has no movable successor. */
        if (i+1 == out->frames) continue;
        size_t next = le(file+row+16,4);
        check(start+2 < next,base);
        uint8_t saved[20];
        memcpy(saved,file+row,sizeof saved);
        for (unsigned b = 0; b < 4; ++b) {
            file[row+b] = (start+1) >> (8*b);
            file[row+16+b] = (next-1) >> (8*b);
        }
        snprintf(name,sizeof name,"%s-shrink-row-%u",base,i);
        control(name);
        memcpy(file+row,saved,sizeof saved);
        ++shortened_rows;
    }
    check(rejected-before == (compiler ? 1 : 2*out->frames-2),base);
    control(NULL);
}

static void compiler(size_t table) {
    /* The E9 displacement ends exactly where the first frame row begins. */
    replace("shim-middle",table-4,4,le(file+table-4,4)+1);
    replace("shim-table",table-4,4,0);
    replace("shim-cycle",table-4,4,-5);
    replace("shim-call",table-5,1,0xe8);
    replace("shim-fuel",table-27,4,258);
    replace("entry-skip",128,4,table-5-132);
    replace("helper-trap",162,4,0);
    size_t gate = locate(0x880fcbff40,5,table);
    replace("guard-edge",gate+5,4,0);
    replace("guard-counter",gate+16,1,0xc1);
    size_t pair = locate(UINT64_C(0x07110f00100f),6,table);
    replace("private-pair-base",pair+5,1,0x06);
    size_t quad = locate(UINT64_C(0x104f110f07110f),7,table);
    replace("private-quad-disp",quad+6,1,0x20);
    size_t feature = locate(0xa9f87e0f4466,6,table);
    replace("feature-fallback",feature+12,4,1);
}
/* In BLADETV1 the final two words are the frame count and magic. Vary
   the file size as well, keeping the ELF valid so only native checks
   can reject the truncated table or trailing byte. */
static void trailer(size_t table) {
    size_t n = image.length;
    char name[64];
    for (unsigned i = 0; i < 128; ++i) {
        size_t at = n-16+i/8;
        snprintf(name,sizeof name,"trailer-bit-%u",i);
        replace(name,at,1,file[at] ^ (1u << (i%8)));
    }
    check(table > 120 && n < MAX_FILE,"trailer size");
    file[n] = 0xff;
    const size_t lengths[] = {table,table+1,n-16,n-8,n-1,n+1,n};
    for (unsigned i = 0; i < sizeof lengths/sizeof *lengths; ++i) {
        size_t size = lengths[i];
        for (unsigned j = 0; j < 8; ++j)
            file[96+j] = file[104+j] = (uint8_t)((uint64_t)size >> (8*j));
        check(parse(&image,file,size),"resized ELF");
        snprintf(name,sizeof name,"trailer-length-%zu",size);
        control(size == n ? NULL : name);
    }
}
/* Two paths join at LEAVE. One skips all pushes and pops; the other
   needs exactly depth extra words. Derive the bound from the fixture,
   not the auditor. Never execute the synthetic bodies. */
static void stack_joins(size_t start, size_t table) {
    uint8_t *body = file+start+8, saved[16];
    memcpy(saved,body,sizeof saved);
    for (unsigned depth = 1; depth <= 6; ++depth) {
        body[0] = 0x75; body[1] = 2*depth;
        memset(body+2,0x50,depth);
        memset(body+2+depth,0x58,depth);
        body[2+2*depth] = 0xc9; body[3+2*depth] = 0xc3;
        unsigned peak = 16+file[start+7]+8*depth;
        char name[64];
        snprintf(name,sizeof name,"join-ceiling-%u",depth);
        replace(NULL,table+8,8,peak);
        replace(name,table+8,8,peak-1);
    }
    memcpy(body,saved,sizeof saved);
}
/* Two zero-local frames, with a variable number of argument words
   still live at the call. Keep the callee's RET and table in agreement:
   an excess cleanup consumes caller state, a short one leaves a word
   live. A balanced call also needs the sum of both frames at its peak. */
static void call_stack(size_t start, size_t next, size_t table) {
    unsigned before = rejected;
    size_t body = start+8, ret = table-28-2;
    uint8_t saved[17];
    check(le(file+image.length-16,8)==2 && body+sizeof saved <= next &&
          le(file+start+4,4)==0x00ec8348 && le(file+next+4,4)==0x00ec8348 &&
          le(file+table+22,2)==8 && le(file+ret-2,4)==0x0008c2c9,"call pair");
    memcpy(saved,file+body,sizeof saved);
    for (unsigned words = 2; words <= 10; ++words) {
        char name[64];
        size_t at = body+words;
        memset(file+body,0x50,words);
        file[at] = 0xe8;
        for (unsigned k = 0; k < 4; ++k) file[at+1+k] = (next-at-5) >> (8*k);
        file[at+5] = 0xc9; file[at+6] = 0xc3;
        unsigned peak = 32+8*words;
        file[ret] = file[table+22] = 8*words;
        replace(NULL,table+8,8,peak);
        snprintf(name,sizeof name,"call-bound-%u",words);
        replace(name,table+8,8,peak-1);
        snprintf(name,sizeof name,"call-short-%u",words);
        file[ret] = file[table+22] = 8*(words-1);
        replace(name,table+8,8,peak);
        snprintf(name,sizeof name,"call-excess-%u",words);
        file[ret] = file[table+22] = 8*(words+1);
        replace(name,table+8,8,peak);
    }
    memcpy(file+body,saved,sizeof saved);
    file[ret] = file[table+22] = 8;
    check(rejected-before == 27,"call coverage");
    control(NULL);
}
/* Optional skip from just after the retained words to the first pop. */
static void slot_call(size_t body, size_t next, unsigned keep, unsigned args, int skip) {
    check(2*keep+args+(skip ? 9 : 7) <= 17 && body+17 <= next,"slot call extent");
    size_t at = body+keep;
    memset(file+body,0x50,keep);
    if (skip) {
        file[at++] = 0x75;
        file[at++] = args+5;
    }
    memset(file+at,0x50,args);
    size_t call = at+args, pop = call+5;
    file[call] = 0xe8;
    for (unsigned k = 0; k < 4; ++k) file[call+1+k] = (next-pop) >> (8*k);
    memset(file+pop,0x58,keep);
    file[pop+keep] = 0xc9; file[pop+keep+1] = 0xc3;
}

/* A caller retains temporary words across a call. Only the argument
   words are consumed by the callee. Check the two stack contracts
   independently even when either frame has a large local allocation. */
static void live_slots(size_t start, size_t next, size_t table) {
    const unsigned locals[][2] = {{8,0},{0,120},{120,8}};
    size_t body = start+8, ret = table-30;
    uint8_t saved[17], rows[32];
    unsigned before = rejected;
    check(body+sizeof saved <= next && !file[start+7] && !file[next+7] &&
          file[ret] == 8 && file[table+22] == 8,"live slots fixture");
    memcpy(saved,file+body,sizeof saved);
    memcpy(rows,file+table,sizeof rows);
    for (unsigned i = 0; i < sizeof locals/sizeof *locals; ++i)
    for (unsigned keep = 1; keep <= 3; ++keep)
    for (unsigned args = 1; args <= 4; ++args) {
        unsigned pushed = keep+args;
        slot_call(body,next,keep,args,0);
        file[start+7] = locals[i][0];
        file[next+7] = locals[i][1];
        file[ret] = file[table+22] = 8*args;
        uint64_t inner = 16+locals[i][1];
        uint64_t outer = 16+locals[i][0]+8*pushed+inner;
        for (unsigned k = 0; k < 8; ++k) {
            file[table+8+k] = outer >> (8*k);
            file[table+24+k] = inner >> (8*k);
        }
        control(NULL);
        char name[64];
        snprintf(name,sizeof name,"live-caller-%u-%u-%u",i,keep,args);
        replace(name,table+8,8,outer-1);
        snprintf(name,sizeof name,"live-callee-%u-%u-%u",i,keep,args);
        replace(name,table+24,8,inner-1);
        /* Spare caller slots can mask excessive argument cleanup at
           the call itself. The final pop must then be unbalanced. */
        snprintf(name,sizeof name,"live-drop-%u-%u-%u",i,keep,args);
        file[ret] = 8*(args+1);
        replace(name,table+22,2,8*(args+1));
    }
    file[start+7] = file[next+7] = 0;
    file[ret] = 8;
    memcpy(file+table,rows,sizeof rows);
    memcpy(file+body,saved,sizeof saved);
    check(rejected-before == 108,"live slots coverage");
    control(NULL);
}
/* Join the call and skip paths with the same temporaries still live.
   Move a fixed 120 bytes of locals between frames: the caller peak
   stays the same, but the callee must pay for its own allocation. */
static void joined_calls(size_t start, size_t next, size_t table) {
    size_t body = start+8, ret = table-30;
    uint8_t saved[17], rows[32];
    unsigned before = rejected;
    check(body+sizeof saved <= next && !file[start+7] && !file[next+7] &&
          file[ret] == 8 && file[table+22] == 8,"joined call fixture");
    memcpy(saved,file+body,sizeof saved);
    memcpy(rows,file+table,sizeof rows);
    for (unsigned local = 0; local <= 120; local += 8)
    for (unsigned keep = 1; keep <= 3; ++keep)
    for (unsigned args = 2; 2*keep+args+9 <= sizeof saved; ++args) {
        slot_call(body,next,keep,args,1);
        file[start+7] = local; file[next+7] = 120-local;
        file[ret] = file[table+22] = 8*args;
        uint64_t outer = 32+120+8*(keep+args), inner = 16+120-local;
        for (unsigned k = 0; k < 8; ++k) {
            file[table+8+k] = outer >> (8*k);
            file[table+24+k] = inner >> (8*k);
        }
        control(NULL);
        char name[64];
        snprintf(name,sizeof name,"join-parent-%u-%u-%u",local,keep,args);
        replace(name,table+8,8,outer-1);
        snprintf(name,sizeof name,"join-child-%u-%u-%u",local,keep,args);
        replace(name,table+24,8,inner-1);
        /* Keep the callee's return and its declaration consistent.
           Only the call path arrives at the join one word off. */
        for (unsigned drop = args-1; drop <= args+1; drop += 2) {
            snprintf(name,sizeof name,"join-drop-%u-%u-%u-%u",local,keep,args,drop);
            file[ret] = 8*drop;
            replace(name,table+22,2,8*drop);
        }
    }
    file[start+7] = file[next+7] = 0;
    file[ret] = 8;
    memcpy(file+table,rows,sizeof rows);
    memcpy(file+body,saved,sizeof saved);
    check(rejected-before == 16*9*4,"joined call coverage");
    control(NULL);
}
static void compact(size_t table, uint64_t peak) {
    size_t start = le(file+table,4), next = le(file+table+16,4);
    check(start == 198 && next >= start+24 && file[start+5] == 0x83,"compact entry");
    trailer(table);
    stack_joins(start,table);
    call_stack(start,next,table);
    live_slots(start,next,table);
    joined_calls(start,next,table);
    replace("magic",image.length-1,1,0);
    replace("count",image.length-16,8,UINT64_MAX);
    replace("row-overlap",table+16,4,start);
    replace("row-outside",table+16,4,table);
    replace("row-policy",table+4,2,7);
    replace("entry-drop",table+6,2,8);
    replace("stack-ceiling",table+8,8,peak-1);
    replace("signed-frame",start+7,1,128);
    replace("frame-opcode",start+6,1,0xc4);
    /* A valid equal-height loop is not a blanket license for back-edges. */
    size_t body = start+8;
#define BODY(name, ...) change(name,body,(const uint8_t[]){__VA_ARGS__},sizeof (uint8_t[]){__VA_ARGS__})
    BODY(NULL,0x31,0xc0,0x85,0xc0,0x75,0xfc,0xc9,0xc3);
    BODY("branch-own-byte",0xeb,0xff);
    BODY("branch-prologue",0xeb,0xfd);
    BODY("branch-middle",0x75,1,0x31,0xc0,0xc9,0xc3);
    BODY("branch-outside",0x75,0x7f,0xc9,0xc3);
    BODY("loop-growth",0x50,0xeb,0xfd);
    BODY("join-depth",0x75,1,0x50,0xc9,0xc3);
    BODY("pop-underflow",0x58,0xc9,0xc3);
    BODY("signed-credit",0x48,0x83,0xc4,0xf8,0xc9,0xc3);
    BODY("cleanup",0xc9,0xc2,8,0);
    BODY("unguarded-cycle",0xe8,0xf3,0xff,0xff,0xff,0xc9,0xc3);
    BODY("indirect",0xff,0xe0);
    BODY("fuel-write",0x31,0xdb,0xc9,0xc3);
    BODY("shift-fuel",0x48,0xc1,0xeb,1,0xc9,0xc3);
    BODY("halve-fuel",0x48,0xd1,0xeb,0xc9,0xc3);
    BODY("stack-write",0x48,0x89,0xc4,0xc9,0xc3);
#undef BODY
}

/* The startup call must reach the stub, the stub's jump must reach a
   function and the first frame must start after the runtime. Exercise
   their distinct origins at every byte of the headers, startup code,
   index check, stub, first directory row and footer. No edited image is executed. */
static unsigned layout_checks, shifted_loads, layout_cuts;
static void put_field(size_t at, uint64_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i) file[at+i] = value >> (8*i);
}
static void layout_boundaries(const char *path, size_t table) {
    Native out;
    size_t n = image.length, stub = table-28;
    const size_t start[] = {0,stub,n-16}, end[] = {168,table+16,n+1};
    const size_t field[] = {128,table-4,table}, origin[] = {132,table,0};
    unsigned before = layout_checks;
    check(table+16 <= n-16 && le(file+128,4)+132 == stub,path);
    for (unsigned i = 0; i < 3; ++i) {
        uint64_t saved = le(file+field[i],4);
        for (unsigned region = 0; region < 3; ++region) {
            for (size_t pos = start[region]; pos < end[region]; ++pos) {
                if (!i && pos == stub) continue;
                put_field(field[i],pos-origin[i],4);
                check(!audit_native(&image,&out),path);
                ++layout_checks;
            }
        }
        put_field(field[i],saved,4);
    }
    check(layout_checks-before == 3*(168+44+17)-1,path);
    rejected += layout_checks-before;
    /* Preserve the entry's segment-relative offset across a page move.
       A valid generic mapping must still fail the fixed-address ABI. */
    uint8_t header[120];
    memcpy(header,file,sizeof header);
    for (unsigned shift = 0; shift < 3; ++shift) {
        uint64_t va = UINT64_C(0x400000) + (UINT64_C(4096) << shift);
        put_field(24,va+120,8);
        put_field(80,va,8);
        put_field(88,va,8);
        put_field(112,4096u << shift,8);
        check(parse(&image,file,n) && !audit_native(&image,&out),path);
        ++shifted_loads;
        put_field(112,(4096u << shift)+1,8);
        check(!parse(&image,file,n),path);
        ++shifted_loads;
        rejected += 2;
    }
    memcpy(file,header,sizeof header);
    const size_t cuts[] = {63,64,119,120,127,128,131,132,stub-1,stub,
                           table-4,table-1,table,table+7,table+15,n-9,n-8,n-1};
    for (unsigned i = 0; i < sizeof cuts/sizeof *cuts; ++i) {
        check(!parse(&image,file,cuts[i]),path);
        ++layout_cuts;
    }
    check(parse(&image,file,n),path);
    control(NULL);
}

/* The four fuel initializers are independent ABI constants. Transfer a
   power of two from one to another, preserving the sum modulo 2^32.
   At bit 31 the reverse transfer is identical, so stop one bit earlier. */
static unsigned fuel_pairs, load_windows;
static void balanced_fuel(const char *path, size_t stub) {
    const unsigned field[] = {1,7,13,19};
    uint32_t original[4];
    for (unsigned i = 0; i < 4; ++i) original[i] = le(file+stub+field[i],4);
    check(original[0] == 257 && original[1] == 2 &&
          original[2] == 257 && original[3] == 257,path);
    Native out;
    for (unsigned i = 0; i < 4; ++i)
    for (unsigned j = 0; j < 4; ++j) {
        if (i == j) continue;
        for (unsigned bit = 0; bit < 31; ++bit) {
            uint32_t delta = UINT32_C(1) << bit;
            put_field(stub+field[i],original[i]+delta,4);
            put_field(stub+field[j],original[j]-delta,4);
            check(!audit_native(&image,&out) && out.pc == 0,path);
            ++fuel_pairs;
            ++rejected;
        }
        put_field(stub+field[i],original[i],4);
        put_field(stub+field[j],original[j],4);
    }
    control(NULL);
}

/* Move the start of PT_LOAD through the two ELF headers. Keep every
   instruction at its original address, with the entry still mapped.
   Generic ELF permits these windows, the native ABI requires offset 0. */
static void entry_windows(const char *path) {
    const unsigned cuts[] = {1,63,64,65,119,120};
    size_t n = image.length;
    uint8_t header[120];
    memcpy(header,file,sizeof header);
    for (unsigned i = 0; i < sizeof cuts/sizeof *cuts; ++i) {
        Native out;
        size_t start = cuts[i];
        put_field(72,start,8);
        put_field(80,0x400000+start,8);
        put_field(88,0x400000+start,8);
        put_field(96,n-start,8);
        put_field(104,n-start,8);
        check(parse(&image,file,n) && image.count == 1,path);
        check(image.rx[0].off == start && image.rx[0].size == n-start,path);
        check(!audit_native(&image,&out) && out.pc == 0,path);
        put_field(72,start-1,8); /* offset and virtual address no longer agree */
        check(!parse(&image,file,n),path);
        put_field(72,start,8);
        put_field(104,n,8); /* executable zero fill */
        check(!parse(&image,file,n),path);
        put_field(96,n,8); /* past end of file */
        check(!parse(&image,file,n),path);
        load_windows += 4;
        rejected += 4;
    }
    memcpy(file,header,sizeof header);
    check(parse(&image,file,n),path);
    control(NULL);
}

/* Keep every code byte and both relative branch origins fixed in the
   file. Set the load bias to an odd multiple of the alignment. ELF
   still maps the entry, but cannot accept twice the alignment, an NX
   entry or a writable executable segment. */
static unsigned rebased, rel_pairs, section_tails, section_starts;
static void rebased_loads(const char *path) {
    const unsigned start[] = {0,1,63,64,119,120};
    size_t n = image.length;
    uint8_t header[120];
    memcpy(header,file,sizeof header);
    for (unsigned bit = 12; bit <= 22; ++bit)
    for (unsigned i = 0; i < sizeof start/sizeof *start; ++i) {
        unsigned align = 1u << bit, base = 0x800000+align;
        unsigned off = start[i];
        Native out;
        put_field(24,base+120,8);
        put_field(72,off,8);
        put_field(80,base+off,8);
        put_field(88,base+off,8);
        put_field(96,n-off,8);
        put_field(104,n-off,8);
        put_field(112,align,8);
        check(parse(&image,file,n) && image.count == 1,path);
        check(image.rx[0].va+120-off == image.entry && image.rx[0].off == off,path);
        check(!audit_native(&image,&out) && !out.pc,path);
        put_field(112,2*align,8);
        check(!parse(&image,file,n),path);
        put_field(112,align,8);
        file[68] = 4;
        check(!parse(&image,file,n),path);
        file[68] = 7;
        check(!parse(&image,file,n),path);
        file[68] = 5;
        rebased += 4;
        rejected += 4;
    }
    memcpy(file,header,sizeof header);
    check(parse(&image,file,n),path);
    control(NULL);
}

/* A matching adjustment to the two rel32 operands preserves the net
   displacement, not either destination. Also claim a single ELF section
   header with every possible number of its bytes left at EOF. Neither
   family changes the parsed load, the frame directory or the footer. */
static void relocation_pairs(const char *path, size_t table) {
    uint32_t call = le(file+128,4), jump = le(file+table-4,4);
    Native out;
    for (int delta = -28; delta <= 28; ++delta) if (delta) {
        put_field(128,call+delta,4);
        put_field(table-4,jump-delta,4);
        check(!audit_native(&image,&out) && !out.pc,path);
        ++rel_pairs;
        ++rejected;
    }
    put_field(128,call,4);
    put_field(table-4,jump,4);
    control(NULL);
    put_field(58,64,2);
    put_field(60,1,2);
    /* A complete section header over the startup code is invalid too. */
    for (unsigned target = 120; target < 168; ++target) {
        put_field(40,target,8);
        check(!audit_native(&image,&out) && !out.pc,path);
        ++section_starts;
        ++rejected;
    }
    for (unsigned left = 0; left <= 64; ++left) {
        put_field(40,image.length-left,8);
        check(!audit_native(&image,&out) && !out.pc,path);
        ++section_tails;
        ++rejected;
    }
    put_field(40,0,8);
    put_field(58,0,4);
    control(NULL);
}

/* Move the program headers beyond the original image. File ranges touch
   at cut, but their virtual addresses occupy disjoint pages. Either RX
   segment can own the entry, regardless of program header order. */
static unsigned split_rejected;
static void load_header(size_t h, size_t off, size_t end, size_t bias) {
    put_field(h,1,4);
    put_field(h+4,5,4);
    put_field(h+8,off,8);
    put_field(h+16,bias+off,8);
    put_field(h+24,bias+off,8);
    put_field(h+32,end-off,8);
    put_field(h+40,end-off,8);
    put_field(h+48,1u<<21,8);
}
static void split_loads(const char *path) {
    const unsigned cuts[] = {1,63,64,65,71,72,95,96,103,104,111,112,119,120,121,
                             127,128,131,132,151,152};
    size_t n = image.length, ph = (n+7)&~(size_t)7, length = ph+112;
    uint8_t original[64];
    check(length <= MAX_FILE,path);
    memcpy(original,file,sizeof original);
    memset(file+n,0,length-n);
    put_field(32,ph,8);
    put_field(56,2,2);
    unsigned before = split_rejected;
    for (unsigned swap = 0; swap < 2; ++swap)
    for (unsigned i = 0; i < sizeof cuts/sizeof *cuts; ++i) {
        size_t cut = cuts[i], lo = ph+56*swap, hi = ph+56*(1-swap);
        size_t entry = cut <= 120 ? hi : lo;
        Native out;
        load_header(lo,0,cut,0x400000);
        load_header(hi,cut,n,0xa00000);
        put_field(24,cut <= 120 ? 0xa00078 : 0x400078,8);
        check(parse(&image,file,length) && image.count == 2,path);
        const Segment *s = segment(&image,image.entry);
        check(s && s->off+image.entry-s->va == 120,path);
        check(!audit_native(&image,&out) && !out.pc,path);
        ++split_rejected;
        for (unsigned flags = 4; flags <= 7; flags += 3) {
            put_field(entry+4,flags,4); /* NX entry or writable code */
            check(!parse(&image,file,length),path);
            ++split_rejected;
        }
        put_field(entry+4,5,4);
        put_field(hi+48,1u<<22,8); /* bias is exactly five 2 MiB units */
        check(!parse(&image,file,length),path);
        put_field(hi+48,1u<<21,8);
        put_field(lo+40,cut+1,8); /* executable zero-fill */
        check(!parse(&image,file,length),path);
        put_field(lo+32,cut+1,8); /* both RX mappings claim byte cut */
        check(!parse(&image,file,length),path);
        load_header(lo,0,cut,0x400000);
        load_header(hi,cut,n,0x400000); /* file ranges touch, pages alias */
        put_field(24,0x400078,8);
        check(!parse(&image,file,length),path);
        split_rejected += 4;
    }
    check(split_rejected-before == 2*7*(sizeof cuts/sizeof *cuts),path);
    rejected += split_rejected-before;
    memcpy(file,original,sizeof original);
    check(parse(&image,file,n),path);
    control(NULL);
}

/* Map a suffix of a header copy at the last user page. It can be
   either read/write or executable, but only the non-executable mapping
   may zero-fill the page. The exact virtual limit is exclusive. */
static unsigned high_rejected;
static void high_page(const char *path) {
    static const unsigned cuts[] = {0,1,7,8,15,16,23,24,31,32,39,40,47,48,55,56,63};
    const uint64_t last = (UINT64_C(1)<<47)-4096;
    size_t n = image.length, ph = (n+7)&~(size_t)7;
    size_t page = (ph+112+8191)&~(size_t)8191, length = page+64;
    check(length <= MAX_FILE,path);
    memset(file+n,0,length-n);
    memcpy(file+page,file,64);
    put_field(32,ph,8);
    put_field(56,2,2);
    unsigned before = high_rejected;
    for (unsigned swap = 0; swap < 2; ++swap)
    for (unsigned i = 0; i < sizeof cuts/sizeof *cuts; ++i) {
        size_t cut = cuts[i], data = ph+56*swap;
        memcpy(file+ph+56*(1-swap),file+64,56);
        load_header(data,page+cut,length,last-page);
        put_field(data+4,6,4);
        put_field(data+48,4096,8);
        Native out;
        check(parse(&image,file,length) && image.count == 1,path);
        check(!segment(&image,last+cut) && !audit_native(&image,&out) && !out.pc,path);
        put_field(24,last+cut,8);
        check(!parse(&image,file,length),path); /* entry in data */
        put_field(24,0x400078,8);
        put_field(data+4,7,4);
        check(!parse(&image,file,length),path); /* W+X */
        put_field(data+4,5,4);
        check(parse(&image,file,length) && image.count == 2,path);
        const Segment *s = segment(&image,last+63);
        check(s && s->off == page+cut && s->size == 64-cut && !segment(&image,last+64),path);
        check(!audit_native(&image,&out) && !out.pc,path);
        put_field(data+40,4096-cut,8);
        check(!parse(&image,file,length),path); /* executable zero-fill */
        put_field(data+4,6,4);
        check(parse(&image,file,length) && image.count == 1,path);
        check(!audit_native(&image,&out) && !out.pc,path);
        check(!parse(&image,file,length-1),path); /* one missing file byte */
        put_field(data+40,4097-cut,8);
        check(!parse(&image,file,length),path); /* one extra virtual byte */
        put_field(data+40,4096-cut,8);
        put_field(data+48,8192,8);
        check(!parse(&image,file,length),path); /* last page is odd */
        high_rejected += 9;
    }
    check(high_rejected-before == 2*9*(sizeof cuts/sizeof *cuts),path);
    rejected += high_rejected-before;
    memcpy(file,file+page,64);
    check(parse(&image,file,n),path);
    control(NULL);
}

/* Relocate the native entry into the page immediately after a data
   mapping. The file is split at a header boundary; the data load fills
   the rest of its page with zeros. Even an unmapped gap before RX bytes
   cannot separate the two mappings if their pages overlap. */
static unsigned adjacent_rejected;
static void adjacent_loads(const char *path) {
    static const unsigned cuts[] = {7,15,16,23,24,31,32,39,40,47,48,63,64,67,68,71,72,
                                    79,80,87,88,95,96,103,104,111,112,119,120};
    size_t n = image.length, ph = (n+7)&~(size_t)7, length = ph+112;
    uint8_t original[64];
    check(length <= MAX_FILE,path);
    memcpy(original,file,sizeof original);
    memset(file+n,0,length-n);
    put_field(24,0x401078,8);
    put_field(32,ph,8);
    put_field(56,2,2);
    unsigned before = adjacent_rejected;
    for (unsigned swap = 0; swap < 2; ++swap)
    for (unsigned i = 0; i < sizeof cuts/sizeof *cuts; ++i) {
        size_t cut = cuts[i], data = ph+56*swap, code = ph+56*(1-swap);
        load_header(data,0,cut,0x400000);
        put_field(data+4,6,4);
        put_field(data+40,4096,8);
        load_header(code,cut,n,0x401000);
        put_field(code+48,4096,8);
        check(parse(&image,file,length) && image.count == 1,path);
        const Segment *s = segment(&image,image.entry);
        check(s && s->off == cut && s->size == n-cut && s->off+image.entry-s->va == 120,path);
        check(!segment(&image,s->va-1) && !segment(&image,s->va+s->size),path);
        Native out;
        check(!audit_native(&image,&out) && !out.pc,path);
        check(!parse(&image,file,length-1),path); /* incomplete program header */
        put_field(24,0x400078,8); /* old entry is in non-executable data */
        check(!parse(&image,file,length),path);
        put_field(24,0x401000+cut-1,8);
        check(!parse(&image,file,length),path);
        put_field(24,0x401078,8);
        for (unsigned flags = 4; flags <= 7; flags += 3) {
            put_field(code+4,flags,4);
            check(!parse(&image,file,length),path);
        }
        put_field(code+4,5,4);
        put_field(code+48,8192,8); /* odd page bias */
        check(!parse(&image,file,length),path);
        put_field(code+48,4096,8);
        put_field(data+4,5,4); /* RX zero fill */
        check(!parse(&image,file,length),path);
        put_field(data+4,6,4);
        /* One byte into the next page, touching RX, then overlapping it. */
        const size_t extents[] = {4097,4096+cut,4097+cut};
        for (unsigned j = 0; j < 3; ++j) {
            put_field(data+40,extents[j],8);
            check(!parse(&image,file,length),path);
        }
        adjacent_rejected += 11;
    }
    check(adjacent_rejected-before == 2*11*(sizeof cuts/sizeof *cuts),path);
    rejected += adjacent_rejected-before;
    memcpy(file,original,sizeof original);
    check(parse(&image,file,n),path);
    control(NULL);
}

/* Two BSS loads may share the empty file range at EOF. Their virtual
   pages must still be distinct, including when neither owns a file byte.
   Place one on either side of RX in every program header order. */
static unsigned bss_rejected;
static void bss_pages(const char *path) {
    static const unsigned cuts[] = {0,1,7,8,2047,2048,4094,4095};
    size_t n = image.length, ph = (n+7)&~(size_t)7;
    size_t page = (ph+3*56+4096)&~(size_t)4095;
    uint64_t base = le(file+80,8), end = base+le(file+104,8);
    uint64_t next = (end+4095)&~UINT64_C(4095);
    uint8_t original[64];
    check(page+4095 <= MAX_FILE && !(base&4095) && base >= 4096,path);
    memcpy(original,file,sizeof original);
    memset(file+n,0,page+4095-n);
    put_field(32,ph,8);
    put_field(56,3,2);
    unsigned before = bss_rejected;
    for (unsigned code = 0; code < 3; ++code)
    for (unsigned swap = 0; swap < 2; ++swap)
    for (unsigned i = 0; i < sizeof cuts/sizeof *cuts; ++i) {
        size_t cut = cuts[i], length = page+cut;
        size_t data[] = {ph+56*((code+1+swap)%3),ph+56*((code+2-swap)%3)};
        uint64_t addr[] = {base-4096+cut,next+cut};
        memcpy(file+ph+56*code,file+64,56);
        for (unsigned j = 0; j < 2; ++j) {
            size_t h = data[j];
            load_header(h,length,length,0);
            put_field(h+4,6,4);
            put_field(h+16,addr[j],8);
            put_field(h+24,addr[j],8);
            put_field(h+40,4096-cut,8);
            put_field(h+48,4096,8);
        }
        Native out;
        check(parse(&image,file,length) && image.count == 1,path);
        check(segment(&image,base) && segment(&image,end-1),path);
        check(!segment(&image,addr[0]) && !segment(&image,addr[1]),path);
        check(!audit_native(&image,&out) && !out.pc,path);
        check(!parse(&image,file,length-1),path); /* empty range beyond EOF */
        for (unsigned j = 0; j < 2; ++j) {
            size_t h = data[j];
            put_field(24,addr[j],8);
            check(!parse(&image,file,length),path);
            put_field(24,le(original+24,8),8);
            put_field(h+4,5,4);
            check(!parse(&image,file,length),path);
            put_field(h+4,6,4);
            put_field(h+40,0,8);
            check(!parse(&image,file,length),path);
            put_field(h+40,4096-cut,8);
            put_field(h+32,1,8);
            check(!parse(&image,file,length),path);
            put_field(h+32,0,8);
        }
        put_field(data[0]+40,4097-cut,8); /* into first RX page */
        check(!parse(&image,file,length),path);
        put_field(data[0]+40,4096-cut,8);
        put_field(data[1]+16,addr[1]-4096,8); /* last RX page */
        check(!parse(&image,file,length),path);
        put_field(data[1]+16,addr[0],8); /* other BSS page */
        check(!parse(&image,file,length),path);
        bss_rejected += 13;
    }
    check(bss_rejected-before == 6*13*(sizeof cuts/sizeof *cuts),path);
    rejected += bss_rejected-before;
    memcpy(file,original,sizeof original);
    check(parse(&image,file,n),path);
    control(NULL);
}

/* A one-byte executable mapping owns the entry. Its neighbors in the
   file are both executable too, but neither is adjacent in memory.
   The ELF reader must not bridge either gap or let a second mapping
   claim the entry byte, even when the headers are out of order. */
static unsigned island_rejected;
static void entry_islands(const char *path) {
    static const unsigned cuts[] = {1,63,64,111,112,119,120,121,128};
    size_t n = image.length, ph = (n+7)&~(size_t)7, length = ph+3*56;
    uint8_t original[64];
    check(length <= MAX_FILE && n > 129,path);
    memcpy(original,file,sizeof original);
    memset(file+n,0,length-n);
    put_field(32,ph,8);
    put_field(56,3,2);
    unsigned before = island_rejected;
    for (unsigned slot = 0; slot < 3; ++slot)
    for (unsigned swap = 0; swap < 2; ++swap)
    for (unsigned i = 0; i < sizeof cuts/sizeof *cuts; ++i) {
        size_t cut = cuts[i], mid = ph+56*slot;
        size_t lo = ph+56*((slot+1+swap)%3), hi = ph+56*((slot+2-swap)%3);
        uint64_t entry = 0x800000+cut;
        load_header(lo,0,cut,0x400000);
        load_header(mid,cut,cut+1,0x800000);
        load_header(hi,cut+1,n,0xc00000);
        put_field(24,entry,8);
        Native out;
        check(parse(&image,file,length) && image.count == 3,path);
        const Segment *s = segment(&image,entry);
        check(s && s->off == cut && s->size == 1 && s->va == entry,path);
        check(!segment(&image,entry-1) && !segment(&image,entry+1),path);
        check(!audit_native(&image,&out) && !out.pc,path);
        ++island_rejected;
        for (unsigned j = 0; j < 2; ++j) {
            put_field(24,j ? entry+1 : entry-1,8);
            check(!parse(&image,file,length),path);
            put_field(24,entry,8);
            put_field(mid+4,j ? 7 : 4,4);
            check(!parse(&image,file,length),path);
            put_field(mid+4,5,4);
            /* Moving the byte into either neighbor's virtual page leaves
               disjoint addresses but aliases the page. Move PC with it. */
            size_t bias = j ? 0xc00000 : 0x400000;
            load_header(mid,cut,cut+1,bias);
            put_field(24,bias+cut,8);
            check(!parse(&image,file,length),path);
            load_header(mid,cut,cut+1,0x800000);
            put_field(24,entry,8);
            island_rejected += 3;
        }
        put_field(mid+40,2,8); /* RX zero-fill */
        check(!parse(&image,file,length),path);
        put_field(mid+32,2,8); /* second byte belongs to suffix */
        check(!parse(&image,file,length),path);
        load_header(mid,cut,cut,0x800000);
        check(!parse(&image,file,length),path);
        load_header(mid,cut,cut+1,0x800000);
        load_header(lo,0,cut+1,0x400000);
        check(!parse(&image,file,length),path);
        load_header(lo,0,cut,0x400000);
        load_header(hi,cut,n,0xc00000);
        check(!parse(&image,file,length),path);
        island_rejected += 5;
    }
    check(island_rejected-before == 6*12*(sizeof cuts/sizeof *cuts),path);
    rejected += island_rejected-before;
    memcpy(file,original,sizeof original);
    check(parse(&image,file,n),path);
    control(NULL);
}

/* Fill the RX table with one byte per page. Permuting the headers
   separates file order from scan order. A collision with a distant
   row must fail regardless of which of the two loads comes first. */
static unsigned full_rejected;
static void full_table(const char *path) {
    size_t n = image.length, ph = (n+7)&~(size_t)7, length = ph+56*MAX_PH;
    size_t header[MAX_PH];
    uint8_t original[64];
    check(n >= 88+MAX_PH && length+56 <= MAX_FILE,path);
    memcpy(original,file,sizeof original);
    memset(file+n,0,length+56-n);
    put_field(32,ph,8);
    put_field(56,MAX_PH,2);
    for (unsigned i = 0; i < MAX_PH; ++i) {
        header[i] = ph+56*((17*i)%MAX_PH);
        load_header(header[i],88+i,89+i,(2+i)<<21);
    }
    unsigned before = full_rejected;
    for (unsigned i = 0; i < MAX_PH; ++i) {
        unsigned j = (i+MAX_PH/2)%MAX_PH;
        size_t off = 88+i, peer = 88+j, bias = (2+i)<<21, other = (2+j)<<21;
        size_t entry = bias+off;
        put_field(24,entry,8);
        Native out;
        check(parse(&image,file,length) && image.count == MAX_PH,path);
        const Segment *s = segment(&image,entry);
        check(s && s->off == off && s->size == 1 && s->va == entry,path);
        check(!audit_native(&image,&out) && !out.pc,path);
        check(!parse(&image,file,length-1),path);
        put_field(56,MAX_PH+1,2); /* A complete but unused extra header. */
        check(!parse(&image,file,length+56),path);
        put_field(56,MAX_PH,2);
        full_rejected += 3;
        for (unsigned k = 0; k < 2; ++k) {
            put_field(24,k ? entry+1 : entry-1,8);
            check(!parse(&image,file,length),path);
            put_field(24,entry,8);
            put_field(header[i]+4,k ? 4 : 7,4);
            check(!parse(&image,file,length),path);
            put_field(header[i]+4,5,4);
            full_rejected += 2;
        }
        put_field(header[i],0,4);
        check(!parse(&image,file,length),path);
        put_field(header[i],1,4);
        /* First share only the file byte, then only the virtual page. */
        load_header(header[j],off,off+1,other);
        check(!parse(&image,file,length),path);
        full_rejected += 2;
        load_header(header[j],peer,peer+1,bias);
        for (unsigned flags = 4; flags <= 6; ++flags) {
            put_field(header[j]+4,flags,4);
            check(!parse(&image,file,length),path);
            ++full_rejected;
        }
        load_header(header[j],peer,peer+1,other);
    }
    check(full_rejected-before == 12*MAX_PH,path);
    rejected += full_rejected-before;
    memcpy(file,original,sizeof original);
    check(parse(&image,file,n),path);
    control(NULL);
}

/* Alternate two-byte RX mappings and zero-filled pages up to the
   address ceiling. Read the program headers in either direction.
   Non-executable rows occupy pages but not slots in the RX array. */
static unsigned mixed_rejected;
static void mixed_pages(const char *path) {
    const uint64_t bottom = (UINT64_C(1)<<47) - MAX_PH*4096;
    size_t n = image.length, ph = (n+7)&~(size_t)7, length = ph+56*MAX_PH;
    uint8_t original[64];
    check(length <= MAX_FILE,path);
    memcpy(original,file,sizeof original);
    memset(file+n,0,length-n);
    put_field(32,ph,8);
    put_field(56,MAX_PH,2);
    unsigned before = mixed_rejected;
    for (unsigned reverse = 0; reverse < 2; ++reverse) {
        size_t row[MAX_PH];
        for (unsigned i = 0; i < MAX_PH; ++i) {
            size_t h = ph+56*(reverse ? MAX_PH-1-i : i);
            row[i] = h;
            uint64_t page = bottom+4096*i;
            if (i%2) {
                load_header(h,0,0,page);
                put_field(h+4,6,4);
                put_field(h+40,4096,8);
            } else load_header(h,i,i+2,page);
            put_field(h+48,4096,8);
        }
        for (unsigned i = 0; i < MAX_PH; i += 2)
        for (unsigned edge = 0; edge < 2; ++edge) {
            uint64_t page = bottom+4096*i, data = page+4096, start = page+i;
            size_t rx = row[i], bss = row[i+1];
            put_field(24,start+edge,8);
            Native out;
            check(parse(&image,file,length) && image.count == MAX_PH/2,path);
            const Segment *s = segment(&image,image.entry);
            check(s && s->off == i && s->size == 2 && s->va == start,path);
            check(!segment(&image,data) && !segment(&image,data+4095),path);
            check(!audit_native(&image,&out) && !out.pc,path);
            put_field(24,edge ? start+2 : start-1,8);
            check(!parse(&image,file,length),path);
            put_field(24,edge ? data+4095 : data,8);
            check(!parse(&image,file,length),path);
            put_field(24,start+edge,8);
            /* One extra byte overlaps the next page or exceeds the ceiling. */
            put_field(bss+40,4097,8);
            check(!parse(&image,file,length),path);
            put_field(bss+40,0,8);
            check(!parse(&image,file,length),path);
            put_field(bss+40,4096,8);
            put_field(bss+4,5,4);
            check(!parse(&image,file,length),path);
            put_field(bss+4,6,4);
            put_field(bss+16,page,8);
            check(!parse(&image,file,length),path);
            put_field(bss+16,data,8);
            for (unsigned field = 32; field <= 40; field += 8) {
                put_field(rx+field,3,8);
                check(!parse(&image,file,length),path);
                put_field(rx+field,2,8);
            }
            put_field(rx+4,4,4);
            check(!parse(&image,file,length),path);
            put_field(rx+4,5,4);
            mixed_rejected += 10;
        }
    }
    check(mixed_rejected-before == 2*MAX_PH*10,path);
    rejected += mixed_rejected-before;
    memcpy(file,original,sizeof original);
    check(parse(&image,file,n),path);
    control(NULL);
}

/* A small RX range straddles a page boundary. The preceding data
   mapping ends at the first page, not the first executable byte.
   Page congruence alone does not imply the larger load alignment. */
static unsigned crossing_rejected;
static void crossing_loads(const char *path) {
    static const unsigned cuts[] = {1,2,3,4,7,8,9,15,16,17,23,31,32,33,47,63};
    static const unsigned powers[] = {13,21,32};
    size_t n = image.length, ph = (n+7)&~(size_t)7;
    if (ph < 8256) ph = 8256;
    size_t length = ph+112;
    uint8_t original[64];
    check(length <= MAX_FILE,path);
    memcpy(original,file,sizeof original);
    memset(file+n,0,length-n);
    put_field(32,ph,8);
    put_field(56,2,2);
    unsigned before = crossing_rejected;
    for (unsigned swap = 0; swap < 2; ++swap)
    for (unsigned i = 0; i < sizeof cuts/sizeof *cuts; ++i)
    for (unsigned j = 0; j < sizeof powers/sizeof *powers; ++j) {
        size_t rx = ph+56*swap, data = ph+56*(1-swap), off = 4096-cuts[i];
        uint64_t align = UINT64_C(1)<<powers[j], bias = (UINT64_C(1)<<47)-align;
        uint64_t start = bias+off, entry = bias+4096;
        load_header(rx,off,off+64,bias);
        put_field(rx+48,align,8);
        load_header(data,0,1,bias-4096);
        put_field(data+4,6,4);
        put_field(data+40,4096,8);
        put_field(data+48,4096,8);
        put_field(24,entry,8);
        Native out;
        check(parse(&image,file,length) && image.count == 1,path);
        const Segment *s = segment(&image,entry);
        check(s && s->va == start && s->off == off && s->size == 64,path);
        check(segment(&image,entry-1) == s && segment(&image,start+63) == s,path);
        check(!segment(&image,start-1) && !segment(&image,start+64),path);
        check(!audit_native(&image,&out) && !out.pc,path);
        ++crossing_rejected;
        struct { size_t field; unsigned width; uint64_t value; } edits[] = {
            {24,8,start-1},{24,8,start+64},
            {data+16,8,bias},{data+16,8,entry},{data+40,8,4097},
            {data+48,8,8192},{data+4,4,5},
            {rx+8,8,off+4096},{rx+40,8,63},{rx+40,8,65},{rx+4,4,6},
            {rx+48,8,2*align},{rx+48,8,align+4096}
        };
        for (unsigned k = 0; k < sizeof edits/sizeof *edits; ++k) {
            uint64_t saved = le(file+edits[k].field,edits[k].width);
            put_field(edits[k].field,edits[k].value,edits[k].width);
            check(!parse(&image,file,length),path);
            put_field(edits[k].field,saved,edits[k].width);
            ++crossing_rejected;
        }
    }
    check(crossing_rejected-before == 2*16*3*14,path);
    rejected += crossing_rejected-before;
    memcpy(file,original,sizeof original);
    check(parse(&image,file,n),path);
    control(NULL);
}

int main(int argc, char **argv) {
    check(argc >= 44,"expected directory or -, compilers, examples, CT cases and benchmarks");
    if (strcmp(argv[1],"-")) directory = argv[1];
    unsigned frames = 0, ops = 0, small = 0, incomplete = 0;
    for (int i = 2; i < argc; ++i) {
        FILE *f = fopen(argv[i],"rb");
        check(f != NULL,argv[i]);
        size_t n = fread(file,1,sizeof file,f);
        check(feof(f) && !ferror(f) && !fclose(f) && parse(&image,file,n),argv[i]);
        Native out;
        if (!audit_native(&image,&out)) {
            fprintf(stderr,"rejected at offset %u: ",out.pc);
            check(0,argv[i]);
        }
        check(out.frames && out.compact && out.peak,argv[i]);
        if (i <= 3) check(out.frames > 1000 && out.instructions > 100000,"full compiler");
        size_t table = n-16-16*out.frames;
        layout_boundaries(argv[i],table);
        balanced_fuel(argv[i],table-28);
        entry_windows(argv[i]);
        rebased_loads(argv[i]);
        relocation_pairs(argv[i],table);
        split_loads(argv[i]);
        high_page(argv[i]);
        adjacent_loads(argv[i]);
        bss_pages(argv[i]);
        entry_islands(argv[i]);
        full_table(argv[i]);
        mixed_pages(argv[i]);
        crossing_loads(argv[i]);
        profile_contracts(argv[i],table,&out,i <= 3);
        if (i == 2) compiler(table);
        if (i == 4) compact(table,out.peak);
        encoded(argv[i],table);
        incomplete += short_reads(argv[i],n,table);
        Native again;
        check(audit_native(&image,&again) && again.peak == out.peak &&
              again.frames == out.frames && again.entry == out.entry &&
              again.calls == out.calls && again.branches == out.branches &&
              again.instructions == out.instructions && again.compact == out.compact,argv[i]);
        frames += out.frames;
        ops += out.instructions;
        small += out.compact;
    }
    check(exercised == 16,"missing native instruction controls");
    check(rejected >= 3000+incomplete+directory_rejected,"native structural coverage");
    check(incomplete >= 1000 && rejected >= 4500+directory_rejected,"native short reads");
    check(tier_images == 30 && tier_prefixes >= 30*120,"tiered short reads");
    check(elf_headers && abi_headers && elf_headers+abi_headers == tier_images*960,"tier headers");
    check(tight_rows >= 350 && directory_cuts == (tier_images+tight_rows)*16,"tier directory");
    check(transferred == 75 && underfunded && underfunded < transferred,"tier transfers");
    check(package_images == 6 && package_rows >= 700 && package_transfers == 6,"package tiers");
    check(package_prefixes > 200000,"package short reads");
    check(rejected >= 30000+aliases && directory_rejected >= 20000 && reordered,"directory fields");
    check(aliases >= 15000 && rejected >= 45000,"frame start aliases");
    unsigned images = argc-2;
    check(layout_checks == 686*images && shifted_loads == 6*images,"layout fields");
    check(layout_cuts == 18*images && rejected >= 60000,"layout coverage");
    check(fuel_pairs == 372*images && load_windows == 24*images,"load and fuel coverage");
    check(rebased == 6*11*4*images,"rebased load coverage");
    check(rel_pairs == 56*images && section_tails == 65*images,"relative and section fields");
    check(section_starts == 48*images,"startup sections");
    check(adjacent_rejected == 29*2*11*images,"adjacent load coverage");
    check(bss_rejected == 8*6*13*images,"BSS page coverage");
    check(island_rejected == 9*6*12*images,"entry island coverage");
    check(full_rejected == 12*MAX_PH*images,"full RX table coverage");
    check(mixed_rejected == 20*MAX_PH*images,"mixed page coverage");
    check(crossing_rejected == 2*16*3*14*images,"straddling load coverage");
    printf("crossing_load_rejected=%u\n",crossing_rejected);
    check(rejected >= 700000,"native rejection total");
    printf("mixed_page_rejected=%u%c",mixed_rejected,10);
    printf("full_table_rejected=%u%c",full_rejected,10);
    printf("island_rejected=%u%c",island_rejected,10);
    printf("bss_rejected=%u%c",bss_rejected,10);
    printf("adjacent_rejected=%u%c",adjacent_rejected,10);
    printf("high_page_rejected=%u%c",high_rejected,10);
    printf("split_loads=%u startup_sections=%u%c",split_rejected,section_starts,10);
    printf("rebased_loads=%u relocation_pairs=%u section_tails=%u%c",
           rebased,rel_pairs,section_tails,10);
    printf("balanced_fuel=%u load_windows=%u\n",fuel_pairs,load_windows);
    printf("layout_fields=%u shifted_loads=%u layout_cuts=%u\n",
           layout_checks,shifted_loads,layout_cuts);
    printf("frame_start_aliases=%u\n",aliases);
    printf("directory_rejected=%u reordered_frames=%u\n",directory_rejected,reordered);
    printf("package_images=%u package_rows=%u package_transfers=%u package_prefixes=%u\n",
           package_images,package_rows,package_transfers,package_prefixes);
    printf("elf_headers=%u abi_headers=%u directory_cuts=%u\n",elf_headers,abi_headers,directory_cuts);
    printf("tight_rows=%u transferred=%u underfunded=%u\n",tight_rows,transferred,underfunded);
    check(profiles == 48 && measured_rows >= 680 && shortened_rows >= 590,"profile coverage");
    printf("stack_profiles=%u stack_rows=%u frame_pairs=%u%c",profiles,measured_rows,shortened_rows,10);
    printf("tier_images=%u tier_prefixes=%u\n",tier_images,tier_prefixes);
    printf("native_short_reads=%u\n",incomplete);
    printf("native_images=%d native_frames=%u native_ops=%u native_compact=%u native_rejected=%u%c",
           argc-2,frames,ops,small,rejected,10);
    return 0;
}
