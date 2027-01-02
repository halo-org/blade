# Kernel analysis and simulation

Run the compiler tests from the repository root after bootstrapping into
build. The harness uses the compiler's internal build mode for its own test
code. Verify the harness before running it in a fresh workspace:

```sh
d=$(mktemp -d)
build/blade --internal-release --std test/blade/support.blade \
    test/runner/process.blade test/blade/gpu/test_cli.blade -o "$d/check-gpu"
build/blade verify "$d/check-gpu" && "$d/check-gpu" "$d/run"
rm -rf "$d"
```

The harness checks [four example kernels](../../../examples/gpu/README.md)
with both compiler tiers. It tests rejection of altered images, invalid
launches and unsafe synchronization, and checks that a failed build leaves
an existing output untouched. It also builds, verifies and runs the kernel,
source, artifact and host tests, resolving GpuHost through --std.

The tests use only Blade. No GPU, device driver or floating-point library is
required. The numeric tests cover rounding boundaries and every 16-bit bit
pattern. The source tests run scalar and vector maps, a subgroup scan, tiled
matrix multiplication and a transpose with two shared-memory layouts.

## Source gate

A kernel is a function with a contract. For example, this map doubles 64
values in two groups of 32 invocations:

```blade
(module Scale
  (export scale)
  (import)

  (contract scale (params (x (slice f32)) (y (mut-slice f32))) (returns unit)
    (uses (read x) (write y))
    (bounds (steps 16))
    (requires (launch 2 64 1) (workgroup 32 1 1)))

  (fn scale (x y)
    (let i (global-id))
    (set! (at y i) (fmul (at x i) (f32 0x40000000)))))
```

The source gate uses the ordinary lexer and parser. It accepts closed modules,
typed slice parameters, read and write permissions, a literal step bound and
explicit launch requirements. It rejects ambient effects, indirect calls,
allocation, recursion, secret types and floating-point control or indexing.
A typed float literal contains **bits**, not a numeric conversion.

- `launch` gives the group count, scalar domain size and vector width, in
  that order. `workgroup` gives local X, Y and Z dimensions. X varies fastest.
- The default buffer length is domain size divided by width. An optional
  `(buffer x 64 4 1)` sets the length in typed elements, alignment in bytes and
  allocation root. `(uniform a 1 4 2)` declares a read-only scalar table. Roots must
  be distinct. Stride, if specified, must equal the element size.
- `(shared-budget 8192)` enables workgroup operations. `(shared-array tile f32 1056)`
  declares 1,056 shared floats,
  charging 4,224 bytes before any alignment padding for the next allocation.
  `(private-array acc f32 1)` declares per-lane storage. Both arrays require initialization.
- `(subgroup-width 32)` selects full 32-lane subgroups. Workgroup X must be divisible by
  32. Unknown profiles fail. There is no shared-memory emulation of a subgroup.

## KIR conventions

`Kernel` holds up to 16 bindings and 256 instructions. Binding numbers start
at zero. The instruction index is the SSA value ID. It starts at one, leaving
zero for an absent operand. `kir-bind` returns false on overflow. `kir-emit` returns
the new ID or zero on overflow. Neither operation truncates its input.

In `KInst`, `imm` holds raw constant bits and must be zero otherwise. The
operands `a`, `b` and `c` name earlier values in scope with these exceptions:

- A memory instruction uses `a` for the binding, `b` for its typed element
  index and `c` for the stored value. Its type matches the buffer. A store
  defines no SSA value. Vector indices count aligned 16-byte elements, not
  scalar components. Booleans are register-only.
- `If` takes a Boolean predicate. `CountedFor` takes unsigned start and
  exclusive stop values and defines the induction variable. `Merge` names
  the matching opener in `a` and ends the scope of all its values.

`lower-kernel` parses one named kernel and checks its types, scopes, layout and
control. Supply an empty name for a single kernel. This is **not** sufficient
for device emission. Run `analyze-kernel` on the result, or use `analyze-source` to do both.

For a map, every global access must use the linear global ID. Requiring
`n = groups * gx * gy * gz * width` gives each invocation a distinct
scalar or vector element.
Uniform reads have a constant in-range index. Global outputs are write-only.
This proof needs no scratch and does not enumerate a potentially large grid.
To count transactions, start with the 128-byte segments touched by a whole
group. Add one for each boundary between warps that falls inside a segment,
since each warp issues its own access. With two-byte elements, warp offsets
alternate by 64 bytes. With wider elements every warp has the same offset.
The starting offset repeats after at most 64 groups.

For workgroups, a forward pass propagates the strongest uniformity class
and its origin along each SSA edge. The only loop-defined value is the
induction variable. The checker treats all loads, including loop-carried
private state, as unknown data. Such data cannot determine an address, loop
bound, branch, shift, integer divisor or shuffle lane. This makes the entire
access trace independent of buffer contents. The bounded checker visits
every group and lane, tracking shared initialization across barriers, readers
and writers within each phase, and unique global output ownership across
the grid. It fails closed if it cannot complete the trace.

## Calling the simulator

Allocate `(gpu-scratch k)` bytes of temporary storage and `(gpu-bytes k)` bytes for global and
uniform buffers. Pack the latter in binding order, rounding each start up to
its declared alignment. The representation is little-endian. `simulate` reads
and writes this storage directly. Discard partial outputs on failure.

The reference arithmetic rounds to nearest, ties to even, preserves signed
zero and subnormals and uses canonical quiet NaNs. Guarded division returns
positive zero for either zero divisor. Relaxed operations use the strict
result in the simulator. No implicit contraction is performed.

`GpuStats` reports lane instruction count, workgroup barriers, shared bytes,
128-byte global transactions and shared bank conflicts. The bank model uses
32 four-byte banks and coalesces broadcasts. On failure, use `gpu-error` and the
failing instruction, group and lane. For divergent barriers, `gpu-taint-path` returns
the instruction IDs from the barrier through its controlling branch or loop
to the source of variation. A zero length means no complete path was written.

Limits are 1,024 source tokens and nodes, 32 nested source scopes, 1,024
lanes per group, 64 KiB shared storage, 65,536 issued steps per group, 64 MiB
of scratch and 262,144 issued instructions per simulated grid. These are
checker limits, not measured GPU capabilities.
