# Forward a signed HTTP audit request

Use two copies of the same program. The first checks the client address
and HTTP request, then signs the whole input as a 484-byte Base64 token.
The second verifies the token, checks the request again and returns the
body in an HTTP response. A pipe takes the place of a network connection.

Run `./bootstrap.sh build` once from the repository root. Then run:

```sh
proxy=examples/http_proxy
build/blade_rel build --invariants --nonfunc --std "$proxy/linux.blade" \
  "$proxy/proxy.blade" "$proxy/service.blade" -o build/http-proxy
build/blade_rel verify build/http-proxy
{
  printf '192.0.2.7\nPOST /audit HTTP/1.1\r\n'
  printf 'Host: audit.test\r\nContent-Length: 2\r\n\r\nok'
} | build/http-proxy | build/http-proxy
```

Expect `HTTP/1.1 202 Accepted`, `Content-Length: 2`, a blank line and
`ok` with no final newline. Change the address to `192.0.3.7` to see a
denial. Each copy rejects its input, writes `denied` to standard error
and exits with status 1. The second copy gets an empty stream, not an
unsigned request.

## What crosses the pipe

Each process reads one input through EOF. [The service](service.blade)
chooses the operation by input length:

- **Up to 256 bytes:** Start with an IPv4 or IPv6 address and LF. Only
  `192.0.2.0/24` and `2001:db8:42::/48` pass. Follow it with
  `POST /audit HTTP/1.1`, `Host: audit.test` and `Content-Length`. Use
  CRLF for HTTP, put the two headers in either order and leave a blank
  line before the body. The body must be valid UTF-8, exactly as long as
  declared (1–96 bytes). Extra headers, chunked encoding and trailing
  data are rejected.
- **Exactly 484 bytes:** Supply the token with no trailing newline.
  [The proxy](proxy.blade) checks the signature, target and lifetime
  before it parses the signed record. It uses `Http1` to read requests
  and write responses. Its response parser accepts only the example's
  `202 Accepted` format and checks the body length before any write.

Other sizes fail. Reads and writes resume at the next byte after a short
transfer. Each transfer retries `EAGAIN` at most twice. If output fails
after a partial write, the process cannot retract the bytes already sent.

**Use only for local tests.** The address comes from standard input, not
from a trusted peer. Anyone can sign with the public Ed25519 demo seed. The
token does not encrypt the request. Both processes use the same
host's monotonic clock. A token is valid for 60 seconds and can be reused
until it expires. The program neither stores an audit log nor contacts a
server.

## Replay faults in memory

```sh
proxy=examples/http_proxy
build/blade_rel build --invariants --nonfunc --std "$proxy/replay.blade" \
  "$proxy/proxy.blade" "$proxy/service.blade" -o build/proxy-replay
build/blade_rel verify build/proxy-replay
build/proxy-replay
```

Replay exits silently with status 0 on success. [The replay](replay.blade)
replaces the [Linux file descriptors and clock](linux.blade) with `MemHost`.
It tries every truncated prefix of a request and token, malformed HTTP,
invalid UTF-8, blocked clients, wrong signatures, expired tokens and a clock
that moves backward. It pauses reads and writes after partial progress,
then checks both output streams byte for byte and verifies that unused
buffer space stays untouched.
