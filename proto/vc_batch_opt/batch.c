#define _POSIX_C_SOURCE 200809L
#include "bundle.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define REQUIRE(expr) do { if (!(expr)) { fprintf(stderr,"batch.c:%d: %s\n", __LINE__, #expr); exit(1); } } while (0)
#ifndef THREADS
#define THREADS 8
#endif

enum { CACHE_CAP=16384, BUCKETS=32768, FN_CAP=1024, GROUP=16, RUNS=7 };
typedef struct { Request q; unsigned start, len; } Entry;
typedef struct { bool used; Digest key; uint16_t vc[PER_FUNCTION]; } CachedFunction;
static struct {
    unsigned count;
    atomic_uint used;
    uint16_t bucket[BUCKETS];
    CachedFunction fn[FN_CAP];
    Entry entry[CACHE_CAP];
    int word[WORDS];
} cache;

static void reset(void) {
    cache.count = 0;
    atomic_store(&cache.used, 0);
    memset(cache.bucket,0,sizeof cache.bucket);
    memset(cache.fn,0,sizeof cache.fn);
}

/* VC keys are the exact semantic tuple, not a truncated hash. The hash
 * only chooses the initial bucket. Assign jobs in first-occurrence order. */
static bool intern(Request q, uint16_t *id) {
    uint32_t h = (q.family*0x9e3779b1u + q.width)*0x85ebca6bu + q.arg;
    h = (h ^ (h >> 16)) * 0xc2b2ae35u;
    unsigned b = (h >> 8) % BUCKETS;
    while (cache.bucket[b]) {
        *id = cache.bucket[b]-1;
        if (!memcmp(&q,&cache.entry[*id].q,sizeof q)) return true;
        b = (b+1) % BUCKETS;
    }
    if (cache.count == CACHE_CAP) return false;
    *id = cache.count++;
    cache.bucket[b] = *id+1;
    cache.entry[*id].q = q;
    return true;
}

typedef struct {
    const Program *p;
    Bundle *out;
    uint16_t order[TOTAL];
    unsigned jobs, hits;
} Plan;

static bool prepare(Plan *plan, bool dedup) {
    unsigned initial = cache.count;
    for (unsigned i = 0; i < FUNCTIONS; ++i) {
        Digest key = function_key(plan->p,i);
        plan->out->key[i] = key;
        const Function *f = &plan->p->fn[i];
        uint16_t *ids = plan->order + i*PER_FUNCTION;
        if (!dedup) {
            for (unsigned j = 0; j < PER_FUNCTION; ++j) {
                ids[j] = cache.count++;
                cache.entry[ids[j]].q = f->goal[j];
            }
            continue;
        }
        unsigned b = (key.bytes[0] | key.bytes[1]<<8) % FN_CAP;
        unsigned scanned = 0;
        while (cache.fn[b].used && !same(cache.fn[b].key,key)) {
            if (++scanned == FN_CAP) return false;
            b = (b+1) % FN_CAP;
        }
        CachedFunction *row = &cache.fn[b];
        if (row->used) ++plan->hits;
        else {
            for (unsigned j = 0; j < PER_FUNCTION; ++j)
                if (!intern(f->goal[j], &row->vc[j])) return false;
            row->key = key;
            row->used = true;
        }
        memcpy(ids,row->vc,sizeof row->vc);
    }
    plan->jobs = cache.count-initial;
    return true;
}

/* Workers share only immutable queries, disjoint result slots and a
 * bump arena. Pool order never affects serialized offsets or proof IDs. */
enum Phase { PROVE, REPLAY, STOP };
static struct {
    pthread_t thread[THREADS-1];
    pthread_barrier_t barrier;
    enum Phase phase;
    const Plan *plan;
    atomic_uint next;
    atomic_bool failed;
    unsigned end;
} pool;

static bool solve_one(unsigned id) {
    Entry *e = &cache.entry[id];
    const int *src = prove(e->q,&e->len);
    if (!src) return false;
    e->start = atomic_fetch_add_explicit(&cache.used,e->len,memory_order_relaxed);
    if (e->start > WORDS-e->len) return false;
    memcpy(cache.word+e->start,src,e->len*sizeof(int));
    return true;
}

