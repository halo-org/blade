# Schedule a signed batch of jobs

The scheduler accepts four jobs and returns a completion queue followed by a
queue of dead letters. A job can depend on another job in the same batch.
The scheduler retries blocked jobs without holding up the rest of the queue.
It computes the dispatch plan, not the external work. Nothing runs on behalf
of the submitter.

## Try the Linux adapter

From the repository root, run `./bootstrap.sh build` once. Build the adapter
and submit the batch below. The key is public test data.

```sh
jobs=examples/job_scheduler
build/blade_rel build --nonfunc --invariants --std "$jobs/linux.blade" \
  "$jobs/logic.blade" "$jobs/service.blade" -o build/job-scheduler
build/blade_rel verify build/job-scheduler
printf %s 0123456789abcdef0123456789abcdef >build/demo.key
{
  printf '\112\121\060\061\007\007\003\003\021\001\000\002\003\012\042\000'
  printf '\001\000\001\003\063\002\000\004\002\016\104\004\000\000\001\003'
  printf '\344\205\366\252\225\250\301\116\157\326\252\050\067\060\157\160'
  printf '\320\240\204\336\060\054\221\220\332\203\143\007\160\122\354\124'
} >build/request
build/job-scheduler 3<build/demo.key <build/request >build/reply
od -An -v -tx1 build/reply
```

The first four bytes, `04 02 02 05`, mean four jobs, two completions, two dead
letters and five attempts. Job 17 (hex 11) waits for job 34 (hex 22). Job 34
runs first when it arrives at tick 1. Job 17 succeeds on its second attempt,
at tick 2. Job 51 exhausts its two attempts waiting for job 68, which misses
its deadline before it gets a turn.

Keep the same tag but change the first ID. The adapter rejects the batch
without producing a report.

```sh
{ head -c 8 build/request; printf X; tail -c 55 build/request; } >build/tampered
if build/job-scheduler 3<build/demo.key <build/tampered >build/rejected; then
  exit 1
else
  test "$?" -eq 1
  test ! -s build/rejected
fi
```

## Wire format and trust boundary

[The Linux adapter](linux.blade) reads exactly 32 key bytes from file
descriptor 3 and one 64-byte frame from standard input. Both reads require
EOF. Keep the key on a separate trusted channel. Any holder of the key can
issue permissions. The frame authenticates a grant for this batch, not the
identity of the person who submits it. The frame and the report are not
encrypted. The report is not authenticated. The process keeps no replay
state. Use an external replay filter if repeated submission matters.

The first 32 bytes carry the following unsigned fields. Each number takes
one byte. The last 32 bytes are the full HMAC-SHA256 tag over the first 32.

| Offset | Field |
| --- | --- |
| 0–3 | ASCII JQ01 |
| 4 | Tenant 7 |
| 5 | Permission mask: bit 0 permits submission and is required. Bit 1 permits priorities 0 and 1. Bit 2 permits retries. Higher bits must be zero. |
| 6 | Maximum read time, 1 to 8 seconds inclusive |
| 7 | Queue 3 |
| 8–31 | Four six-byte jobs in slot order |

Each job contains a nonzero unique ID, priority (0 to 7), release tick (0 to
7), dependency, attempt limit (1 to 3) and inclusive deadline (release tick
to 15). The dependency is zero for no dependency or a slot number from 1 to
4, never the same slot. References use positions, not IDs. A cycle is valid
input and can produce dead letters.

[The service](service.blade) samples the monotonic clock before reading the
frame and after EOF. It rejects clock failure, regression and excess elapsed
time. The timeout cannot interrupt a blocked read. It handles short reads
and writes. Status 0 means it wrote a complete report. Rejection or a
reported I/O failure returns 1. Discard any output prefix on failure.

## Dispatch rules

[The pure scheduler](logic.blade) verifies the tag and checks every job
before scheduling any work. Scheduling uses logical ticks, not the clock
used for admission. A four-slot timer queue holds initial releases and
retries. With only four jobs, a scan of the pending slots is enough to
choose the next tick and the highest priority ready job. Lower priority
numbers run first, with earlier slots winning ties. Idle time jumps
to the next release. Each selection consumes one tick. A job past its
deadline becomes a dead letter without using an attempt. A job with a
completed dependency or no dependency succeeds. Otherwise it retries after
one tick, then two ticks, subject to its attempt limit. At most 12 selections
are needed. The service uses bounded stack storage and no heap.

The 20-byte report starts with four counts: jobs, completions, dead letters
and attempts. Four records follow, completions first and dead letters last,
in terminal order within each queue. Each record contains the ID, status
(0 for success, 1 for attempts exhausted, 2 for expired), terminal tick and
attempts used.

## Replay without I/O

[The replay](replay.blade) handles the same Console and Clock effects in
memory. It checks 768 schedules across four batches, 16 chunk sizes and 12
read, write, timing or framing conditions. Cases include the exact time
limit, a one-nanosecond overrun, clock rollback, truncated reads, partial
writes and a corrupt tag. It checks exact report bytes and untouched buffer
edges. Eight additional cases exercise zero progress and wrong keys. It
also signs 19 invalid batches to test validation after authentication.
Replay exits silently with status 0.

```sh
jobs=examples/job_scheduler
build/blade_rel build --nonfunc --invariants --std "$jobs/replay.blade" \
  "$jobs/logic.blade" "$jobs/service.blade" -o build/scheduler-replay
build/blade_rel verify build/scheduler-replay
build/scheduler-replay
```
