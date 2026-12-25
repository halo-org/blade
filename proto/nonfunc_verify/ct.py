"""Timing type checker for prevalidated wrapping-u32 IR, not a machine-code proof.

Two runs agree on public inputs. Branch outcomes, memory addresses (disjoint
region + index), and latency operands must then be public too. Bounds and
nonzero divisors are separate safety obligations. cmov is register-only and
must lower to a constant-latency select, never a conditional jump.
"""

from collections import deque
from dataclasses import dataclass
from enum import Enum


class Label(Enum):
    PUBLIC = 0
    SECRET = 1


PUBLIC, SECRET = Label


class Leak(ValueError):
    def __init__(self, pc, reason):
        self.pc, self.reason = pc, reason
        super().__init__(f"instruction {pc}: secret {reason}")


@dataclass(frozen=True)
class Program:
    args: dict[str, Label]
    regions: dict[str, Label]
    code: tuple[tuple, ...]


@dataclass(frozen=True)
class Facts:
    defined: frozenset[str]
    secret: frozenset[str]
    sensitive: frozenset[str]

    def join(self, other):
        # Defined on every path; secret on any path. Region taint is sticky:
        # even a subsequent public store may be to a different index.
        return Facts(self.defined & other.defined, self.secret | other.secret,
                     self.sensitive | other.sensitive)


def _secrets(bindings):
    for name, label in bindings.items():
        if not isinstance(name, str) or not isinstance(label, Label):
            raise ValueError("invalid input type")
    return frozenset(k for k, v in bindings.items() if v is SECRET)


_FIXED = {"mov": 1, "and": 2, "or": 2, "xor": 2, "add": 2, "sub": 2,
          "eq": 2, "lt": 2, "cmov": 3}
_SHIFTS = {"shl", "shr", "rol", "ror"}


def verify(program, *, fixed_latency_shifts=False):
    """Return the inferred result label, or reject with the offending PC."""
    code = program.code
    initial = Facts(frozenset(program.args), _secrets(program.args),
                    _secrets(program.regions))
    pending = deque()
    states = {}

    def enqueue(pc, incoming):
        if type(pc) is not int or not 0 <= pc < len(code):
            raise ValueError(f"invalid jump target {pc}")
        joined = states[pc].join(incoming) if pc in states else incoming
        if joined != states.get(pc):
            states[pc] = joined
            pending.append(pc)

    enqueue(0, initial)
    result = None
    while pending:
        pc = pending.popleft()
        state = states[pc]

        def secret(value):
            if type(value) is int and 0 <= value < 2**32:
                return False
            if value not in state.defined:
                raise ValueError(f"instruction {pc}: undefined word {value}")
            return value in state.secret

        def public(value, reason):
            if secret(value):
                raise Leak(pc, reason)

        match code[pc]:
            case ("br", condition, target):
                public(condition, "branch")
                enqueue(target, state)
                enqueue(pc + 1, state)
                continue
            case ("jmp", target):
                enqueue(target, state)
                continue
            case ("ret", value):
                result = SECRET if secret(value) or result is SECRET else PUBLIC
                continue
            case ("store", region, index, value) if region in program.regions:
                public(index, "store index")
                if secret(value):
                    state = Facts(state.defined, state.secret, state.sensitive | {region})
                enqueue(pc + 1, state)
                continue
            case ("load", dst, region, index) if region in program.regions:
                public(index, "load index")
                taint = region in state.sensitive
            case (op, dst, x, y) if op in ("div", "mod"):
                public(x, op)
                public(y, op)
                taint = False
            case (op, dst, x, count) if op in _SHIFTS:
                if not fixed_latency_shifts:
                    public(count, "shift count")
                taint = secret(x) | secret(count)
            case (op, dst, *args) if _FIXED.get(op) == len(args):
                # Check ALL operands even if the first one is already secret.
                taint = any([secret(value) for value in args])
            case _:
                raise ValueError(f"instruction {pc}: invalid IR {code[pc]}")

        if not isinstance(dst, str):
            raise ValueError(f"instruction {pc}: invalid destination")
        words = state.secret | {dst} if taint else state.secret - {dst}
        enqueue(pc + 1, Facts(state.defined | {dst}, words, state.sensitive))

    if result is None:
        raise ValueError("no reachable return")
    return result
