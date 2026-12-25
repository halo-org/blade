"""Run with python3 proto/concurrency_os/test_model.py; no packages needed."""

import itertools
import json
from pathlib import Path
import unittest

from actors import Actor, check, simulate
from atomic import Order, Publication, Race, verify_ring, verify_spinlock
from trust import Axiom, Call, Device, audit_json, manifest


CHANNELS = {"out": ("a", "b"), "back": ("b", "a")}
SEND = ("send", "out", "x")
RECV = ("recv", "out", "x")
INC = ("inc", "x")
GRAPH = {
    "app.main": (Call("os.boot"), Call("log.emit")),
    "os.boot": (Call("net.tx"), Call("arch.init")),
    "net.tx": (Axiom("dma", "nic", 0x2000, 4096), Call("net.irq"), Call("arch.init")),
    "net.irq": (Call("net.tx"), Axiom("irq", "nic"), Axiom("mmio", "nic", 0x1000, 32)),
    "arch.init": (Axiom("asm", "sti"), Axiom("isa", "x86-64")),
    "log.emit": (Axiom("ffi", "putbyte"), Axiom("isa", "x86-64")),
    "debug.entry": (Axiom("ffi", "debugger"),),
}


class Model(unittest.TestCase):
    rejected = set()

    def race(self, label, fn, *args, error=Race, **kw):
        with self.assertRaises(error) as rejection:
            fn(*args, **kw)
        self.rejected.add(label)
        return str(rejection.exception)

    def test_linear_round_trip(self):
        actors = {"a": Actor(("x",), (INC, SEND, ("recv", "back", "x"), INC)),
                  "b": Actor((), (RECV, INC, ("send", "back", "x")))}
        trace, memory = simulate(actors, CHANNELS, 42)
        self.assertEqual(memory, {"a": {"x": 3}, "b": {}})
        self.assertEqual(len(trace), 7)

    def test_replay_independent_of_actor_declaration_order(self):
        actors = {"a": Actor(("x",), (INC, SEND)), "b": Actor((), (RECV, INC)),
                  "c": Actor(("y",), (("inc", "y"),) * 3)}
        traces = set()
        for seed in range(16):
            trace, memory = simulate(actors, CHANNELS, seed)
            self.assertEqual(memory, {"a": {}, "b": {"x": 2}, "c": {"y": 3}})
            reverse = dict(reversed(list(actors.items())))
            self.assertEqual((trace, memory), simulate(reverse, CHANNELS, seed))
            traces.add(tuple(trace))
        self.assertGreater(len(traces), 1)

    def test_static_post_send_use(self):
        actors = {"a": Actor(("x",), (SEND, INC)), "b": Actor((), (RECV,))}
        msg = self.race("use after move", check, actors, CHANNELS, error=ValueError)
        self.assertIn("inc", msg)

    def test_static_double_send(self):
        actors = {"a": Actor(("x",), (SEND, SEND)), "b": Actor((), (RECV,))}
        msg = self.race("double send", check, actors, CHANNELS, error=ValueError)
        self.assertIn("ownership", msg)

    def test_initial_alias(self):
        actors = {who: Actor(("x",), (INC,)) for who in ("a", "b")}
        self.race("shared mutable actor state", check, actors, CHANNELS, error=ValueError)

    def test_reject_unmatched_receive(self):
        with self.assertRaisesRegex(ValueError, "unmatched"):
            check({"a": Actor(("x",), ()), "b": Actor((), (RECV,))}, CHANNELS)

    def test_reject_reordered_receive(self):
        a = Actor(("x", "y"), (SEND, ("send", "out", "y")))
        b = Actor((), (("recv", "out", "y"), RECV))
        with self.assertRaisesRegex(ValueError, "reordered"):
            check({"a": a, "b": b}, CHANNELS)

    def test_reject_forged_channel_endpoint(self):
        with self.assertRaisesRegex(ValueError, "not sender"):
            check({"a": Actor((), ()), "b": Actor(("x",), (SEND,))}, CHANNELS)

    def test_detect_deadlock_not_race(self):
        a = Actor(("x",), (("recv", "back", "y"), SEND))
        b = Actor(("y",), (RECV, ("send", "back", "y")))
        with self.assertRaisesRegex(RuntimeError, "deadlock"):
            simulate({"a": a, "b": b}, CHANNELS, 0)

    def test_atomic_observations(self):
        relaxed = Publication(Order.Relaxed, Order.Relaxed)
        sc = Publication(Order.SeqCst, Order.SeqCst)
        self.assertEqual(list(relaxed.observations(2, 5)), [2, 3, 4, 5])
        self.assertEqual(list(sc.observations(2, 5)), [5])
        self.assertFalse(relaxed.synchronizes)
        self.assertTrue(sc.synchronizes)
        with self.assertRaises(ValueError):
            Publication(store=Order.Acquire)
        with self.assertRaises(ValueError):
            Publication(load=Order.Release)

    def test_spsc_all_reachable_states(self):
        for capacity in (1, 2, 3, 4):
            states, edges = verify_ring(capacity)
            self.assertGreater(states, capacity)
            self.assertGreaterEqual(edges, 2 * states)

    def test_spsc_mixed_sc_and_acquire_release(self):
        valid = [Publication(w, r) for w in (Order.Release, Order.SeqCst)
                 for r in (Order.Acquire, Order.SeqCst)]
        for head, tail in itertools.product(valid, repeat=2):
            self.assertGreater(verify_ring(3, head, tail)[0], 1)
        sc = valid[-1]
        self.assertLess(verify_ring(3, sc, sc)[1], verify_ring(3)[1])

    def test_spsc_relaxed_mutants(self):
        for cursor, op in itertools.product(("head", "tail"), ("store", "load")):
            order = Publication(**{op: Order.Relaxed})
            witness = self.race(f"{cursor}.{op}", verify_ring, 3, **{cursor: order})
            self.assertIn("publish head", witness)
            if cursor == "tail":
                self.assertIn("publish tail", witness)

    def test_spinlock(self):
        for threads in (2, 3, 4):
            states, edges = verify_spinlock(threads)
            self.assertEqual(edges, threads * states)

    def test_spinlock_split_test_and_set(self):
        witness = self.race("split test and set", verify_spinlock, 2, atomic=False)
        self.assertIn("non-exclusive", witness)

    def test_spinlock_order_mutants(self):
        for op in ("store", "load"):
            order = Publication(**{op: Order.Relaxed})
            witness = self.race(f"lock.{op}", verify_spinlock, 2, order)
            self.assertIn("unlock", witness)

    def test_manifest_cycle_diamond_and_shortest_paths(self):
        audit = manifest(GRAPH, "app.main")
        items = {it.axiom.kind: it for it in audit}
        self.assertEqual(len(audit), 6)
        self.assertEqual(set(items), {"mmio", "dma", "irq", "ffi", "isa", "asm"})
        self.assertEqual(items["mmio"].axiom, Axiom("mmio", "nic", 0x1000, 32))
        self.assertEqual(items["mmio"].via, ("app.main", "os.boot", "net.tx", "net.irq"))
        self.assertEqual(items["isa"].via, ("app.main", "log.emit"))
        self.assertEqual(items["ffi"].axiom.name, "putbyte")
        self.assertEqual(items["asm"].axiom.name, "sti")

    def test_manifest_entry_specific(self):
        self.assertEqual(len(manifest(GRAPH, "debug.entry")), 1)
        self.assertNotIn("ffi", [it.axiom.kind for it in manifest(GRAPH, "os.boot")])
        self.assertEqual(manifest({"pure": ()}, "pure"), ())

    def test_manifest_deterministic_serialization(self):
        rev = {name: body[::-1] for name, body in GRAPH.items()}
        text = audit_json(GRAPH, "app.main")
        self.assertEqual(text, audit_json(rev, "app.main"))
        self.assertEqual(len(json.loads(text)["trust"]), 6)

    def test_manifest_fail_closed(self):
        with self.assertRaises(ValueError):
            Axiom("unsafe", "unmodeled")
        for bad in (Call("missing"), "magic", Axiom("dma", "nic", 0, 8),
                    Axiom("dma", "other", 0x2010, 32)):
            graph = {**GRAPH, "extra": (Call("app.main"), bad)}
            with self.assertRaises(ValueError):
                manifest(graph, "extra")
        with self.assertRaises(ValueError):
            Device(GRAPH, "debug.entry", "nic")

    def test_mmio_bounds(self):
        nic = Device(GRAPH, "app.main", "nic")
        nic.mmio(0x101c, 4, 0x12345678)
        self.assertEqual(nic.mmio(0x101e, 2), 0x1234)
        for addr, width in [(0xfff, 1), (0x1001, 2), (0x1020, 1), (0x1000, 3)]:
            with self.assertRaises(ValueError):
                nic.mmio(addr, width)
        with self.assertRaises(ValueError):
            nic.mmio(0x1000, 1, 256)
        with self.assertRaises(ValueError):
            Axiom("mmio", "wrap", 2**64 - 1, 2)

    def test_dma_masked_irq_latched(self):
        nic = Device(GRAPH, "app.main", "nic")
        nic.cpu_access(0x2000, 4096)
        nic.submit(Order.Release)
        nic.masked = True
        nic.complete()
        with self.assertRaises(ValueError):
            nic.enter_irq()
        nic.masked = False
        nic.enter_irq()
        with self.assertRaises(ValueError):
            nic.enter_irq()
        nic.reclaim(Order.Acquire)
        nic.exit_irq()
        nic.cpu_access(0x2fff, 1)
        with self.assertRaises(ValueError):
            nic.cpu_access(0x2fff, 2)

    def test_dma_bad_handoffs(self):
        nic = Device(GRAPH, "app.main", "nic")
        self.race("DMA without release", nic.submit, Order.Relaxed)
        nic.submit(Order.SeqCst)
        self.race("duplicate transfer", nic.submit, Order.Release)
        self.race("device-owned buffer", nic.cpu_access, 0x2000, 1)
        nic.complete()
        self.race("unsynchronized polling", nic.cpu_access, 0x2000, 1)
        nic.enter_irq()
        self.race("DMA without acquire", nic.reclaim, Order.Relaxed)
        nic.reclaim(Order.SeqCst)
        nic.exit_irq()


if __name__ == "__main__":
    result = unittest.main(exit=False).result
    if result.skipped or not result.wasSuccessful():
        raise SystemExit(1)
    files = ("actors.py", "atomic.py", "trust.py")
    print("model_loc", sum(len(Path(__file__).with_name(f).read_text().splitlines()) for f in files))
    print("tests_passed", result.testsRun)
    print("race_bugs_rejected", len(Model.rejected))
    print("manifest_audit_items", len(manifest(GRAPH, "app.main")))
    print("ring4_states_edges", *verify_ring(4))
    print("lock4_states_edges", *verify_spinlock(4))
