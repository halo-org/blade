#!/bin/sh
# Times cover reading the source through writing a complete executable.
# Each fixed parser is mandatory: auto fallback is disabled for these runs.
set -eu
tool=$(realpath "$1")
command=$2
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cd "$dir"
"$tool" generate 10000 bank expected
test "$(wc -l < bank)" -eq 250000
"$tool" format bank > canonical
cmp bank canonical
"$tool" parity bank
# Baseline uses scalar parsing and iteration-by-iteration proof. The
# three measured parsers share the summary certificate and proof replay.
"$tool" "$command" bank baseline.elf baseline > baseline.log
cat baseline.log
for mode in scalar sse2 avx2; do
    "$tool" "$command" bank "$mode.elf" "$mode" > "$mode.log"
    grep -q '^loc_compiled=250000 .* functions=10000 .* vcs=126662 ' "$mode.log"
    cmp baseline.elf "$mode.elf"
    "./$mode.elf" > actual
    cmp expected actual
    cat "$mode.log"
done
awk -F= '/^parser=/{p=$2} /^total_dev_ms=/{split($2,v," "); print p "_ms=" v[1]}
    /^peak_rss_mb=/ && $2>peak {peak=$2} END {print "max_compile_rss_mb=" peak}' baseline.log scalar.log sse2.log avx2.log
echo 'PASS: scalar/SSE2/AVX2 tree parity, identical ELFs and native results'
