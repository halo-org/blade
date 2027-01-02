# Proof latency

Use a bootstrapped compiler from the same checkout as the sources. On Linux, run:

	./bootstrap.sh build
	python3 bench/proof_latency.py --only sort --trials 9
	python3 bench/proof_latency.py --json build/latency.json

Each row reports the median after one discarded warmup. Use the same CPU affinity
for comparisons. CLI measurements include process startup, source loading and
shutdown. They do not include the Python setup that creates or edits a temporary
source file. Cold means no proof cache, not a cold filesystem.

## Workloads

| Name | Compile | Prove |
| --- | --- | --- |
| sort | SortProof with an entry point calling its two exports | SortProof |
| zlib | DeflateCore with its raw codec adapters | DeflateCore |
| exprc | Machine with the Linux expression compiler | Machine |
| std | The standard library benchmark suite | CompressProof, Order, SortProof and ConsensusProof together |
| compiler | All compiler modules | All compiler modules |

The **public_build** row runs the ordinary build command. The separate
**bootstrap_compile** row uses the internal release path to measure code
generation independently of the public proof gate. The application workloads
add nonfunctional resource checks. The isolated resident runner uses the
internal development build with the same resource checks.
The **verify** row checks the bootstrap image in a separate process. The
harness also verifies each successful public build outside the timed interval.

The std tree probes try every standard library module together with the
FizzBuzz App required by the host entry points. This is a stress test, not necessarily a linkable application.

A public build or tree probe that stops on a compiler diagnostic reports the
exit code, diagnostic and **time to first failure**, not a successful latency.
Use `--strict`
to return a nonzero status after reporting any such failures. An unexpected
failure in a regular workload always stops the benchmark.

## Proof rows

- **cold** runs the proof command on a complete module with no cache.
- **edit** starts with a newly primed directory for each trial. One function
  body changes without changing its contract. Both hits and misses are required.
- **unchanged_disk** starts a new compiler process with a primed directory.
  Every obligation must be a hit. This still includes parsing, ghost checking,
  verification condition generation and cache I/O.
- **resident_replay** measures only the unchanged in-memory session for
  SortProof. It is not a second CLI latency measurement.

The resident runner is a benchmark, not an alternate verification command. It
reads the same SortProof source and a complete, primed BPT2 table. It prepares
conditions in declaration order, pairs each one with an unused certificate by
context digest and successful driver replay, and loads it into a RAM session.
The count must match both the table and the compiler's cold result. A missing
or mismatched certificate stops the runner before it reports a time.

The timed interval includes RAM key lookup, restoring the frozen context and
full driver replay, including kernel checks, proof commands and induction
closure. Parsing, lowering, key generation, search, disk access and the first
validation are outside this interval. The runner supports this single source
fixture with at most 128 conditions, no separate proof declarations and no
forward proof dependencies. If the fixture changes, update the runner rather
than timing a subset of its conditions.
