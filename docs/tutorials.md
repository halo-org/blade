# Build and replay a zero-heap RESP service

Run the same key-value service with two hosts. The Linux program reads
RESP requests from a pipe. The replay program supplies bytes and clock
readings from memory and checks the replies. Only the entry module
changes. Run the blocks in order in one shell from the repository root on
x86-64 Linux. Later blocks reuse `cc` and `kv`.

## 1. Choose the boundary

Start with the [store](../examples/resp_kv/store.blade). The pure `Kv`
module takes a `Session` with four key-value slots. A request can contain
up to three strings of up to 32 bytes each, including the command name.
The module has no file descriptor or clock. The
[service](../examples/resp_kv/service.blade) owns the session, parser and
fixed-size buffers. This is the Sans-I/O boundary. Instead of making
system calls, `serve` requests the [effects](../src/std/system/host.blade)
`Console` and `Clock`.

The service handles up to 512 input bytes per process. A read can split a
command or include the start of the next one. The service feeds fragments
to `resp-read` and keeps unconsumed input. On a complete top-level request
it samples the clock, computes elapsed time since the first request and
calls `respond`. The `send` loop retries the unwritten suffix of a reply
on a positive short write. A zero-length write with bytes pending is a
failure, not a reason to spin.

## 2. Build the Linux program

```sh
./bootstrap.sh build
kv=examples/resp_kv
cc=build/blade_rel
"$cc" build --nonfunc --std "$kv/store.blade" "$kv/service.blade" \
  "$kv/linux.blade" -o build/guide-kv
"$cc" verify build/guide-kv
```

`--std` resolves standard library imports. `--nonfunc` checks resource
bounds. The [Linux handler](../examples/resp_kv/linux.blade) wraps `serve`
in `handle`. Its console operations use descriptors 0, 1 and 2. Its clock
operation calls [linux-ns](../src/std/system/host_linux.blade) to read
the monotonic clock. No listening socket is involved.

Send two commands in **one** process. Each new process starts empty.
Single quotes keep the shell from expanding the dollar sign in the reply.

```sh
printf '*3\r\n+SET\r\n+x\r\n+42\r\n*2\r\n+GET\r\n+x\r\n' | build/guide-kv >build/guide-replies
printf '+OK\r\n$2\r\n42\r\n' | cmp - build/guide-replies
```

The first reply acknowledges `SET`. The second is a bulk string of two
bytes. A silent `cmp` checks both replies, including the line endings.

Now send a complete `PING` followed by a truncated `GET`. The final bulk
string promises three bytes but supplies only two before EOF. The service
has already sent `+PONG`. It adds `-ERR protocol` and exits with status 1.

```sh
rc=0
printf '*1\r\n+PING\r\n*2\r\n+GET\r\n$3\r\nxy' | build/guide-kv >build/guide-partial || rc=$?
test "$rc" -eq 1
printf '+PONG\r\n-ERR protocol\r\n' | cmp - build/guide-partial
```

## 3. Replace both handlers

```sh
"$cc" build --nonfunc --std "$kv/store.blade" "$kv/service.blade" \
  "$kv/replay.blade" -o build/guide-replay
"$cc" verify build/guide-replay
build/guide-replay
```

The [replay entry](../examples/resp_kv/replay.blade) exports its own
`main`. Do not include `linux.blade` in this build. Use `--std`, not
`--std=Replay`. The latter adds [a helper](../src/std/entry/host_mem.blade)
for `App.app`, not an entry point for `KvService.serve`.

In `exchange`,
`(with Console (state m) ...)` routes reads and writes through a `Memory`
value. `(with Clock (state clock) ...)` supplies a `FakeClock`. In the
[memory host](../src/std/system/host_mem.blade), `mem-in` and `mem-out`
advance separate input and output positions. `mem-ns` returns the current
time before advancing it. Replay reads no external requests. It exits
silently with status 0 when its assertions hold.

Find `(trial "*1|+PING|*2|+GET|$3|xy" ... )` in `main`. This is the
truncated request from step 2. The local `wire` helper expands `|` to CRLF
and `@` to a zero byte. These are test conventions, not RESP syntax.
The loop calls `trial` with chunk limits from 1 through 16 bytes. This
changes how often the service must read and write, not the reply or
status it must produce. `run` also checks the output length, the unused
bytes around the reply and that nothing was sent to the error stream.

For a clock-dependent example, trace `pipeline`. The script sends `SET`,
`GET` and `STATS`. With a clock starting at 77 and advancing by `tick`
per request, the third sample is two ticks after the first. The expected
elapsed value is therefore `2 * tick`, not a measurement of host time.
Each chunk limit runs with tick values from 0 through 15. A second run
limits the output space and checks the partial reply on failure.

The `signed-limit` test separates clock validity from reply encoding.
`STATS` can encode an elapsed time of `2^63 - 1` as a RESP integer.
At `2^63`, only the earlier `PING` reply remains. The test also cuts the
output buffer at every byte before the end of the 37-byte success case.

## 4. Check what zero heap means

```sh
for host in linux replay; do
  "$cc" audit --status --nonfunc --std "$kv/store.blade" "$kv/service.blade" \
    "$kv/$host.blade" >"build/guide-$host.audit"
  "$cc" cost --std "$kv/store.blade" "$kv/service.blade" \
    "$kv/$host.blade" >"build/guide-$host.cost"
  grep -E '^\(cost (KvService[.]serve|KvLinux[.]main|KvReplay[.]main) ' "build/guide-$host.cost"
done
grep -A4 '^export fn KvService.serve$' build/guide-replay.audit
grep -A3 '^private op KvReplay.read-in$' build/guide-replay.audit
```

Read the `heap` field for `KvService.serve` and each `main`. The bound,
charged cost and inferred cost are all zero. This covers allocation
requests in the checked program, not stack use or memory used by Linux.
The first `grep` after the loop shows `bounds [proved] (heap 0)` and
`ensures [proved] (<= result 1)` for `KvService.serve`. Neither proves
what bytes the service sends.

An audit can show unproved clauses even after a successful build. For
example, the generated `KvReplay.read-in` operation has unproved heap and
step annotations. Its cost row uses inferred limits instead of checking
the limits inherited from `exchange`. A successful status report is not a
strict audit of all exported contracts. See the [trust model](trust-model.md).

## 5. Confirm that replay catches a wrong expectation

Change only the expected reply in a scratch copy. The compiler can still
build and verify it. The replay assertions should fail with status 255.

```sh
sed 's/(trial ping "+PONG|" chunk 0)/(trial ping "+PANG|" chunk 0)/' \
  "$kv/replay.blade" >build/guide-wrong.blade
"$cc" build --nonfunc --std "$kv/store.blade" "$kv/service.blade" \
  build/guide-wrong.blade -o build/guide-wrong
"$cc" verify build/guide-wrong
rc=0
build/guide-wrong || rc=$?
test "$rc" -eq 255
```

The executable passed the machine checks. The assertion failed because
the changed expectation says `PANG` while the service still sends `PONG`.

The [protocol guide](../examples/resp_kv/README.md) lists the other
commands and limits. When you change the service, add a `trial` inside
the chunk loop and check both the successful reply and a failure prefix.
Recheck the resource bounds after adding calls.
