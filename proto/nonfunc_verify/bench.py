"""Benchmark verification itself, not fixture construction or startup."""

from pathlib import Path
from statistics import median
from time import perf_counter_ns

import crash
import ct
from examples import SAFE, negative_cases


CASES = tuple(negative_cases())
PAGES = 8


def run():
    for good in SAFE:
        if ct.verify(good) != ct.SECRET:
            raise AssertionError("incorrect result type")
    caught = 0
    for bad, pc, reason in CASES:
        try:
            ct.verify(bad)
        except ct.Leak as error:
            if (pc, reason) != (error.pc, error.reason):
                raise
            caught += 1
        else:
            raise AssertionError(f"accepted {reason} at {pc}")
    return caught, crash.verify(PAGES)


def loc(module):
    return sum(bool(line.strip()) for line in Path(module.__file__).read_text().splitlines())


if __name__ == "__main__":
    caught, proof = run()
    times = []
    for _ in range(31):
        start = perf_counter_ns()
        result = run()
        times.append(perf_counter_ns() - start)
        if result != (caught, proof):
            raise AssertionError("inconsistent verification result")
    print(f"ct_verifier_loc={loc(ct)}")
    print(f"ct_leaks_caught={caught}")
    print(f"crash_verifier_loc={loc(crash)}")
    print(f"crash_states_verified={proof.transaction_cuts + proof.recovery_cuts}")
    print(f"distinct_images={proof.distinct_images}")
    print(f"verify_ms={median(times)/1e6:.6f}")
