# Replace a partitioned Raft leader

Run three replicas in one process. Give node 1 a value to replicate, then
isolate it before the next write. Node 1 still considers itself the leader,
but it cannot commit that write alone. Elect node 2 on the other side of
the partition and bring node 1 up to date.

From the repository root, run `./bootstrap.sh build` once before trying
these commands.

```sh
raft=examples/raft_kv
build/blade_rel build --invariants --nonfunc --std "$raft/linux.blade" \
  "$raft/cluster.blade" "$raft/service.blade" -o build/raft
build/blade_rel verify build/raft
{
  printf '+VOTE 1\r\n+PUT 1 x 42\r\n'
  printf '+CUT 1\r\n+PUT 1 x 99\r\n+GET 1 x\r\n'
  printf '+VOTE 2\r\n+PUT 2 x 7\r\n+GET 1 x\r\n+GET 3 x\r\n'
  printf '+CUT 0\r\n+SYNC 2\r\n+GET 1 x\r\n'
} | build/raft 2>build/raft-trace
cat build/raft-trace
```

Read the replies on standard output in command order:

1. Node 1 commits `42`. After `CUT 1`, its write of `99` returns `-PENDING`.
   The local read still returns `:42`.
2. Nodes 2 and 3 form a majority and commit `7`. Node 1 still returns `:42`,
   while node 3 returns `:7`.
3. `CUT 0` restores the links. `SYNC 2` replaces node 1's uncommitted `99`.
   Its final read returns `:7`.

The `cat` command shows the last four decisions from standard error:
`G3:`, `C0+`, `S2+` and `G1:`.

## Commands and replies

Standard input is a batch of RESP simple strings. Start each command with
`+`, use one space between fields and end with CRLF. Nodes are numbered 1
to 3. A key is one lowercase ASCII letter. A value is an unsigned decimal
integer from 0 to 4294967295 with at most ten digits.

| Command | Effect |
| --- | --- |
| `VOTE n` | Trigger an election at node `n`. An existing leader returns `-LEADER`. |
| `PUT n k v` | Propose a write at `n`. Only a committed write returns `+OK`. |
| `GET n k` | Read the latest committed value at `n` as a RESP integer, or `_` if absent. |
| `CUT n` | Isolate `n` in both directions. `CUT 0` restores every link. |
| `SYNC n` | Send log entries and commit notices from `n` to reachable peers. |

A cut replaces the previous cut. Changing links does not itself send any
messages. Each election, write or sync runs ten rounds of requests and
replies. This gives a connected peer time to vote, receive all eight log
entries and learn the commit index. A sync can return `+OK` while a peer
is still isolated. Reads are local and can be stale.

`PUT` and `SYNC` return `-FOLLOWER` if the target is not a leader. A node
that finishes the rounds without leadership returns `-NOVOTE`. A pending
write can still commit if the same leader later reaches a majority. Each
replica has eight log slots. Overwriting a key also uses a slot. A proposal
on a leader with no free slots returns `-FULL`. There is no disk storage,
compaction, background timer or real network. Each run starts with empty
logs.

The [service](service.blade) waits for EOF and rejects batches larger than
512 bytes before sending any replies. It processes at most 32 commands.
On success it writes the last four decisions, or fewer for shorter runs,
to standard error in order. Each trace line contains the first letter of
the command, the node number and the first byte of the reply. A malformed
command, a 33rd command, a failed or regressing clock or an I/O failure
ends the run with status 1. Bytes already written remain visible.

## Replay a partition in memory

The [cluster](cluster.blade) uses the Raft message API and reads only the
committed prefix of each log. The service uses `Console` and `Clock` and
records each decision in a trace ring. Replace the [Linux handlers](linux.blade)
with [memory handlers](replay.blade) to exercise the same code without
reading the system clock or opening any files.

```sh
raft=examples/raft_kv
build/blade_rel build --invariants --nonfunc --std "$raft/replay.blade" \
  "$raft/cluster.blade" "$raft/service.blade" -o build/raft-replay
build/blade_rel verify build/raft-replay
build/raft-replay
```

Replay exits silently with status 0 on success. The 1,360 schedules cover
all six assignments of replica roles, transfer limits from 1 to 16 bytes,
failed elections, replacement and recovery of pending writes, a full log,
clock faults, malformed input and short writes to both output streams.
The checks compare exact reply and trace bytes, input consumption and the
untouched bytes around each output buffer. They test these schedules, not
all possible executions of Raft.
