# Limit requests per tenant

Give tenant `a` a one-token bucket, request a permit for `b` and look up
`c`. Run from the repository root after `./bootstrap.sh build`. Use only
trusted input. This example puts administration and requests on the same
pipe without authentication. State lasts for one process.

```sh
rate=examples/rate_limiter
build/blade_rel build --nonfunc --invariants --std "$rate/linux.blade" \
  "$rate/quota.blade" "$rate/service.blade" -o build/limiter
build/blade_rel verify build/limiter
printf '\003=1a\002+b\002?c' | build/limiter >build/decisions
od -An -tx1 build/decisions
```

Expect `03 53 31 30 03 41 31 31 03 4d 30 30`. These are three replies
with bodies `S10`, `A11` and `M00`. Each starts with a length byte of 3.
The first digit is the remaining token count. The second counts permits
issued in the last five seconds. A missing tenant reports two zeros.

## Send a command

Prefix the body with its length in **bytes** as one binary byte. Do not
append a newline. A key is 1 to 12 UTF-8 bytes. ASCII controls and spaces
are invalid. The service compares keys byte for byte.

| Body | Action | Reply code |
| --- | --- | --- |
| `+key` | Request one permit. | `A` allowed, `B` bucket empty or `W` window full. |
| `?key` | Inspect without creating an account. | `Q` found or `M` missing. |
| `=Nkey` | Set the bucket capacity to the ASCII digit `1` through `4`. | `S` set. |

Each tenant starts with a full bucket of capacity two unless the first
command sets a different capacity. Each whole second since creation adds
one token up to the capacity. Fractional seconds carry over. Lowering the
capacity clips the balance. Raising it does not grant tokens. Neither
change resets the sliding window.

A permit consumes one token and occupies one of four window slots for
exactly five seconds. A full window takes precedence over an empty bucket.
Denials consume nothing. Any command for a resident tenant refreshes its
idle time. After ten seconds of inactivity the slot can be reused. With
four resident tenants, an attempt to create another returns `F00`.

Close stdin after at most 16 commands. Exit status 1 indicates malformed
or truncated input, a seventeenth command, a clock fault or an I/O error.
Earlier replies and partial writes can remain visible. The service retries
`EAGAIN` twice per read or reply. It rejects clock failure, rollback, gaps
over 60 seconds and times too close to the clock limit to arm an expiry.
It does not interrupt a blocked system call.

## Replay without waiting

```sh
rate=examples/rate_limiter
build/blade_rel build --nonfunc --invariants --std "$rate/replay.blade" \
  "$rate/quota.blade" "$rate/service.blade" -o build/limiter-replay
build/blade_rel verify build/limiter-replay
build/limiter-replay
```

Replay exits silently with status 0. The [memory host](replay.blade)
checks 688 cases with chunks of 1 to 16 bytes, including short writes,
transient and persistent `EAGAIN`, invalid UTF-8, fractional refills,
simultaneous tenants, expiration boundaries and clock faults. In replay
fixtures, `|` stands for the following body's byte count, `{}` encodes the
two bytes of a cent sign and `@` supplies the invalid byte `ff`.

[Quota](quota.blade) is the pure state machine. It consumes a byte ring
through `Frames` and uses `Timers` to expire permits before each decision.
[QuotaService](service.blade) requests `Console` and `Clock` operations.
The [Linux adapter](linux.blade) supplies file descriptors and a monotonic
clock. The compiler checks the declared contracts, loop invariants and
resource bounds. Replay checks the observed decisions against test cases.
