# Parallel log processing

Scan 512 KiB of access logs with 1, 2, 4 and 8 workers on Linux x86-64.
The caller owns the input and seven worker stacks. No heap is needed.
The benchmark checks the number of threads started, so a sandbox that
blocks `clone` or `futex` cannot silently produce sequential timings.

Run from the repository root after building Blade:

```sh
d=examples/parallel_bytes
build/blade audit --strict --nonfunc --std "$d/core.blade" "$d/check.blade"
build/blade audit --status --nonfunc --std "$d/core.blade" "$d/main.blade"
build/blade build --nonfunc --std "$d/core.blade" "$d/main.blade" -o /tmp/parallel_bytes
build/blade verify /tmp/parallel_bytes
/tmp/parallel_bytes
```

Three 21-bit counters share one word. Each byte can increment only one
counter. Even a full buffer of newlines cannot carry into the next lane.
The program checks the totals against sequential `Bytes.count-byte` calls
accumulated in a `StrMap`. Expect 16384 lines, 32768 commas and 65536
colons. The position-weighted checksum is 10239233916928.

Each time is the best of 12 trials in rotating order. A trial includes
thread startup, the histogram, the checksum, two in-place transforms and
all joins. The byte checks and reporting run outside the timed interval.
Divide the one-worker time by another time to get the speedup.

The strict audit covers the byte kernels. The full report also includes
open contracts from `Bytes`, `StrMap` and `Parallel`. The compiler lists
specializations of `Parallel` under the importing module.
