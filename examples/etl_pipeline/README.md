# Streaming totals and top three keys

Run these commands in Bash at the repository root after bootstrapping Blade.
The last command prints `rows=3 p95_ms=6 top=7:16,8:10`.

```sh
d=examples/etl_pipeline
build/blade audit --strict --nonfunc --std $d/{core,core_test}.blade
build/blade test --nonfunc --std $d/{core,ingest,replay}.blade
build/blade build --nonfunc --std $d/{core,ingest,linux}.blade -o build/etl
build/blade verify build/etl
printf '7,12,3\r\n[8,10,6]\n7,4,4' > build/events
build/etl build/events build/stats.tmp build/stats
```

Each line holds a positive key, an amount from 1 through 1,000,000,000
and a latency from 1 through 62 milliseconds. Use unsigned decimal integers.
A line starting with `[` is a JSON array. Other lines are CSV without a
header. The final newline is optional. The 96-byte line buffer rules out
multiline fields. Each batch holds up to 4096 input bytes and eight keys.
The Linux driver reads one regular file and feeds the parser in 17-byte
chunks. It rejects the batch on any invalid row or short read.

Use distinct input, temporary and destination paths. The temporary path
must not exist and must be on the destination filesystem. The driver
renames the completed file over the destination before printing the
report. This does not guarantee durability after a crash. The snapshot
stores a big-endian CRC32 followed by a RecordStore frame of key totals
in ascending key order. The checksum detects corruption, not forgery.

The strict audit covers the pure aggregation, ranking and snapshot core
with its checks. The replay tests the parser and storage adapters with
chunk sizes 1 through 64, a full MemFs file and a bit flip in each byte
of a saved snapshot.
