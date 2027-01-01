# Streaming totals and top three keys

Run these commands in Bash at the repository root after bootstrapping Blade.
The last command prints `rows=3 p95_ms=6 top=7:16,8:10`.

```sh
d=examples/etl_pipeline
build/blade audit --status --nonfunc --std $d/{core,core_test}.blade
build/blade test --nonfunc --std $d/{core,core_test}.blade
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
multiline fields. The Linux driver reads one regular file of at most 4096
bytes and feeds the parser in 17-byte chunks. It supplies an eight-key
map and rejects the batch on any invalid row, ninth key or short read.

The core ranks every live entry in the caller's `IntMap`. To save a batch,
pass the map, an empty store, a scratch slice of at least one `u64` per key
and an output buffer to `etl-checkpoint`. Only the live prefix of the scratch
slice is sorted. The store needs a slot per key and enough undo space for
a transaction. Its format supports up to 128 slots. A zero return means
no snapshot was produced.

Use distinct input, temporary and destination paths. The temporary path
must not exist and must be on the destination filesystem. The driver
renames the completed file over the destination before printing the
report. This does not guarantee durability after a crash. The snapshot
stores a big-endian CRC32 followed by a RecordStore frame of key totals
in ascending key order. The checksum detects corruption, not forgery.

The audit reports proof status for the core and its dependencies. Some
imported contracts remain unproved. The core checks include short scratch
and output slices. The replay tests chunk sizes 1 through 64, a full file
and a bit flip in each byte of a saved snapshot.

The replay first processes 640 rows with 16 keys in a 4480-byte input
buffer. The scan stops at the end of the input. Its step budget depends
on the input length, not the Linux driver's limit.

After the scan, the replay passes the same buffer to `mem-fs-storage`.
This host operation accepts exactly `MemFsWords` words of type `u64` and
returns a one-element mutable slice of initialized `MemFs`. Any other
length yields an empty slice. Between runs, `mem-fs-init-in` removes all
names and closes all descriptors. It does not erase stored bytes.
