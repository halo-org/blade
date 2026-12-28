# Standard library benchmarks

From the repository root on x86-64 Linux:

```sh
./bootstrap.sh build
build/blade_rel build --std bench/std/suite.blade -o build/std-bench
build/blade_rel verify build/std-bench
build/std-bench --check
build/std-bench
```

`--check` runs each workload once and prints deterministic checksums. Without
it, the same pass warms up the workload before five timed runs. Every pass
must match the expected checksum or the program exits nonzero.

Each output line is an S-expression. `median-ns` measures the entire workload,
including data generation and checksum computation but not printing.
`per-second` divides the units below by that median duration in seconds. For
comparisons, use the same machine and pin the program to the same CPU.

| Workload | Units per pass | Input |
| --- | ---: | --- |
| json-docs | 8,192 documents | Nested object with arrays, numbers, strings, a boolean and null |
| ring-bytes | 2,097,152 bytes delivered | 1 KiB writes and reads wrapping a 4,093-byte ring |
| sort-u64-keys | 131,072 keys | 128 batches of 1,024 pseudorandom keys |
| sort-by-records | 65,536 records | 16 batches of 4,096 events ordered by key, then ID |
| map-ops | 262,144 operations | 32 rounds of 3,072 inserts, 1,024 deletes and 4,096 lookups |
| utf8-bytes | 1,048,576 bytes | 256 mixed-width 4 KiB messages, half with an invalid last byte |
| seq-items | 1,048,576 input items | 128 filter-map-fold passes with different cutoffs |
