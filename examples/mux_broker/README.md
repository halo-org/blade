# Route a batch of encrypted publications

The broker authenticates a batch of multiplexed frames, applies subscriptions
in order and encrypts the deliveries as one reply. Each exchange starts with
empty subscriptions and ends at EOF. The broker never writes a reply to a
partially accepted batch.

## Run the Linux adapter

From the repository root, run `./bootstrap.sh build` once. Then build the
adapter and run it with the public test key and request below.

```sh
broker=examples/mux_broker
build/blade_rel build --nonfunc --invariants --std "$broker/linux.blade" \
  "$broker/logic.blade" "$broker/service.blade" -o build/mux-broker
build/blade_rel verify build/mux-broker
{
  printf '\064\022\355\376\000\000\000\000\000\000\000\000\000\000\000\000'
  printf '\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000'
} >build/demo.key
{
  printf '\032\000\000\000\001\000\000\000\103\056\255\307\164\136\267\040'
  printf '\371\076\162\333\235\035\070\062\163\033\201\224\266\170\077\222'
  printf '\135\375\071\355\243\233\351\137\330\316\316\314\356\006\330\310'
  printf '\153\115'
} >build/request
build/mux-broker 3<build/demo.key <build/request >build/reply
od -An -v -tx1 build/reply
```

Streams 1 and 3 subscribe to topic 2. Stream 5 publishes `ok` to that
topic. The encrypted reply, in hex, is
`0c00000001000000add604940a3ee18ef1eb0e78e867cc688232379a5c9a79254de96244`.
The decrypted reply is `020103026f6b020303026f6b` in hex, one delivery
per subscriber.

In the same shell, change the last byte of the authentication tag. The
adapter must exit with status 1 and write nothing.

```sh
{ head -c 49 build/request; printf N; } >build/tampered
if build/mux-broker 3<build/demo.key <build/tampered >build/rejected; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/rejected
fi
```

## Separate the local key from peer traffic

The [Linux adapter](linux.blade) reads a fresh 32-byte shared key through
EOF on private file descriptor 3. It then reads one final `AeadStream`
record from standard input through EOF. Only the binary record travels
between peers. Never send the key over the transport or let a peer supply
it. The sample and replay keys are public test data.

The [service](service.blade) starts the two streams with different salts:
`mux-broker/v1/request/0000000000` for input and
`mux-broker/v1/replies/0000000000` for output. It checks the final record
before routing and writes one binary final record to standard output.
Each record adds 24 bytes to its plaintext.
Counters restart on every invocation. Use a new key for every exchange,
even after failure. The example does not negotiate keys, guarantee
key erasure or keep replay state across invocations.

The service uses only Console and Clock. It accepts short reads and writes,
but rejects I/O errors, a failed or regressing clock, and elapsed read times
over five seconds. The two clock samples cannot interrupt a blocked read.
The adapter returns 0 on success and 1 on rejection or reported I/O failure.
A failed write can leave a prefix. Discard the output on failure.

## Route multiplexed frames

[Broker.route](logic.blade) is pure. It takes up to 192 bytes of authenticated
plaintext and an empty byte ring. Each frame starts with three bytes: kind,
stream ID and payload length. Peer stream IDs are odd numbers from 1 to 15.
All numbers below denote single bytes.

- `1 id 0` opens a stream once, with 64 bytes of payload credit in each
  direction. No credit updates or other control frames are allowed.
- `2 id 2 1 topic` replaces the stream's subscription. Topics range from 1
  to 8 inclusive.
- `2 id length 2 topic message` publishes 1 to 16 message bytes. The length
  includes the operation and topic. Each matching subscriber receives a
  Data frame containing the topic and message, in ascending stream order.
  The publisher also receives a copy if subscribed.

A malformed frame, missing subscriber, exhausted credit or short ring write
rejects the whole batch. Discard the ring if `route` returns false: it can
contain earlier deliveries. The service also rejects empty output. It seals
at most 192 bytes of delivery frames, including headers.

## Replay without host I/O

```sh
broker=examples/mux_broker
build/blade_rel build --nonfunc --invariants --std "$broker/replay.blade" \
  "$broker/logic.blade" "$broker/service.blade" -o build/mux-replay
build/blade_rel verify build/mux-replay
build/mux-replay
```

Replay exits silently with status 0. The [replay driver](replay.blade) runs
570 exchanges, including a matrix of
512 schedules: 16 transfer sizes, four read/write fault masks and eight
clock or tag scenarios. It checks clock calls, input and output positions,
untouched buffer space and the decrypted delivery bytes. Additional cases
exercise every short output capacity for the sample, malformed and nonfinal
records, resubscription, stream credit, a full ring and overflow.

All 29 functions declare zero heap. The Linux and replay entries budget
3,792 and 5,248 stack bytes respectively. The examples suite checks refusal
with each stack and step budget lowered by one. Each stack bound covers
the larger of the dev and tuned peaks. Guarded proofs cover frame
predicates, size limits, clock policy, loop bounds and return codes. Replay
checks routing and authentication together.