static bool publish_one(const Plan *p, unsigned id) {
    const Entry *e = &cache.entry[p->order[id]];
    memcpy(p->out->word+p->out->offset[id],cache.word+e->start,e->len*sizeof(int));
    return replay_one(p->p,p->out,id);
}

static void work(void) {
    for (;;) {
        unsigned first = atomic_fetch_add_explicit(&pool.next,GROUP,memory_order_relaxed);
        if (first >= pool.end) break;
        for (unsigned j = first; j < pool.end && j < first+GROUP; ++j) {
            bool ok = pool.phase == PROVE ? solve_one(j)
                        : publish_one(pool.plan,j);
            if (!ok) atomic_store_explicit(&pool.failed,true,memory_order_relaxed);
        }
    }
}

static void rendezvous(void) {
    int rc = pthread_barrier_wait(&pool.barrier);
    REQUIRE(!rc || rc == PTHREAD_BARRIER_SERIAL_THREAD);
}

static void *worker(void *unused) {
    (void)unused;
    for (;;) {
        rendezvous();
        if (pool.phase == STOP) return NULL;
        work();
        rendezvous();
    }
}

static void launch(void) {
    _Static_assert(THREADS > 1 && THREADS <= 64, "invalid pool size");
    REQUIRE(!pthread_barrier_init(&pool.barrier,NULL,THREADS));
    for (unsigned i = 1; i < THREADS; ++i)
        REQUIRE(!pthread_create(&pool.thread[i-1],NULL,worker,NULL));
}

static void shutdown(void) {
    pool.phase = STOP;
    rendezvous();
    for (unsigned i = 1; i < THREADS; ++i) REQUIRE(!pthread_join(pool.thread[i-1],NULL));
    REQUIRE(!pthread_barrier_destroy(&pool.barrier));
}

static bool dispatch(Plan *p, enum Phase phase, bool parallel, unsigned start, unsigned end) {
    if (start == end) return true;
    pool.phase = phase;
    pool.plan = p;
    pool.end = end;
    atomic_store(&pool.next,start);
    atomic_store(&pool.failed,false);
    if (parallel) rendezvous();
    work();
    if (parallel) rendezvous();
    return !atomic_load(&pool.failed);
}

/* Freeze output ranges before workers write and replay each occurrence,
 * including cache hits. Never publish or reuse a failed batch. */
static bool build(Plan *p, bool dedup, bool parallel, bool cold) {
    if (cold || !dedup) reset();
    p->hits = 0;
    unsigned start = cache.count;
    if (!prepare(p,dedup) || !dispatch(p,PROVE,parallel,start,cache.count)) goto fail;
    Bundle *b = p->out;
    b->magic = MAGIC;
    b->count = TOTAL;
    b->offset[0] = 0;
    for (unsigned i = 0; i < TOTAL; ++i) {
        const Entry *e = &cache.entry[p->order[i]];
        if (e->len > WORDS-b->offset[i] || e->start > WORDS-e->len) goto fail;
        b->offset[i+1] = b->offset[i]+e->len;
    }
    if (dispatch(p,REPLAY,parallel,0,TOTAL)) return true;
fail:
    reset();
    p->out->magic = 0;
    return false;
}

static Program base, edited;
static Bundle single, other, edited_ref;
static double now(void) {
    struct timespec t;
    REQUIRE(!clock_gettime(CLOCK_MONOTONIC,&t));
    return t.tv_sec*1000.0 + t.tv_nsec*1e-6;
}
static bool identical(const Bundle *a, const Bundle *b) {
    return bytes(a) == bytes(b) && !memcmp(a,b,bytes(a));
}
static void save(const char *path, const Bundle *b) {
    FILE *f = fopen(path,"wb");
    REQUIRE(f && fwrite(b,1,bytes(b),f) == bytes(b) && !fclose(f));
}
static double timed(Plan *p, bool dedup, bool parallel, bool cold) {
    double t = now();
    REQUIRE(build(p,dedup,parallel,cold));
    return now()-t;
}
static void median(const char *label, double x[RUNS]) {
    for (unsigned i = 1; i < RUNS; ++i) {
        double v = x[i];
        unsigned j = i;
        while (j && v < x[j-1]) { x[j] = x[j-1]; --j; }
        x[j] = v;
    }
    printf("%s=%.3f\n",label,x[RUNS/2]);
}

