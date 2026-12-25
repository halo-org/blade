"""Closed-world trust graph and a single-device, coherent DMA/IRQ contract."""

from collections import deque
from dataclasses import asdict, dataclass
import json

from atomic import Order, Race


@dataclass(frozen=True)
class Call:
    target: str  # module-qualified function


@dataclass(frozen=True)
class Axiom:
    kind: str
    name: str
    base: int | None = None
    size: int | None = None

    def __post_init__(self):
        if not self.name or self.kind not in {"isa", "mmio", "asm", "ffi", "irq", "dma"}:
            raise ValueError("unknown trust item")
        if self.kind in {"mmio", "dma"}:
            if (type(self.base) is not int or type(self.size) is not int or
                    self.base < 0 or self.size <= 0 or self.base + self.size > 2**64):
                raise ValueError("invalid physical range")
        elif self.base is not None or self.size is not None:
            raise ValueError("unexpected physical range")


@dataclass(frozen=True)
class Item:
    axiom: Axiom
    via: tuple[str, ...]


def manifest(graph: dict[str, tuple[Call | Axiom, ...]], entry: str):
    """Report one shortest call path for each dependency, including cyclic graphs."""
    queue = deque([(entry,)])
    seen = set()
    items = {}
    while queue:
        path = queue.popleft()
        function = path[-1]
        if function in seen:
            continue
        if function not in graph:
            raise ValueError(f"unresolved call {function}")
        seen.add(function)
        calls = set()
        for op in graph[function]:
            if isinstance(op, Call):
                calls.add(op.target)
            elif isinstance(op, Axiom):
                key = op.kind, op.name
                if items.setdefault(key, Item(op, path)).axiom != op:
                    raise ValueError(f"conflicting axiom {key}")
            else:
                raise ValueError(f"unmodeled operation {op}")
        queue.extend(path + (callee,) for callee in sorted(calls))

    # No second capability may alias a device register or a leased DMA buffer.
    ranges = sorted((item.axiom.base, item.axiom.size) for item in items.values()
                    if item.axiom.base is not None)
    for (start, length), (next_start, _) in zip(ranges, ranges[1:]):
        if start + length > next_start:
            raise ValueError("overlapping physical ranges")
    return tuple(items[key] for key in sorted(items))


def audit_json(graph, entry):
    report = {"entry": entry, "trust": [asdict(it) for it in manifest(graph, entry)]}
    return json.dumps(report, sort_keys=True, separators=(",", ":"))


class Device:
    """One outstanding transfer. Device completion raises a latched, maskable IRQ."""

    def __init__(self, graph, entry, name):
        grants = {it.axiom.kind: it.axiom for it in manifest(graph, entry)
                  if it.axiom.name == name}
        if not {"mmio", "irq", "dma"} <= grants.keys():
            raise ValueError("missing device axioms")
        self.regs = grants["mmio"]
        self.buffer = grants["dma"]
        self.owner = "cpu"
        self.masked = self.active = False
        self.registers = {}

    def mmio(self, addr, width, value=None):
        # The model grants one aligned, indivisible register access only.
        if (type(addr) is not int or type(width) is not int or
                width not in (1, 2, 4, 8) or addr % width or addr < self.regs.base or
                addr + width > self.regs.base + self.regs.size):
            raise ValueError("invalid MMIO access")

        if value is None:
            return sum(self.registers.get(addr + i, 0) << (8 * i) for i in range(width))
        if type(value) is not int or not 0 <= value < 1 << (8 * width):
            raise ValueError("invalid MMIO value")
        for i, byte in enumerate(value.to_bytes(width, "little")):
            self.registers[addr + i] = byte

    def cpu_access(self, addr, size):
        if self.owner != "cpu":
            raise Race("CPU access before DMA ownership returned")
        if (type(addr) is not int or type(size) is not int or size <= 0 or
                addr < self.buffer.base or addr + size > self.buffer.base + self.buffer.size):
            raise ValueError("outside DMA buffer")

    def submit(self, order):
        if self.active or self.owner != "cpu" or order not in (Order.Release, Order.SeqCst):
            raise Race("DMA handoff needs ownership and release")
        self.owner = "device"

    def complete(self):
        if self.owner != "device":
            raise ValueError("no transfer in flight")
        self.owner = "pending"

    def enter_irq(self):
        if self.active or self.masked or self.owner != "pending":
            raise ValueError("IRQ unavailable")
        self.active = True

    def reclaim(self, order):
        if not self.active or self.owner != "pending" or order not in (Order.Acquire, Order.SeqCst):
            raise Race("DMA return needs IRQ completion and acquire")
        self.owner = "cpu"

    def exit_irq(self):
        if not self.active or self.owner != "cpu":
            raise ValueError("IRQ not acknowledged")
        self.active = False
