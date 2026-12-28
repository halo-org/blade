# Route DNS questions by client address

Send a client IPv4 address and a DNS packet on standard input. The filter
prints one decision per packet. It does not open sockets, forward queries
or generate DNS replies. The address comes from the input, not a trusted
peer.

From the repository root, run `./bootstrap.sh build` once before trying
these commands. The example asks for the A record of `a.` from four
addresses: `10.0.0.1`, `10.23.41.1`, `10.23.42.1` and `192.0.2.1`.

```sh
dns=examples/dns_filter
build/blade_rel build --invariants --nonfunc --std "$dns/linux.blade" \
  "$dns/filter.blade" "$dns/service.blade" -o build/dns-filter
build/blade_rel verify build/dns-filter
ask() {
  printf '\023\022\064\001\000\000\001\000\000\000\000\000\000'
  printf '\001a\000\000\001\000\001'
}
{
  printf '\012\000\000\001'; ask
  printf '\012\027\051\001'; ask
  printf '\012\027\052\001'; ask
  printf '\300\000\002\001'; ask
} | build/dns-filter 2>build/dns-log
cat build/dns-log
```

Standard output shows `A`, `DENY`, `B` and `DENY` on separate lines. At
clean EOF the filter writes the last three decisions to standard error,
oldest first. The `cat` command displays that trace: `DENY`, `B`, `DENY`.
The 112-byte trace ring holds three events even for the longest decision.
It overwrites older events as new packets arrive.

## Input and decisions

Each record starts with four address bytes in network order and a
one-byte length. Exactly that many bytes of DNS wire data follow. The
filter accepts one IN question of type A or AAAA, no other sections and
no trailing bytes. Only the recursion desired flag may be set. Malformed
or unsupported packets produce `BAD` and processing continues.

For a valid query the longest matching client prefix wins. The `A` and `B`
outputs name routes, not DNS record types.

| Client prefix | Decision |
| --- | --- |
| `10.0.0.0/8` | `A` (primary route) |
| `10.23.0.0/16` | `DENY` |
| `10.23.42.0/24` | `B` (backup route) |
| No match | `DENY` |

The filter retries short transfers. EOF inside a record, a ninth record,
a failed or regressing clock or an I/O error ends the run with status 1.
Bytes already written remain visible. The filter only drains the trace
at a record boundary on EOF.

## Replay in memory

The [service](service.blade) calls the [pure filter](filter.blade) and
uses only `Console` and `Clock`. Replace the [Linux handlers](linux.blade)
with [memory handlers](replay.blade) to run 1,728 deterministic schedules.

```sh
dns=examples/dns_filter
build/blade_rel build --invariants --nonfunc --std "$dns/replay.blade" \
  "$dns/filter.blade" "$dns/service.blade" -o build/dns-replay
build/blade_rel verify build/dns-replay
build/dns-replay
```

Replay exits silently with status 0 on success. For each transfer limit
from 1 to 16 bytes it checks framing cuts, invalid names, policy boundaries,
trace wraparound, clock faults and every output cut in the eight-record
stream. It checks the input position, exit status, both output prefixes
and the untouched bytes around them.
