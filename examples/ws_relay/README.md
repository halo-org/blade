# A bounded WebSocket relay

Send masked WebSocket frames on standard input. The relay echoes complete
text and binary messages on standard output. It also sends each message
to one subscriber on standard error. Both outputs use unmasked WebSocket
frames, so redirect standard error to a file or pipe.

From the repository root, run `./bootstrap.sh build` once before trying
these commands.

```sh
ws=examples/ws_relay
build/blade_rel build --nonfunc --std "$ws/linux.blade" \
  "$ws/relay.blade" "$ws/service.blade" -o build/relay
build/blade_rel verify build/relay
printf '\201\202\001\002\003\004Ik' | build/relay 2>build/sub >build/echo
cmp build/echo build/sub
od -An -tx1 build/echo
```

The mask is `01 02 03 04` in hex. `cmp` checks that the echo and subscriber
files match. `od` prints `81 02 48 69`, a text frame carrying `Hi`. This
example starts **after** a WebSocket upgrade. It does not open a socket or
negotiate the handshake.

## Publish over HTTP

An initial `P` selects HTTP instead. Send one HTTP/1.1
`POST /broadcast` with only `Host` and `Content-Length` headers and close
the input. The body must contain 1 to 128 bytes. The relay publishes it as a
binary frame before replying `200 OK`. For a malformed POST, the relay
publishes nothing, replies `400 Bad Request` and exits with status 1.

```sh
printf 'POST /broadcast HTTP/1.1\r\nHost: demo\r\nContent-Length: 3\r\n\r\nabc' |
  build/relay 2>build/sub
od -An -tx1 build/sub
```

The subscriber receives `82 03 61 62 63`, a binary frame carrying `abc`.

## Session limits and failures

Each invocation accepts at most 512 input bytes including framing. A
WebSocket message can span frames but its combined payload must fit in 128
bytes. Ping gets a Pong with the same payload, even between fragments. Pong
is ignored. Close ends the session after a Close reply. These control frames
never reach the subscriber. EOF between messages also succeeds.

The relay retries short writes. If either output fails, bytes already sent
stay sent. For WebSocket messages the echo comes first. A protocol error,
truncated frame, unfinished message at EOF or size violation triggers a
Close reply and exit status 1. I/O or clock failure also exits with status 1.
The relay checks for clock regressions and gaps over 30 seconds between
complete frames. This check does not interrupt a blocking read.

## Replay in memory

The [service](service.blade) calls the [pure relay](relay.blade) and uses
only the `Console` and `Clock` effects. Replace the [Linux handlers](linux.blade)
with [MemHost handlers](replay.blade) to check the same service in memory:

```sh
ws=examples/ws_relay
build/blade_rel build --nonfunc --std "$ws/replay.blade" \
  "$ws/relay.blade" "$ws/service.blade" -o build/relay-replay
build/blade_rel verify build/relay-replay
build/relay-replay
```

Replay exits silently on success. It checks 1,152 schedules, including
reads and writes of 1 to 16 bytes, a stop at each output byte of a mixed
frame stream, invalid masks, malformed text and clock faults. It checks
the exit status, both output prefixes and the untouched bytes around them.
