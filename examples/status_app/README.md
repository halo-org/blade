# A status board in one HTTP transcript

Save a status, fetch it as JSON, then see the same message escaped in HTML.
The filter reads one batch from standard input **to EOF** before it writes
anything. It does not listen on a socket. Each invocation starts with an empty
board and a new clock.

## Run it

From the repository root on Linux x86-64:

```sh
./bootstrap.sh build
app=examples/status_app
common="src/std/host.blade src/std/utf8.blade src/std/json.blade src/std/http1.blade src/std/html.blade $app/page.blade $app/status.blade $app/driver.blade"
build/blade_rel build --nonfunc --invariants $common "$app/app.blade" \
    src/std/entry/host_linux.blade -o build/board
build/blade_rel verify build/board
{
    printf '%s\r\n' 'POST /status HTTP/1.1' 'Host: demo' \
        'Content-Type: application/json' 'Content-Length: 20' ''
    printf '%s' '{"message":"<ops>&"}'
    printf '%s\r\n' 'GET /status HTTP/1.1' 'Host: demo' '' \
        'GET / HTTP/1.1' 'Host: demo' ''
} | build/board
```

These 175 input bytes produce 634 output bytes. Each header line and blank
line ends in CRLF. There is no separator after a body and no final newline.

```text
HTTP/1.1 200 OK
Content-Type: application/json
X-Content-Type-Options: nosniff
Content-Security-Policy: default-src 'none'
Content-Length: 34

{"message":"<ops>&","stale":false}HTTP/1.1 200 OK
Content-Type: application/json
X-Content-Type-Options: nosniff
Content-Security-Policy: default-src 'none'
Content-Length: 34

{"message":"<ops>&","stale":false}HTTP/1.1 200 OK
Content-Type: text/html; charset=utf-8
X-Content-Type-Options: nosniff
Content-Security-Policy: default-src 'none'
Connection: close
Content-Length: 92

<div><h1>Status</h1><p title="&lt;ops&gt;&amp;">&lt;ops&gt;&amp;</p><span>stale</span></div>
```

The clock reads 0, 1 and 2 nanoseconds from a synthetic epoch, not wall time.
A card becomes stale when its age reaches two. Change the last argument of
`drive` in [app.blade](app.blade) to 1 and rebuild to see a fresh card instead.

## What the filter accepts

Send one to three HTTP/1.1 requests in at most 512 bytes. Every request needs
a valid `Host`. Header names are case insensitive. No other headers are allowed
except the two required on POST.

- `POST /status` replaces the card and returns its JSON representation. Supply
  `Content-Type: application/json` and a single `Content-Length` of 1 to 96 bytes.
  The body must be a UTF-8 object with just the literal key `"message"`. Its
  string value must decode to 1 to 32 bytes without C0 controls or DEL. Only
  `\"` and `\\` escapes are accepted.
- `GET /status` returns JSON. `GET /` renders the same message as both a title
  attribute and paragraph text. Both GET requests must have no body.
- An empty board or unknown GET path gives 404. A malformed or unsupported
  request ends the batch with 400. A fully written HTTP error still exits 0.

Empty or oversized input, a fourth request after three valid requests, an
invalid clock schedule or an internal failure exits 1 without output.
Transport errors and stalled writes also exit 1. A write that already
succeeded cannot be undone.

## Replay without I/O

Use the same `common` and `app` from above. Link a memory console and the replay
entry instead of the Linux entry and its clock schedule.

```sh
build/blade_rel build --nonfunc --invariants $common src/std/host_data.blade \
    src/std/host_mem.blade "$app/replay.blade" -o build/board-replay
build/blade_rel verify build/board-replay
build/board-replay
./test/blade/check_status_app.sh build
```

[ReplayStatus](replay.blade) exits 0 silently on success. It checks eight
clock schedules at eight transfer sizes for each of eight profiles. These
cover ordinary input, markup and quotes, a full card, duplicate keys, both
transfer faults and two stalled sinks. Literal wire fixtures check the bytes
independently of the writers. Additional cases exercise protocol limits,
clock rejection and partial writes.

## Boundaries and guarantees

[StatusDriver](driver.blade) owns the input and output buffers. Its open
`Console` effect is not itself a purity guarantee. Only the Linux entry binds
it to descriptors. The replay entry checks a pure closure through the same
`drive` and `session` functions using `MemHost`.

[Status.session](status.blade) needs disjoint input and output buffers, at
least 2,304 bytes of output space and three nondecreasing unsigned 32-bit
clock readings. It handles `Clock` and a private `Store` with local state. The
HTTP and JSON readers must both finish before a POST can save a card.
[Page](page.blade) checks each HTML writer operation in private scratch.
Only a complete body is framed. Each response fits a 768-byte slot and
responses are packed together. Publish only the returned prefix. Discard
all scratch bytes on a zero return.

| Function | Stack bytes | Structural steps | Heap bytes |
| --- | ---: | ---: | ---: |
| `Status.session` | 4,032 | 2,506,946,796 | 0 |
| `StatusDriver.drive` | 7,008 | 2,512,537,515 | 0 |
| `App.app` | 7,048 | 2,512,537,524 | 0 |
| `ReplayStatus.main` | 10,552 | 1,387,007,223,276 | 0 |

Shared functions cover the more expensive binding. The standard Linux entry
has a separate ceiling shared with other applications. The test lowers each
application stack and step bound by one and checks rejection. Steps are not
a latency estimate. The two native verifiers check each Dev and audited
Release image. The proof audit checks the driver and entry return ranges.
It does not prove the HTTP semantics or HTML escaping. Those are tested with
exact bytes and failure cases.
