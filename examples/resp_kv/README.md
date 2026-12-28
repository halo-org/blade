# A bounded RESP key-value service

Run these commands from the repository root after building the compiler.

```sh
kv=examples/resp_kv
build/blade_rel build --nonfunc --invariants --std "$kv/store.blade" \
  "$kv/service.blade" "$kv/linux.blade" -o build/kv
printf '*1\r\n$4\r\nPING\r\n' | build/kv
```

The reply is `+PONG` followed by CRLF. Each process starts empty. Send up to
512 bytes of pipelined RESP arrays on standard input. Use uppercase commands
and simple or bulk strings of at most 32 bytes. Keys must be nonempty.

- `SET key value` returns `+OK`. The store holds four keys. At capacity, you can
  replace a value but a new key gets `-ERR full`.
- `GET key` returns a bulk string or a null bulk string for a missing key.
- `DEL key` returns the number of keys removed, either zero or one.
- `STATS` returns two integers: the key count and the elapsed nanoseconds
  since the first complete request.

An unknown command or wrong argument count returns `-ERR command`. A malformed
frame or a size limit violation ends the session with `-ERR protocol` and exit
status 1. I/O and clock failures also exit with status 1.

The [store](store.blade) owns no file descriptors or clock. The
[service](service.blade) supplies its storage, assembles fragmented requests
and retries short writes. Replace `linux.blade` with [replay.blade](replay.blade)
in the build command to run the same service against scripted input, output
limits and a simulated clock. The replay executable reads no input and exits
silently on success.
