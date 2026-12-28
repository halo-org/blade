# Encrypted echo between two peers

Send four messages through a pair of Linux pipes. The relay authenticates
each message before echoing it. Both peers write the accepted messages to
private files. The pipes carry framed handshake flights and encrypted records.

Run from the repository root after `./bootstrap.sh build`. This example uses
fresh test identities. **Keep file descriptors 2 and 3 private.** Descriptor
2 carries plaintext, not diagnostics. Descriptor 3 supplies the local keys
and must never come from the remote peer.

```sh
chat=examples/noise_chat
build/blade_rel build --nonfunc --std "$chat/linux.blade" "$chat/chat.blade" \
  "$chat/channel.blade" "$chat/service.blade" -o build/chat
build/blade_rel verify build/chat
(
  set -eu
  umask 077
  d=$(mktemp -d)
  trap 'rm -rf "$d"' 0
  fresh() { head -c 32 /dev/urandom; }
  for who in a b; do
    fresh >"$d/$who"
    { printf P; cat "$d/$who"; } >"$d/key"
    build/chat 3<"$d/key" >"$d/$who.pub"
  done
  fresh >"$d/context"
  printf '\001Q\002hi\003\342\230\203\0400123456789abcdef0123456789abcdef' >"$d/messages"
  { printf I; cat "$d/a" "$d/b.pub"; fresh; cat "$d/context"
    fresh; fresh; cat "$d/messages"; } >"$d/start"
  { printf R; cat "$d/b" "$d/a.pub"; fresh; cat "$d/context"; } >"$d/relay"
  mkfifo "$d/up" "$d/down"
  timeout 10 build/chat 3<"$d/start" >"$d/up" <"$d/down" 2>"$d/echoes" &
  pid=$!
  timeout 10 build/chat 3<"$d/relay" <"$d/up" >"$d/down" 2>"$d/received"
  wait "$pid"
  cmp "$d/messages" "$d/received"
  cmp "$d/messages" "$d/echoes"
  echo 'verified 4 messages'
)
```

The messages are a single letter, a greeting, a UTF-8 snowman and a
32-byte string. Both comparisons must pass for the script to print
`verified 4 messages`.
The temporary directory holds both peers' secrets for this local demo. A
real deployment would provision each peer separately and authenticate the
other peer's public key out of band. This is a bounded protocol example,
not a production messaging service.

## What crosses each boundary

- **Local setup (fd 3).** `P` followed by a 32-byte static secret writes
  its X25519 public key to stdout and exits. To start a session, supply `I`
  (initiator) or `R` (relay), then four 32-byte fields: the local static
  secret, pinned peer public key, fresh local ephemeral secret and shared
  fresh context. Only the initiator appends two fresh independent 32-byte
  stream keys and four messages. Close the descriptor after setup. Never
  reuse a setup file.
- **Wire (stdin and stdout).** Each frame has a one-byte body length.
  The two 48-byte handshake flights use `Noise_KK_25519_ChaChaPoly_SHA256`.
  Both peers already know the other's static public key. The initiator sends
  a new stream key under Noise at the start of each two-message epoch.
  Each direction has its own `AeadStream` with the context labelled by epoch
  and sender. Each peer finishes its stream on the second record before
  switching keys. A record adds 24 bytes to the message. Lengths are public.
- **Messages (fd 3 input and fd 2 output).** One byte gives the length,
  followed by 1 to 32 bytes of UTF-8 text. The initiator checks each echo
  against its original message. The peers stop after four exchanges without
  reading a trailing EOF. Failure returns 1. No rejected record is published.
  Earlier messages or partial writes of accepted messages can remain visible.

## Replay with a memory console

```sh
chat=examples/noise_chat
build/blade_rel build --nonfunc --std "$chat/replay.blade" "$chat/chat.blade" \
  "$chat/channel.blade" "$chat/service.blade" "$chat/schedule.blade" -o build/chat-replay
build/blade_rel verify build/chat-replay
build/chat-replay
```

Replay exits silently with status 0. Its fixed inputs are public test
fixtures only. It checks both wire transcripts, input consumption, plaintext
prefixes and buffer guards. Cases include chunks of 1 to 16 bytes, short writes,
transient and persistent `EAGAIN`, truncation and tag changes on every
frame, replay across epochs, reordering, invalid UTF-8 in both local and
authenticated messages, and clock faults.

[Chat](chat.blade) is the pure state machine. Step 0 is the handshake,
steps 1 and 6 start epochs, and each is followed by four alternating sends
and receives. Step 11 completes the session. [ChatService](service.blade) drives
that machine and the [crypto adapter](channel.blade) with `Console` and
`Clock` effects. It allows 72 attempts per frame read or write and rejects
clock failure, regression and gaps over 30 seconds between samples. This
does not interrupt a blocked syscall. The demo uses an external timeout.

[ChatReplay](schedule.blade) supplies pure `MemHost` operations instead of
[Linux](linux.blade) I/O. The application checks cover declared contracts,
loop invariants and resource bounds. They do not prove cryptographic
security or the freshness and authenticity of local provisioning.
