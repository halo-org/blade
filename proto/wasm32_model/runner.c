#include "model.h"
#include <inttypes.h>
#include <stdio.h>

/* Stream of length-delimited modules, each with a nullary 'run' export. */
int main(void) {
    static Module m;
    static uint8_t buf[65536];
    const char *status[] = {"ok","unreachable","zero","overflow","bounds","limit"};
    for (;;) {
        uint8_t size[4];
        size_t got = fread(size,1,4,stdin);
        if (!got && feof(stdin)) return 0;
        if (got != 4) return 1;
        uint32_t len = 0;
        for (unsigned j=0; j<4; ++j) len |= (uint32_t)size[j] << (8*j);
        if (len > sizeof(buf) || fread(buf,1,len,stdin) != len) return 1;
        if (!decode(&m,buf,len)) {
            puts("invalid");
            continue;
        }
        const Type *type = &m.fn[m.entry].sig;
        if (type->n || (type->result != I32 && type->result != I64)) return 1;
        Value out;
        Status rc = execute(&m,NULL,&out);
        if (rc == OK) printf("%" PRIu64 "\n",out.lo);
        else puts(status[rc]);
    }
}