static void negatives(void) {
    /* Each weakened precondition or lost write is a counterexample. */
    for (int i = 0; i < FAMILIES; ++i) {
        Request q = base.fn[0].goal[i];
        unsigned length;
        const int *proof = prove(q,&length);
        REQUIRE(proof && verify(q,proof,length));
        q.family |= WEAKEN;
        REQUIRE(!verify(q,proof,length));
        REQUIRE(has_counterexample(q));
    }
    /* An imported contract changes both dependent keys. A body-only
     * change invalidates its own key, not the importing function. */
    Digest key = function_key(&base,0), caller = function_key(&base,1);
    base.fn[0].goal[0].arg++;
    REQUIRE(!same(key,function_key(&base,0)) && same(caller,function_key(&base,1)));
    base.fn[0].goal[0].arg--;
    base.fn[0].precondition++;
    REQUIRE(!same(key,function_key(&base,0)) && !same(caller,function_key(&base,1)));
    base.fn[0].precondition--;

    Plan plan = {.p=&edited,.out=&other};
    REQUIRE(build(&plan,true,true,false) && plan.hits == FUNCTIONS && !plan.jobs);
    cache.word[cache.entry[plan.order[17]].start] = 0;
    REQUIRE(!build(&plan,true,true,false) && !other.magic && !cache.count);
    edited.fn[0].goal[0].family |= WEAKEN;
    REQUIRE(!build(&plan,true,true,true) && !other.magic && !cache.count);
}

int main(void) {
    generate(&base,0);
    generate(&edited,5);
    double t = now();
    launch();
    printf("threads=%d startup_ms=%.3f\n",THREADS,now()-t);
    Plan first = {.p=&base,.out=&single};
    Plan test = {.p=&base,.out=&other};
    Plan edit = {.p=&edited,.out=&other};
    Plan reference = {.p=&edited,.out=&edited_ref};
    REQUIRE(build(&reference,false,true,true));
    double cold[RUNS], parallel[RUNS], dedup[RUNS], cached[RUNS], delta[RUNS];
    unsigned unique = 0;
    for (unsigned trial = 0; trial < RUNS; ++trial) {
        cold[trial] = timed(&first,false,false,true);
        REQUIRE(first.jobs == TOTAL);
        parallel[trial] = timed(&test,false,true,true);
        REQUIRE(test.jobs == TOTAL && identical(&single,&other));
        if (!trial) save("parallel.bvc",&other);
        dedup[trial] = timed(&test,true,false,true);
        REQUIRE(test.jobs < TOTAL && !test.hits && identical(&single,&other));
        unique = test.jobs;
        cached[trial] = timed(&test,true,true,true);
        REQUIRE(test.jobs == unique && identical(&single,&other));
        delta[trial] = timed(&edit,true,true,false);
        REQUIRE(edit.hits == FUNCTIONS-5 && edit.jobs == 20 && identical(&edited_ref,&other));
    }
    REQUIRE(single.offset[TOTAL] != other.offset[TOTAL]
            || memcmp(single.word,other.word,single.offset[TOTAL]*sizeof(int)));
    save("single.bvc",&single);
    save("edited.bvc",&other);
    printf("trials=%d obligations=%d unique=%u bytes=%zu edit_hits=%u edit_jobs=%u\n",
           RUNS,TOTAL,unique,bytes(&single),edit.hits,edit.jobs);
    median("cold_10k_vcs_ms",cold);
    median("parallel_10k_vcs_ms",parallel);
    median("dedup_10k_vcs_ms",dedup);
    median("parallel_dedup_ms",cached);
    median("incr_edit_5fns_ms",delta);
    negatives();
    shutdown();
    puts("deterministic_exact=1");
}
