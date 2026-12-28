# An HTTP status board

Send up to three HTTP/1.1 requests on standard input, then close the input.
The program reads the whole batch before writing the responses. It starts
with an empty board each time. It does not listen on a socket.

Run from the repository root after building the compiler.

```sh
board=examples/status_app
build/blade_rel build --nonfunc --std=LinuxHost "$board/app.blade" \
  "$board/driver.blade" "$board/page.blade" "$board/status.blade" -o build/status
{
  printf 'POST /status HTTP/1.1\r\nHost: demo\r\nContent-Type: application/json\r\n'
  printf 'Content-Length: 16\r\n\r\n{"message":"ok"}'
  printf 'GET /status HTTP/1.1\r\nHost: demo\r\n\r\n'
  printf 'GET / HTTP/1.1\r\nHost: demo\r\n\r\n'
} | build/status
```

All three responses start with `HTTP/1.1 200 OK`. The POST saves `ok`.
The first two responses contain `{"message":"ok","stale":false}`. The last
shows `ok` and `stale` in HTML. The [app](app.blade) supplies ticks 0, 1 and
2 instead of reading the system clock. A message becomes stale two ticks
after the last POST.

## Request limits

Keep the whole batch within 512 bytes, including headers. Use only `Host`
for GET. For POST, include the three headers shown above. The JSON body
must fit in 96 bytes and contain just the `message` string. Use 1 to 32 bytes
after decoding. The only escapes are `\"` and `\\`. Control bytes below 32 and
byte 127 are invalid.

A GET before the first POST returns 404. A malformed request returns 400
and ends the batch. Empty input, an oversized batch and I/O failures cause
exit status 1.

## Replay in memory

The [driver](driver.blade) handles short reads and writes through `Console`.
The [session](status.blade) takes buffers and ticks and handles `Store` and
`Clock` locally. Run the same driver with a [memory console](replay.blade)
to test fragmented input, failed writes and clock regressions.

```sh
build/blade_rel build --nonfunc --std "$board/replay.blade" \
  "$board/driver.blade" "$board/page.blade" "$board/status.blade" -o build/status-replay
build/status-replay
```

Replay exits silently on success.
