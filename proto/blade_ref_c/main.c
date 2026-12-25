#include "ir.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

_Noreturn void reject(int node, const char *reason, uint64_t left, uint64_t right) {
    fprintf(stderr, "{\"error\":\"%s\",\"offset\":%d,\"counterexample\":{\"input\":%u,"
                    "\"left\":%" PRIu64 ",\"right\":%" PRIu64 "}}\n",
            reason, ast[node].offset, witness, left, right);
    exit(1);
}

static void save(const char *name, const void *bytes, size_t n, bool executable) {
    char tmp[4096];
    if (snprintf(tmp, sizeof tmp, "%s.XXXXXX", name) >= (int)sizeof tmp)
        reject(0, "path.limit", 0, 0);
    int fd = mkstemp(tmp);
    if (fd < 0) reject(0, "output.open", 0, 0);
    if (write(fd, bytes, n) != (ssize_t)n || fchmod(fd, executable ? 0755 : 0644) ||
        close(fd) || rename(tmp, name)) {
        unlink(tmp);
        reject(0, "output.write", n, 0);
    }
}

int main(int argc, char **argv) {
    const char *source = NULL, *output = NULL, *emit = "elf";
    Tier tier = DEV;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--mode=dev")) tier = DEV;
        else if (!strcmp(argv[i], "--mode=release")) tier = RELEASE;
        else if (!strncmp(argv[i], "--emit=", 7)) emit = argv[i] + 7;
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) output = argv[++i];
        else if (argv[i][0] != '-' && !source) source = argv[i];
        else reject(0, "usage", i, 0);
    }
    bool image = !strcmp(emit, "elf"), audit = !strcmp(emit, "audit");
    if (!source || (image && !output) || (!image && !audit && strcmp(emit, "trust-manifest")) ||
        (output && !strcmp(source, output))) reject(0, "usage", 0, 0);
    static unsigned char elf[IMAGE_MAX];
    static char bytes[SOURCE_MAX+1];
    FILE *in = fopen(source, "rb");
    if (!in) reject(0, "input.open", 0, 0);
    size_t length = fread(bytes, 1, sizeof bytes, in);
    if (ferror(in) || fclose(in) || length > SOURCE_MAX) reject(0, "input.read", length, SOURCE_MAX);
    read_s1(bytes, length);
    derive();
    verify();
    Image code;
    if (compile(&mir, tier, &code)) reject(0, "backend", 0, 0);
    size_t n = pack_elf(elf, code.mem, code.bytes);
    if (tier == RELEASE) symbolic(&mir.fn[0], code.mem, code.bytes);
    validate_elf(elf, n);
    size_t kernel_offset = n - code.bytes;
    Stats stats = code.stats;
    dispose(&code);

    char src[65], binary[65], report[2048];
    sha_hex(src, bytes, length);
    sha_hex(binary, elf, n);
    int len = snprintf(report, sizeof report,
        "{\"kind\":\"%s\",\"mode\":\"%s\",\"source_sha256\":\"%s\",\"elf_sha256\":\"%s\","
        "\"entry\":\"argc-1\",\"inputs\":%d,\"functions\":%d,\"elf_bytes\":%zu,"
        "\"kernel_offset\":%zu,\"obligations\":%u,\"checked_certificates\":%u,\"isa_steps\":%u,\"t27_bytes\":%u,"
        "\"optimizations\":{\"gvn\":%u,\"licm\":%u,\"fold\":%u,\"bounds\":%u,\"dce\":%u,\"spills\":%u},"
        "\"proof_scope\":\"all admitted inputs of closed S1 module\","
        "\"trusted\":[\"S1 lowering\",\"finite VCGen\",\"T20 checker\",\"K3\","
        "\"x86 model\",\"Linux stack and exit ABI\",\"SHA256\"]}\n",
        audit ? "audit" : "trust-manifest", tier == RELEASE ? "release" : "dev", src, binary,
        domain, mir.n, n, kernel_offset, obligations, certificates, machine_steps, symbol_bytes,
        stats.common, stats.hoisted, stats.folded, stats.bounds, stats.dead, stats.spills);
    if (len < 0 || len >= (int)sizeof report) reject(0, "report", 0, 0);
    if (image) {
        if (tier == RELEASE) {
            char sidecar[4096];
            if (snprintf(sidecar, sizeof sidecar, "%s.trust.json", output) >= (int)sizeof sidecar ||
                !strcmp(sidecar, source)) reject(0, "manifest.path", 0, 0);
            save(sidecar, report, len, false);
        }
        save(output, elf, n, true);
    } else if (output) save(output, report, len, false);
    else fputs(report, stdout);
    return 0;
}
