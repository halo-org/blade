"""Tier 1: finite actor IR. Values are private counters, not shared references."""

from collections import deque
from dataclasses import dataclass
from random import Random


@dataclass(frozen=True)
class Actor:
    owns: tuple[str, ...]
    code: tuple[tuple[str, ...], ...]


def check(actors: dict[str, Actor], channels: dict[str, tuple[str, str]]):
    """Check all instructions before scheduling. Each FIFO has one source and sink."""
    resources = [token for actor in actors.values() for token in actor.owns]
    universe = set(resources)
    if len(universe) != len(resources):
        raise ValueError("aliased initial owner")
    for source, sink in channels.values():
        if source not in actors or sink not in actors or source == sink:
            raise ValueError("invalid channel endpoints")

    sent = {name: [] for name in channels}
    received = {name: [] for name in channels}
    for who, actor in actors.items():
        local = set(actor.owns)
        for op in actor.code:
            match op:
                case ("inc", token) if token in local:
                    continue
                case ("send", ch, token) if token in local:
                    if ch not in channels or channels[ch][0] != who:
                        raise ValueError("not sender")
                    local.remove(token)
                    sent[ch].append(token)
                case ("recv", ch, token) if token in universe and token not in local:
                    if ch not in channels or channels[ch][1] != who:
                        raise ValueError("not receiver")
                    local.add(token)
                    received[ch].append(token)
                case _:
                    raise ValueError(f"{who}: invalid operation or ownership: {op}")
    if sent != received:
        raise ValueError("unmatched or reordered linear messages")


def simulate(actors, channels, seed):
    check(actors, channels)
    random = Random(seed)
    inbox = {name: deque() for name in channels}
    memory = {who: dict.fromkeys(actor.owns, 0) for who, actor in actors.items()}
    work = {who: deque(actors[who].code) for who in sorted(actors)}
    trace = []
    while any(work.values()):
        ready = [who for who, code in work.items() if code and
                 (code[0][0] != "recv" or inbox[code[0][1]])]
        if not ready:
            raise RuntimeError("channel deadlock")
        who = random.choice(ready)
        op = work[who].popleft()
        trace.append((who, op))
        local = memory[who]
        match op:
            case ("inc", token):
                local[token] += 1
            case ("send", ch, token):
                inbox[ch].append((token, local.pop(token)))
            case ("recv", ch, token):
                name, value = inbox[ch].popleft()
                if name != token or name in local:
                    raise AssertionError("linear FIFO invariant")
                local[name] = value
    return trace, memory
