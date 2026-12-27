/* Test the structural auditor on fresh images, never executing edited bytes.
   Keep the same parsed RX segment: all edits are in its content after the
   program header. The CLI separately reparses each control from scratch. */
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
static void change(const char *name, size_t at, const uint8_t *bytes, unsigned n) {
    uint8_t original[16];
    check(at >= 120 && at < image.length && n <= sizeof original && n <= image.length-at,name);
    memcpy(original,file+at,n);
    memcpy(file+at,bytes,n);
    Native out;
    check(audit_native(&image,&out) == !name,name ? name : "balanced compact loop");
    if (name) {
        ++rejected;
        if (directory) {
            char path[1024];
            int size = snprintf(path,sizeof path,"%s/%s",directory,name);
            check(size > 0 && (size_t)size < sizeof path,name);
            FILE *f = fopen(path,"wbx");
            check(f && fwrite(file,1,image.length,f) == image.length && !fclose(f),name);
        }
    }
    memcpy(file+at,original,n);
}
static void replace(const char *name, size_t at, unsigned n, uint64_t v) {
    uint8_t bytes[8];
    check(n <= sizeof bytes,name);
    for (unsigned i = 0; i < n; ++i) bytes[i] = v >> (8*i);
    change(name,at,bytes,n);
}
static size_t locate(uint64_t pattern, unsigned width, size_t table) {
    for (size_t i = 198; i+width <= table-28; ++i)
        if (le(file+i,width) == pattern) return i;
    check(0,"missing compiler instruction witness");
    return 0;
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
    size_t feature = locate(0xa9f87e0f4466,6,table);
    replace("feature-fallback",feature+12,4,1);
}
static void compact(size_t table, uint64_t peak) {
    size_t start = le(file+table,4), next = le(file+table+16,4);
    check(start == 198 && next >= start+24 && file[start+5] == 0x83,"compact entry");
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
    BODY("stack-write",0x48,0x89,0xc4,0xc9,0xc3);
#undef BODY
}

int main(int argc, char **argv) {
    check(argc >= 8,"expected directory or -, Release, Dev, specialization, examples");
    if (strcmp(argv[1],"-")) directory = argv[1];
    unsigned frames = 0, ops = 0, small = 0;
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
        if (i == 2) compiler(table);
        if (i == 4) compact(table,out.peak);
        Native again;
        check(audit_native(&image,&again) && again.peak == out.peak,argv[i]);
        frames += out.frames;
        ops += out.instructions;
        small += out.compact;
    }
    printf("native_images=%d native_frames=%u native_ops=%u native_compact=%u native_rejected=%u%c",
           argc-2,frames,ops,small,rejected,10);
    return 0;
}
