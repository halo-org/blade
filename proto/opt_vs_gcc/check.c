#include "compiler.h"
#include <stdio.h>
#include <stdlib.h>

static void require(bool yes) { if (!yes) abort(); }

int main(void) {
    Code g;
    Plan p;
    uint8_t buf[MAX_CODE];
    for (int i = 0; i < WORKLOADS; ++i) {
        Loop l = program(i,4096);
        require(schedule(l,true,&p));
        require(release(l,true,&g,buf));
        require(g.x.n < MAX_CODE && g.stats.bounds >= p.guards);
        if (i == QUICK || i == SCAN) {
            Stats s = g.stats;
            require(s.inlined && s.common && s.hoisted && s.folded && s.dead);
            require(s.increments == 1 && s.bounds == p.guards+1);
        }
        --l.x.bytes;
        require(!schedule(l,true,&p));
        l = program(i,4096);
        --l.memory;
        require(!schedule(l,true,&p));
        l = program(i,4096);
        l.y.offset = 0;
        require(!schedule(l,true,&p));
        require(!schedule(program(i,UINT32_MAX),true,&p));
        require(!schedule(program(i,0),true,&p));
        if (i != QUICK) require(!schedule(program(i,4095),true,&p));
    }
    require(schedule(program(DOT,32),true,&p));
    p.offset[0] = 32;
    require(!same_lanes(&p));
    p.offset[0] = 1;
    require(!same_lanes(&p));
    puts("SSA transformations, allocation bounds, alias and lane checks passed");
}
