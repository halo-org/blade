# Replay two flight manifests in one workspace

Run from the repository root after bootstrapping Blade. The program takes
one argument, the number of bytes to map. Success is silent.

```sh
a=examples/hardmode_workspace
build/blade test --nonfunc --std $a/core.blade $a/main.blade
build/blade build --nonfunc --std $a/core.blade $a/main.blade -o build/flight-replay
build/blade verify build/flight-replay
build/flight-replay 383
```

[FlightReplay](main.blade) plans the table storage before requesting any
memory. It rejects requests above 65536 bytes. That guard lets the call to
`workspace-map` fit the host's `(heap 65536)` budget. Four adjacent regions
hold six integer entries, six string entries, six integer slots and 18
bytes of airport codes. The host converts the first three byte windows to
typed slices. It passes all four slices and the remaining bytes to the
[pure kernel](core.blade).

The kernel counts passengers by route number and airport code. Each digit
in `17171` and `97799` is one passenger. The first manifest fills two-entry
tables. Before processing the second manifest, the kernel rebuilds both
indexes in the four-entry suffixes. It checks that both maps agree on
three passengers for 1 (JFK), four for 7 (LHR) and three for 9 (LAX).

Each batch decodes its digits into five scratch bytes before updating the
tables. A deferred rewind makes those same bytes available for the next
batch. The smallest successful request is 383 bytes: 378 for the tables
and five for the shared scratch space.

Exit code 1 means the argument is invalid or above the ceiling. Code 2
means the tables do not fit. Code 3 indicates a mapping failure. Code 4
means the kernel failed, including when fewer than five scratch bytes
remain. See the [memory contracts](../../doc/design-hardmode-memory.md)
for the conditions on disjoint regions and reuse.
