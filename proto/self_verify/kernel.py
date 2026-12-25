"""Trusted interpreter and finite invariant proof for untrusted Horn kernels."""

from itertools import product
from struct import iter_unpack


def require(condition):
    if not condition:
        raise ValueError('invalid certificate')


# State is the set of established equalities among source, MIR and machine.
SM, MX, SX = 1 << 1, 1 << 5, 1 << 2


def partitions():
    # Any three denotations, even 256-byte functions, have at most three
    # distinct values. Enumerate labels for those equivalence classes.
    return {sum(1 << (3*i+j) for i in range(3) for j in range(3)
                if label[i] == label[j]) for label in product(range(3), repeat=3)}


def verify(program):
    require(type(program) is bytes and 0 < len(program) <= 256*6)
    rules = tuple(iter_unpack('<HHH', program)) if len(program) % 6 == 0 else ()
    require(rules)
    # Invariant: facts and state are subsets of semantic equality T. Base:
    # empty state. Step: a fired rule's guards are in T, so its outputs must
    # be in T too. This implication for every T proves arbitrary proof length.
    for truth in partitions():
        for external, prior, add in rules:
            require(external & ~(SM | MX) == 0 and (prior | add) < 512)
            if (external | prior) & ~truth == 0:
                require(add & ~truth == 0)
    return rules


def judge(program, proof, facts):
    rules = verify(program)
    require(type(proof) is bytes and len(proof) <= 256 and facts & ~(SM | MX) == 0)
    state = 0
    for token in proof:
        require(token < len(rules))
        external, prior, add = rules[token]
        require(external & ~facts == prior & ~state == 0)
        state |= add
    require(state & SX)
