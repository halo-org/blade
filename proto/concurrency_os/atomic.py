"""Tier 2: exhaustive safety checks for coherent single-writer counters and CAS.

An atomic store publishes preceding plain accesses only with release. A load
imports those accesses only with acquire and a reads-from edge. Coherence
permits stale, never regressing, observations. SC/SC uses the execution order.
The model permits stuttering; it does not assume fair or timely propagation.
"""

from collections import deque
from dataclasses import dataclass, replace
from enum import Enum, auto


class Order(Enum):
    Relaxed = auto()
    Acquire = auto()
    Release = auto()
    SeqCst = auto()


@dataclass(frozen=True)
class Publication:
    store: Order = Order.Release
    load: Order = Order.Acquire

    def __post_init__(self):
        if self.store not in (Order.Relaxed, Order.Release, Order.SeqCst):
            raise ValueError("invalid store order")
        if self.load not in (Order.Relaxed, Order.Acquire, Order.SeqCst):
            raise ValueError("invalid load order")

    def observations(self, previous, latest):
        # Each cursor has a single writer and a fixed order on every access.
        if self.store == self.load == Order.SeqCst:
            previous = latest
        return range(previous, latest + 1)

    @property
    def synchronizes(self):
        return self.store != Order.Relaxed and self.load != Order.Relaxed


class Race(Exception):
    """A reachable conflicting plain access, with a shortest prefix."""


def explore(initial, steps):
    parents = {initial: (None, None)}
    todo = deque([initial])
    edges = 0
    while todo:
        state = todo.popleft()
        progress = False
        try:
            for action, successor in steps(state):
                edges += 1
                progress |= successor != state
                if successor not in parents:
                    parents[successor] = (state, action)
                    todo.append(successor)
        except Race as error:
            prefix = []
            while state != initial:
                state, action = parents[state]
                prefix.append(action)
            raise Race(f"{error}; prefix: {list(reversed(prefix))}") from error
        if not progress:
            raise AssertionError(f"no enabled progress from {state}")
    return len(parents), edges


@dataclass(frozen=True)
class Ring:
    slots: tuple[int | None, ...]
    head: int = 0          # produced, release-published by producer
    tail: int = 0          # consumed, release-published by consumer
    seen_head: int = 0     # consumer's last observation
    seen_tail: int = 0     # producer's last observation
    writing: bool = False  # payload copied, head publication pending
    reading: bool = False  # payload taken, tail publication pending

    def invariant(self):
        # A live slot contains its exact FIFO sequence tag. Unpublished writes
        # and reads already change the slot, but not the peer's permission.
        n = len(self.slots)
        if not (0 <= self.seen_tail <= self.tail <= self.seen_head <= self.head
                <= self.seen_tail + n):
            raise AssertionError(self)
        if self.writing and self.head >= self.seen_tail + n:
            raise AssertionError("producer lacks space")
        if self.reading and self.tail >= self.seen_head:
            raise AssertionError("consumer lacks data")
        expected = [None] * n
        for tag in range(self.tail + self.reading, self.head + self.writing):
            expected[tag % n] = tag
        if tuple(expected) != self.slots:
            raise Race("slot ownership or FIFO violation")

    def shift(self):
        # Quotient by complete laps. All cursor differences, reads-from
        # choices, occupied tags and physical indices are translation invariant.
        n = len(self.slots)
        if self.seen_tail < n:
            return self
        tags = tuple(None if t is None else t - n for t in self.slots)
        return Ring(tags, self.head - n, self.tail - n, self.seen_head - n,
                    self.seen_tail - n, self.writing, self.reading)


def verify_ring(capacity, head=Publication(), tail=Publication()):
    """Model try_push and try_pop. No retry loop or lock holds a slot hostage."""
    if capacity <= 0:
        raise ValueError("empty ring")

    def steps(s):
        s.invariant()
        p, c, n = s.head, s.tail, capacity
        if s.writing:
            yield "publish head", replace(s, writing=False, head=p + 1)
        else:
            for k in tail.observations(s.seen_tail, c):
                new = replace(s, seen_tail=k)
                if p - k < n:
                    # For reuse, tail=k must import the previous read at p-n.
                    if p >= n and not tail.synchronizes:
                        raise Race("reuse without happens-before from consumer")
                    slots = list(s.slots)
                    if slots[p % n] is not None:
                        raise Race("overwrite live payload")
                    slots[p % n] = p
                    new = replace(new, writing=True, slots=tuple(slots))
                yield f"load tail={k}", new.shift()

        if s.reading:
            yield "publish tail", replace(s, reading=False, tail=c + 1)
        else:
            for k in head.observations(s.seen_head, p):
                new = replace(s, seen_head=k)
                if k > c:
                    # head=k covers all writes before k, including tag c.
                    if not head.synchronizes:
                        raise Race("read without happens-before from producer")
                    slots = list(s.slots)
                    if slots[c % n] != c:
                        raise Race("read wrong payload")
                    slots[c % n] = None
                    new = replace(new, reading=True, slots=tuple(slots))
                yield f"load head={k}", new

    return explore(Ring((None,) * capacity), steps)


@dataclass(frozen=True)
class Lock:
    phases: tuple[str, ...]
    busy: bool = False
    previous: int | None = None


def verify_spinlock(threads, handoff=Publication(), *, atomic=True):
    """Relaxed polling is only a hint; successful CAS must read the latest unlock."""
    if threads < 2:
        raise ValueError("need contention")

    def steps(s):
        if s.phases.count("held") != int(s.busy):
            raise Race("non-exclusive critical section")
        for i, phase in enumerate(s.phases):
            phases = list(s.phases)
            if phase == "poll":
                # Even an outdated observation of 'free' can lead to a CAS.
                phases[i] = "try"
                yield f"{i} probe", replace(s, phases=tuple(phases))
            elif phase == "held":
                phases[i] = "poll"
                yield f"{i} unlock", Lock(tuple(phases), False, i)
            elif atomic and s.busy:
                phases[i] = "poll"
                yield f"{i} CAS failed", replace(s, phases=tuple(phases))
            else:
                if s.previous not in (None, i) and not handoff.synchronizes:
                    raise Race("lock did not import previous owner's writes")
                phases[i] = "held"
                yield f"{i} acquire", Lock(tuple(phases), True, s.previous)

    return explore(Lock(("poll",) * threads), steps)
