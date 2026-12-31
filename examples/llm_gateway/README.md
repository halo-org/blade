# Stream model replies through a gateway

Run a client, a gateway and two scripted models in one zero-heap program.
Each run sends the same 12 requests over three `MemNet` schedules and
then over real TCP sockets on Linux loopback. No external model, API key
or listening service is required.

Run from the repository root after building Blade:

```sh
d=examples/llm_gateway
build/blade audit --strict --nonfunc --std "$d/core.blade" "$d/check.blade"
build/blade audit --status --nonfunc --std "$d/core.blade" "$d/main.blade"
build/blade build --nonfunc --std "$d/core.blade" "$d/main.blade" -o /tmp/llm_gateway
build/blade verify /tmp/llm_gateway
/tmp/llm_gateway
```

Expect `MemNet events per replay=15 LinuxNet events=15`. Each replay
checks five successful streams, two rate limits, two failed upstream
calls, one open breaker, a malformed prompt and an unknown client.

- `POST /v1/generate` takes a JSON object like `{"prompt":"hello"}`.
  The two test keys in `X-Client` have independent two-request bursts and
  refill at ten tokens per second. These keys are labels, not credentials.
- The gateway forwards the prompt to both models and reads their response
  headers. `DetScope` models header arrival times with a two-millisecond
  hedge and a ten-millisecond deadline. These are virtual times, not
  socket timeouts. Two failures open the breaker for 50 virtual
  milliseconds. A single successful half-open probe restores service.
- The gateway reads the winning body in pieces of at most five bytes and
  forwards each complete SSE event before reading the next piece. The
  models use LF-delimited `data:` lines, a final `[DONE]` event and a
  known content length of at most 64 bytes. This is not an HTTP chunked
  transfer decoder.

The strict audit covers the request charge, deadline policy and SSE
prefix check. The integration report also includes open contracts from
standard library dependencies and handler bounds from `Tasks`.
