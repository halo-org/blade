#include "nf.h"

/* Atomic sectors: bit 0 commit, N home bits (old/new), N redo bits
   (stale/new). A clean transaction starts with all bits clear. One writer,
   arbitrary independent persistence until sync, no torn sector writes. */
enum { PAGES=8, IMAGES=1u<<(2*PAGES+1), JOURNAL=1u };
typedef struct {
    unsigned home, log, latest, uncertain, expected, ack, recovery;
    /* Reachable clean-old, committed and clean-new images in a correct WAL. */
    uint32_t queue[2*(1u<<PAGES)+1];
    uint8_t seen[IMAGES/8];
    Cuts cuts;
} Model;

static int cut(Model *m, int final) {
    /* Every sector changed since the last sync can have either value.
       Enumerating subsets is exact, including repeated writes to a bit. */
    unsigned fixed=m->latest & ~m->uncertain;
    unsigned bits=m->uncertain;
    do {
        unsigned disk=fixed | bits;
        unsigned live=disk & JOURNAL;
        unsigned pages=disk & m->home;
        if (m->recovery) ++m->cuts.recovery;
        else ++m->cuts.commit;
        if (final && live) return 0;
        if (live && (disk & m->log)!=m->log) return 0;
        if (!live && pages && pages!=m->home) return 0;
        unsigned version=!!(live || pages);
        if ((m->ack && !version) || (m->recovery && m->expected!=version)) return 0;
        uint8_t *byte=&m->seen[disk/8];
        uint8_t mask=(uint8_t)(1u<<(disk%8));
        if (!(*byte & mask)) {
            if (m->cuts.images==sizeof m->queue/sizeof *m->queue) return 0;
            *byte|=mask;
            m->queue[m->cuts.images++]=disk;
        }
        if (!bits) break;
        bits=(bits-1)&m->uncertain;
    } while (1);
    return 1;
}

static int write_sector(Model *m, unsigned value) {
    m->uncertain|=m->latest ^ value;
    m->latest=value;
    return cut(m,0);
}

static int sync_cut(Model *m, unsigned enabled) {
    if (!enabled) return 1;
    m->uncertain=0;
    return cut(m,0);
}

static int pages(Model *m, unsigned mask) {
    for (unsigned bit=1; mask; bit<<=1) {
        if (!(mask & bit)) continue;
        if (!write_sector(m,m->latest | bit)) return 0;
        mask^=bit;
    }
    return 1;
}

static int finish(Model *m, unsigned enabled) {
    if (!write_sector(m,m->latest & ~JOURNAL)) return 0;
    if (!enabled) return !((m->latest | m->uncertain) & JOURNAL);
    m->uncertain=0;
    return cut(m,1);
}

Error wal(unsigned n, unsigned barriers, Cuts *result) {
    if (!result || !n || n>PAGES || barriers>ALL_SYNC) return BAD_LOG;
    Model m={0};
    m.home=((1u<<n)-1)<<1;
    m.log=m.home<<n;
    if (!cut(&m,0) || !pages(&m,m.log) || !sync_cut(&m,barriers & LOG) ||
        !write_sector(&m,m.latest | JOURNAL) || !sync_cut(&m,barriers & MARK)) return BAD_LOG;
    m.ack=1;
    if (!cut(&m,0) || !pages(&m,m.home) || !sync_cut(&m,barriers & INSTALL) ||
        !finish(&m,barriers & CLEAR)) return BAD_LOG;
    /* Fixed point over cuts of every recovery, including re-crashes. A
       valid image determines its visible version, so deduplication is exact. */
    m.recovery=1;
    m.ack=0;
    for (unsigned i=0; i<m.cuts.images; ++i) {
        m.latest=m.queue[i];
        m.uncertain=0;
        m.expected=!!(m.latest & (JOURNAL | m.home));
        if (!cut(&m,0)) return BAD_LOG;
        if (m.latest & JOURNAL) {
            if (!pages(&m,m.home) || !sync_cut(&m,barriers & REPLAY) ||
                !finish(&m,barriers & CLEAN)) return BAD_LOG;
        }
    }
    *result=m.cuts;
    return OK;
}
