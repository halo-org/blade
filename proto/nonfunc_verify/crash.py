"""Finite redo-WAL model. Atomic sectors, one writer, no media corruption.

Sector 0 is a commit bit; N home sectors and N redo sectors follow. Each
payload is an opaque atom, distinct for every page and generation. A proof
with these names also covers equal payloads by substitution: the protocol
only copies pages and tests the commit bit. Start with a clean journal.
"""

from collections import defaultdict, deque
from dataclasses import dataclass

SYNC, ACK = "fsync", "ack"
MARK, CLEAR = (0, True), (0, False)


def transaction(new):
    redo = tuple(enumerate(new, len(new) + 1))
    install = tuple(enumerate(new, 1))
    return (*redo, SYNC, MARK, SYNC, ACK, *install, SYNC, CLEAR, SYNC)


def visible(image):
    split = 1 + len(image) // 2
    return image[split:] if image[0] else image[1:split]


def recover(image):
    if not image[0]:
        return ()
    return (*enumerate(visible(image), 1), SYNC, CLEAR, SYNC)


def prefixes(initial, commands):
    """Yield (issued command count, possible durable images) at each cut."""
    latest, possible = initial, frozenset({initial})
    yield 0, possible
    for cut, command in enumerate(commands, 1):
        if command == SYNC:
            # On return, every sector holds its latest issued value.
            possible = frozenset({latest})
        elif command != ACK:
            slot, data = command
            if not 0 <= slot < len(initial) or (slot == 0) != isinstance(data, bool):
                raise ValueError(f"invalid sector write: {command}")

            def persist(image):
                return image[:slot] + (data,) + image[slot + 1:]

            # A crash either sees this write last on its sector or not at all.
            # The old set already includes any earlier write reordered last.
            # Independent sectors commute, so no permutation sampling is needed.
            # Reissuing the current value cannot add any outcome: choices
            # on separate sectors are independent until the next barrier.
            if latest[slot] != data:
                latest = persist(latest)
                possible = possible.union(map(persist, possible))
        yield cut, possible


class Violation(ValueError):
    def __init__(self, phase, start, cut, image, reason):
        self.phase, self.start, self.cut, self.image = phase, start, cut, image
        super().__init__(f"{phase} from {start}, after {cut} steps: {image}: {reason}")


@dataclass(frozen=True)
class Proof:
    transaction_cuts: int
    recovery_cuts: int
    distinct_images: int


def verify(n=4, *, commit=transaction, replay=recover):
    """Check atomicity, durability after ACK, and closure under re-crash."""
    if n < 1:
        raise ValueError("need at least one page")
    old, new, stale = [tuple(f"{gen}{i}" for i in range(n))
                       for gen in ("old", "new", "stale")]
    initial = (False, *old, *stale)
    pending, seen = deque(), defaultdict(set)

    def enqueue(image, version):
        if image not in seen[version]:
            seen[version].add(image)
            pending.append((image, version))

    tx = commit(new)
    if tx.count(ACK) != 1:
        raise ValueError("expected one acknowledgement")
    tx_count = recovery_count = 0
    marked = acked = False
    for cut, images in prefixes(initial, tx):
        if cut:
            marked |= tx[cut - 1] == MARK
            acked |= tx[cut - 1] == ACK
        for image in images:
            tx_count += 1
            view = visible(image)
            if view not in (old, new) or (not marked and view != old):
                raise Violation("commit", initial, cut, image, "non-atomic update")
            if (acked or image[0]) and view != new:
                raise Violation("commit", initial, cut, image, "lost commit")
            if cut == len(tx) and image[0]:
                raise Violation("commit", initial, cut, image, "journal still live")
            enqueue(image, view)

    # From any reachable image, recovery must preserve the chosen version at
    # every intermediate crash, and return with clean home pages. Queueing
    # even partial replays proves closure for arbitrarily many restarts.
    while pending:
        start, expected = pending.popleft()
        steps = replay(start)
        for cut, images in prefixes(start, steps):
            recovery_count += len(images)
            if cut == len(steps):
                for image in images:
                    if image[0]:
                        raise Violation("recovery", start, cut, image, "journal still live")
            # Reuse earlier proofs only for exactly the same visible version.
            for image in images - seen[expected]:
                if visible(image) != expected:
                    raise Violation("recovery", start, cut, image, "changed version")
                enqueue(image, expected)
    return Proof(tx_count, recovery_count, sum(map(len, seen.values())))
