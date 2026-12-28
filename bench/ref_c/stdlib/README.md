# Compare stdlib workloads with GCC

From the repository root, run:

    bench/ref_c/stdlib.sh --check
    bench/ref_c/stdlib.sh --pairs 21

The first command checks all 18 workloads once. It needs GCC but not
`taskset`. The second command also measures performance on CPU 5. Set `CPU`
to another allowed CPU number if needed. Pinning must succeed. Both
commands take an optional build directory as the last argument and build
the compilers there if missing. The default is `build`.

The runner compiles the existing [parsers](../../std/parsers.blade),
[crypto_encode](../../std/crypto_encode.blade) and [crypto](../../std/crypto.blade)
benchmarks with checked Release builds. Dev and Release both verify the
executables. GCC compiles the driver and kernels separately at `-O3` without
LTO so repeated calls on the same data still produce full outputs.

Each implementation checks its own expected checksums. The runner also
compares the hexadecimal strings and checks the byte rate against the
elapsed time and workload size. Missing or duplicate selected rows fail.
It checks the warmup and every timed pair before publishing any results.

## Read the report

After one warmup the runner alternates Blade first and GCC first. Each
interval includes the checksum fold but not setup, process startup or
round-trip checks. The `_ns` columns give median nanoseconds. The `_Bps`
columns give bytes per second at those medians. `speedup` is the median
of GCC time divided by Blade time within each pair. Values above one
favor Blade.

The rows compare work on the same inputs, not equivalent API guarantees.
The C parsers consume complete buffers rather than supporting incremental
reads. RESP counts the whole frame but skips over the bulk payload using
its length. The C codecs use lookup tables and the crypto references assume
whole blocks. They are not constant-time implementations. Do not use them
for secrets.
