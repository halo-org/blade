"""Conditional theorem: every x in U8, argc=x+1, exits with exits[x]."""

from collections import namedtuple
import language
import machine
from kernel import SM, MX, judge, require

Theorem = namedtuple('Theorem', 'ast image exits stack_bytes')


def check(ast, code, image, schedule, cuts, program, proof):
    nodes, states = language.source(ast), language.mir(code)
    require(type(schedule) is bytes and len(schedule) == len(nodes))
    require(schedule[-1] == len(states) and all(1 <= p <= len(states) for p in schedule))
    # Node witness = one-based MIR PC with the same typed result. The root
    # must denote the unique result of the complete program, not a prefix.
    front = all(node == states[p-1][-1] for node, p in zip(nodes, schedule))

    body = machine.body(image)
    require(type(cuts) is bytes and len(cuts) == 2*len(states))
    stack, start, peak, back = [], 0, 0, True
    for i, expected in enumerate(states):
        end = int.from_bytes(cuts[2*i:2*i+2], 'little')
        require(start < end <= len(body))
        peak = max(peak, machine.execute(body[start:end], stack))
        back &= stack == [values for _, values in expected]
        start = end
    require(start == len(body) and peak <= 128)
    facts = (SM if front else 0) | (MX if back else 0)
    judge(program, proof, facts)
    return Theorem(ast, image, nodes[-1][1], 8*peak)
