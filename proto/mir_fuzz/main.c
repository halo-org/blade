#include "mir.h"

#include <errno.h>
#include <inttypes.h>
#include <string.h>
#include <time.h>

static double now(void)
{
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC, &t));
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static void report(const Program *p, const Input *in, Mode mode)
{
    Output ref = interpret(p, in);
    Output out = execute(p, in, mode);
    dump(p, in);
    printf("return: ref=0x%" PRIx64 " backend=0x%" PRIx64 "\n", ref.result, out.result);
    for (unsigned i = 0; i < WORDS; ++i)
        if (out.mem[i] != ref.mem[i])
            printf("mem[%u]: ref=0x%" PRIx64 " backend=0x%" PRIx64 "\n",
                   i, ref.mem[i], out.mem[i]);
}

static int replay(Word seed, Mode mode)
{
    Program p = {0};
    Input in;
    generate(seed, &p, &in);
    CHECK(valid(&p));
    printf("seed=%" PRIu64 " mode=%s instructions=%u\n", seed, mode_name[mode], size(&p));
    report(&p, &in, mode);
    Output ref = interpret(&p, &in);
    Output out = execute(&p, &in, mode);
    if (!differs(&ref, &out)) return 0;
    if (mode == CORRECT) return 1;
    shrink(&p, &in, mode);
    printf("reduced instructions=%u\n", size(&p));
    report(&p, &in, mode);
    return 0;
}

static void campaign(unsigned count, Word first, bool all)
{
    Program p = {0};
    Input in;
    uint64_t hits[OPS] = {0};
    double start = now();
    for (unsigned i = 0; i < count; ++i) {
        Word seed = first + i;
        generate(seed, &p, &in);
        if (!valid(&p)) {
            fprintf(stderr, "invalid generator output seed=%" PRIu64 "\n", seed);
            exit(1);
        }
        Output ref = interpret(&p, &in);
        Output clean = execute(&p, &in, CORRECT);
        if (differs(&ref, &clean)) {
            fprintf(stderr, "unexpected difference seed=%" PRIu64 "\n", seed);
            report(&p, &in, CORRECT);
            exit(1);
        }
        for (unsigned j = 0; j < p.count; ++j)
            for (Id k = 2; k < p.fn[j].end; ++k) ++hits[p.fn[j].rows[k].op];
    }
    double baseline = now() - start;
    for (Op op = 0; op < OPS; ++op) CHECK(hits[op]);
    printf("programs=%u programs_per_sec=%.0f baseline_seconds=%.6f\n", count,
           count / baseline, baseline);

    unsigned caught = 0, total = 0, failures[MODES] = {0};
    uint64_t reductions = 0, sum = 0;
    unsigned worst = 0;
    start = now();
    for (unsigned i = 0; i < count; ++i) {
        Word seed = first + i;
        generate(seed, &p, &in);
        CHECK(valid(&p));
        Output ref = interpret(&p, &in);
        for (Mode mode = CORRECT + 1; mode < MODES; ++mode) {
            Output out = execute(&p, &in, mode);
            if (!differs(&ref, &out)) continue;
            bool first_hit = failures[mode]++ == 0;
            if (first_hit || all) {
                Program small = p;
                shrink(&small, &in, mode);
                if (first_hit || size(&small) > 10)
                    printf("mode=%s seed=%" PRIu64 " original=%u shrunk=%u\n",
                           mode_name[mode], seed, size(&p), size(&small));
                if (size(&small) > 10) {
                    report(&small, &in, mode);
                    exit(1);
                }
                if (first_hit) {
                    total += size(&small);
                    ++caught;
                }
                ++reductions;
                sum += size(&small);
                if (worst < size(&small)) worst = size(&small);
            }
        }
    }
    double elapsed = now() - start;
    for (Mode mode = CORRECT + 1; mode < MODES; ++mode)
        printf("mode=%s divergences=%u\n", mode_name[mode], failures[mode]);
    printf("injected_bugs_caught_pct=%.2f avg_shrunk_insts=%.2f mutation_seconds=%.6f\n",
           caught * 100.0 / (MODES - 1), caught ? (double)total / caught : 0, elapsed);
    CHECK(caught == MODES - 1);
    printf("reductions=%" PRIu64 " mean_reduced_rows=%.5f max_reduced_rows=%u\n",
           reductions, (double)sum / reductions, worst);
}

static Word number(const char *arg)
{
    char *end;
    errno = 0;
    Word n = strtoull(arg, &end, 0);
    if (errno || *end || end == arg || *arg == '-') {
        fprintf(stderr, "invalid number: %s\n", arg);
        exit(2);
    }
    return n;
}

int main(int argc, char **argv)
{
    if (argc == 1) {
        campaign(10000, 0, false);
        return 0;
    }
    if (argc == 4 && !strcmp(argv[1], "replay")) {
        for (Mode mode = CORRECT; mode < MODES; ++mode)
            if (!strcmp(argv[3], mode_name[mode])) return replay(number(argv[2]), mode);
    }
    if (argc == 4 && (!strcmp(argv[1], "campaign") || !strcmp(argv[1], "audit"))) {
        Word count = number(argv[2]);
        if (count && count <= UINT32_MAX) {
            campaign(count, number(argv[3]), !strcmp(argv[1], "audit"));
            return 0;
        }
    }
    fprintf(stderr, "usage: %s [campaign|audit COUNT FIRST_SEED | replay SEED MODE]\nmodes:", argv[0]);
    for (Mode mode = CORRECT; mode < MODES; ++mode) fprintf(stderr, " %s", mode_name[mode]);
    fputc('\n', stderr);
    return 2;
}
