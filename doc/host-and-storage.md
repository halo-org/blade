# Host I/O and bounded storage

Keep the host at the edge of the program. A function that uses
`FileSystem`, `Environment` or `Network` declares that effect in `uses`.
A handler supplies the operations and state. Use in-memory state for
repeatable tests. A handler that makes Linux system calls needs `linux`.

The examples are separate programs. Save one as `example.blade` and run
`blade inspect --contracts --std example.blade` from the repository root.
`blade test --std example.blade` also requires proofs for the imported
modules. If verification fails in `Fs` or `Table`, the assertions in the
example do not run.

## Files and environment

`Fs` defines `FileSystem`. Its operations open, read, write, close, check
size, rename and remove files. The two copy helpers install handlers for
`fs-copy`. Pass `true` as the last argument to replace the destination by
rename. This example uses `MemFs`. For a disk file, use `LinuxFs` and
`linux-fs-copy` from `LinuxFiles`.

```blade
(module Snapshot
  (export main)
  (import Fs)

  (contract main (params) (returns u64) (uses))

  (fn main ()
    (let (mut fs) (type MemFs (mem-fs-init)))
    (let (mut buf) (type (array u8 32)))
    (let fd (mem-fs-open (mut-ref fs) "in" FsMode.WriteTruncate))
    (assert (!= fd FsError))
    (assert (== (mem-fs-write (mut-ref fs) fd "ok") 2))
    (assert (mem-fs-close (mut-ref fs) fd))
    (assert (mem-fs-copy (mut-ref fs) "in" "out" buf true))
    (assert (== (mem-fs-stat-size (ref fs) "out") 2))
    (return 0)))
```

- `fs-read-all` and `fs-write-all` accept buffers up to 65536 bytes and
  paths of 1 to 4095 bytes without NUL. A read returns the byte count or
  `FsError`. Even one extra byte beyond the destination is an error. The
  buffer may already contain a prefix. A write truncates the file and
  may leave partial output if it returns `false`.
- `fs-write-atomic` creates a new file by appending `.tmp` to the path.
  The destination path can have at most 4091 bytes. An existing temporary
  file causes failure. After writing and closing the file, the helper
  renames it over the destination. On failure after creation it tries to
  remove the temporary file. Atomic replacement does not imply that the
  data survives a crash. There is no `fsync`.
- `MemFs` has 16 file slots and 16 descriptors. Each file holds up to 3072
  bytes. The 256-byte name limit includes any `.tmp` suffix.

`Env` defines `Environment` with `env-get` and `env-count`. `MemEnv` holds
up to 32 entries. Keys have 1 to 128 bytes and cannot contain `=` or NUL.
Values can have up to 1024 bytes without NUL.

`LinuxFiles` provides `LinuxEnv`. Call `linux-env-load` with a reference to
its state and a buffer of at most 1048576 bytes. The snapshot of
`/proc/self/environ` borrows that buffer. Keep it alive and unchanged.
A failed load clears the previous snapshot. Both `mem-env-get` and
`linux-env-get` return the copied length or `EnvMissing` for an invalid
key, a missing key or a short destination. Zero means an empty value.

## TCP and HTTP

`Net` defines `Network` with listen, accept, connect, send, receive and
close operations. They return signed results. The concrete functions
return `u64`. Cast to `i64` to check for negative errors. `net-send-all`
returns the number sent, not a success flag. Compare it with the source
length. It stops on a failed transfer, no progress or 65536 sends.

`mem-net-init` takes up to 64 listener slots, 1 to 1024 pipes and byte
storage. Each pipe gets two buffers. The storage length divided by twice
the pipe count must round down to 1 through 65535 bytes. Connect to
`Loopback`. Use `mem-net-configure` to cap each transfer and set fault
bits such as `NetFailAccept`, `NetFailSend` and `NetReset`. A zero cap
simulates a blocked transfer. `LinuxNet` uses IPv4 TCP. Its listener binds
to loopback. `linux-net-connect` takes an IPv4 address in network order
and a nonzero port.

`HttpExchange` uses `Network`. `http-exchange` takes a connection, a
request reference, a buffer and a message reference. It sends one
request and reuses the buffer for the response. On zero return check
`HttpMessage.status`. The HTTP status code is a separate field, `code`.
Consume the message slices before reusing the buffer.

`HttpIo` limits the head to 8192 bytes and the whole message to 65536.
It rejects `Transfer-Encoding`. Responses need `Content-Length` or
`Connection: close` unless the request was `HEAD` or the status is 204
or 304. A 204 response cannot include `Content-Length`.

`HttpApp` handles routing, parameters, response formatting, CORS and
server-sent events without network access. `http-retryable` recognizes
transport errors and status codes 429, 502, 503 and 504. The caller must
still decide whether repeating the request is safe.

### Streaming and retries

Initialize a `StreamScan` framer with `scan-init` and a frame buffer.
Use `scan-feed-line` for LF or CRLF lines and `scan-feed-sse` for events
separated by a blank line. Do not change modes mid-frame.

1. Feed a chunk. Advance by the returned byte count, at most 65536.
2. Read `scan-event`. A `Line` or `Event` borrows the frame buffer. Use
   its `data` before the next feed. `NeedMore` means the frame is partial.
3. On `TooLong`, keep feeding. The scanner skips to the next delimiter.
   Always process any unconsumed tail. At EOF use `scan-flush-eof` to
   finish a partial frame.

