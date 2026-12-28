# A bounded RESP key-value service

Send commands as RESP arrays on standard input. The service replies to
each complete request without waiting for EOF. Use one process for commands
that share state. Each new process starts empty.

From the repository root, run `./bootstrap.sh build` once before trying
these commands.

```sh
kv=examples/resp_kv
build/blade_rel build --nonfunc --std "$kv/store.blade" \
  "$kv/service.blade" "$kv/linux.blade" -o build/kv
build/blade_rel verify build/kv
printf '*1\r\n$4\r\nPING\r\n' | build/kv
printf '*3\r\n+SET\r\n+x\r\n+42\r\n*2\r\n+GET\r\n+x\r\n' | build/kv >build/kv-replies
printf '+OK\r\n$2\r\n42\r\n' | cmp - build/kv-replies
```

The first reply is `+PONG` followed by CRLF. The next invocation sends
`SET x 42` and `GET x` together. The service replies `+OK` and returns `42`
as a two-byte bulk string. `cmp` checks both replies and is silent on success.

## Commands and limits

Send up to 512 bytes per process. Use uppercase commands in arrays of one to
three simple or bulk strings. Each string can hold up to 32 bytes. Keys must
be nonempty.

- `SET key value` returns `+OK`. The store holds four keys. At capacity, you can
  replace a value but a new key gets `-ERR full`.
- `GET key` returns a bulk string or a null bulk string for a missing key.
- `DEL key` returns the number of keys removed, either zero or one.
- `STATS` returns an array of two integers. The first is the number of keys.
  The second is the time in nanoseconds since the first complete request.

A malformed frame or a request outside these limits ends the session with
`-ERR protocol` and exit status 1. I/O and clock failures also cause exit
status 1. Within the size limits, an unknown command, wrong argument count
or empty key returns `-ERR command` and the session continues.

## Replay in memory

The [store](store.blade) owns no file descriptors or clock. The
[service](service.blade) supplies its storage, assembles fragmented requests
and retries short writes. Replace the [Linux handlers](linux.blade) with
[scripted input, output limits and a simulated clock](replay.blade).

```sh
kv=examples/resp_kv
build/blade_rel build --nonfunc --std "$kv/store.blade" \
  "$kv/service.blade" "$kv/replay.blade" -o build/kv-replay
build/blade_rel verify build/kv-replay
build/kv-replay
```

Replay reads no input and exits silently on success. It tests transfer
limits from 1 to 16 bytes, a full store, malformed requests and failures
of both the console and the clock.
