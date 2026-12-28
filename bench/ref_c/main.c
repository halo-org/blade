#define _POSIX_C_SOURCE 200809L
#include "bench.h"
#include "timer.h"
#include <inttypes.h>
#include <sys/stat.h>

int main(int argc, char **argv) {
    enum { samples = 5 };
    uint64_t times[samples];
    check(argc == 1 || argc == 5, "expected workload, variant, compile_ms and format");
    if (argc == 5) {
        check(!strcmp(argv[4], "--csv") || !strcmp(argv[4], "--json"), "invalid format");
    }
    /* An untimed warmup faults in output pages; verify it like every sample. */
    for (int i = -1; i < (argc == 1 ? 0 : samples); ++i) {
        prepare();
        uint64_t start = now_ns();
        run();
        uint64_t end = now_ns();
        check(end > start, "nonpositive runtime");
        uint64_t sum = checksum();
        if (sum != workload.expected) {
            fprintf(stderr, "%s: expected %016" PRIx64 ", got %016" PRIx64 "\n",
                    argv[0], workload.expected, sum);
            return 1;
        }
        if (i >= 0) times[i] = end - start;
    }
    if (argc == 1) {
        printf("ok %016" PRIx64 "\n", workload.expected);
        return 0;
    }
    struct stat info;
    check(stat(argv[0], &info) == 0, "cannot stat benchmark executable");
    double ms = median_ms(times, samples);
    /* Keep compile_ms verbatim: the native scoreboard passes the sentinel "0". */
    const char *csv = "%s,%s,%" PRIu64 ",%s/s,%016" PRIx64 ",%.6f,%.6f,%jd,%s\n";
    const char *json = "{\"workload\":\"%s\",\"variant\":\"%s\",\"items\":%" PRIu64
        ",\"unit\":\"%s/s\",\"checksum\":\"%016" PRIx64 "\",\"runtime_ms\":%.6f,"
        "\"throughput\":%.6f,\"binary_bytes\":%jd,\"compile_ms\":%s}\n";
    printf(strcmp(argv[4], "--json") == 0 ? json : csv,
           argv[1], argv[2], workload.items, workload.unit, workload.expected,
           ms, workload.items * 1000.0 / ms, (intmax_t)info.st_size, argv[3]);
}