`RateLimit` uses explicit millisecond timestamps. `rl-bucket-init` takes a
burst size, tokens per second and the current time. It starts full. Call
`rl-bucket-refill` with the new time before `rl-bucket-take-ms`. A zero
return means the cost was paid. Otherwise the result is a wait time or
`rl-never`. The module does not sleep.

`rl-policy-init` takes the base delay, maximum delay and attempt limit.
The base must not exceed the maximum. The limit must be positive.
`rl-delivery-record-failure` schedules capped exponential delays until
the attempt limit moves the delivery to `rl-dead-letter`. Success and
dead-letter states are terminal.

## In-memory transactions and snapshots

These stores use caller-owned memory and no heap. Keep each backing
array alive for the lifetime of its store. Use separate buffers for
encoded data. A commit changes in-memory state only.

`Table` holds 128 pairs of `u64` keys and values. Give `btree-init` exactly
560 words. Pass the size of the empty index, zero, and exactly 512 words
to `table-init`. Use the same B-tree with every indexed operation. Do not
change the index separately.
`table-claim` rejects duplicate keys. `table-put` can update an existing
key even when full. `table-range` returns keys and values in ascending key
order within inclusive bounds, up to the shorter output length.

```blade
(module Rollback
  (export main)
  (import Table BTrees)

  (contract main (params) (returns u64) (uses))

  (fn main ()
    (let (mut pool) (type (array u64 560)))
    (let (mut rows) (type (array u64 512)))
    (let (mut tree) (type BTree (btree-init pool)))
    (let (mut table) (type TableStore (table-init 0 rows)))
    (assert (table-claim (mut-ref table) (mut-ref tree) 7 42))
    (assert (table-begin (mut-ref table)))
    (assert (table-put (mut-ref table) (mut-ref tree) 7 99))
    (assert (table-rollback (mut-ref table) (mut-ref tree)))
    (let row (table-get (ref table) (ref tree) 7))
    (assert (and row.found (== row.value 42)))
    (return 0)))
```

`table-begin` copies live rows to the other half of the arena. A nested
begin returns `false`. `table-commit` keeps the working copy.
`table-rollback` restores the saved rows and rebuilds the index.
`table-encode` writes a sorted image of 16 bytes plus 16 per row. It
returns zero if the buffer is too small. `table-decode` checks length,
magic, version, key order and CRC32 before changing the table. The
checksum detects corruption. It does not authenticate the image.

Use `RecordStore` for records with an ID, key, flags, signed score and
byte payload. `store-init` takes 1 to 128 slots, a payload pool and undo
storage. The pool must have at least one byte per slot and at most 4096
per slot. The fixed payload width is the pool size divided by the slot
count, rounded down. An invalid layout gives zero capacity.

`store-create` returns an ID or zero. For unique keys use `store-claim-key`
and distinguish `Claimed`, `ClaimDuplicate` and `ClaimFailed`.
`store-find-by-key` returns an ID or zero. `store-index-of` looks up an ID
and returns the row index, or the store length if the ID is absent.

Use `store-get` to read a payload by ID. When iterating over `store-rows`,
pass the row index to `store-payload-at` instead to avoid searching again.
Both return an empty slice on a miss. A live payload can also be empty,
so check the index against `store-len` to distinguish these cases.
Deleting a record shifts later rows. Keep IDs, not indices, across deletions.

`store-begin` rejects nesting. Use `store-undo-size` to check the undo
buffer requirement of 40 bytes per slot plus the full pool size.
Use `store-encoded-size` to size snapshots.
The maximum is 529448 bytes. `store-decode` validates the frame, checksum
and fit before installing records.

## Maps, ordering and data helpers

- `StrMap` copies byte keys into a pool and stores `i64` values. Supply
  up to 65536 entries and 1048576 pool bytes. Each key can have up to
  65536 bytes. `str-map-add` returns `false` on overflow or lack of space.
- `IntMap` maps `u64` to `u64`. Give `imap-init` equal lengths for entries
  and `u32` slots. Use a power of two from 1 through 1048576.
  `imap-add-checked` returns the entry index or `NoEntry` on failure.
- `FastSort` handles up to 1048576 `u64`, `i64` or `SortPair` values.
  Pairs sort by key. Stable radix sorts need separate scratch space at
  least as long as the input. In-place heap sorts need no scratch slice
  and do not guarantee tie order.
- `TopK` keeps up to 64 distinct keys ordered by descending `i64` score
  and then ascending `u64` key. Offering an existing key improves its
  score only if the new score is higher.
- `Checked` reports `IntError.Ok`, `IntError.Overflow` or
  `IntError.DivByZero` alongside the integer result. Use the wrapping
  unsigned operations only when wraparound is intended.
- `FmtBuf` appends to a caller buffer. If it fills mid-write, `fb-ok`
  stays false. `fb-slice` still exposes the written prefix.
- `Metrics` has saturating counters and gauges. `hist-init` takes a linear
  bucket width or zero for logarithmic buckets. Histograms have 64
  buckets. Percentiles report bucket upper bounds, not exact samples.
  Check `hist-can-merge` before combining histograms.
- `Path` works on bytes. `path-is-safe-rel` rejects empty and absolute
  paths, NUL and parent components. It cannot check symbolic links.
- `Id` provides a seeded generator, not a source of secret randomness.
  `uuid-v7` takes milliseconds, sequence and entropy from the caller.
  `rfc3339-parse` accepts only `YYYY-MM-DDTHH:MM:SSZ` from 1970 through
  9999 without leap seconds.
