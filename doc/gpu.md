# Check and build a GPU kernel

Blade can check a kernel and produce SPIR-V or PTX without a device, a
shader compiler or a GPU runtime. Running it on hardware needs a handler
that binds device allocations and enforces the checked launch.

## Double 64 floats

Save this module as `scale.blade`. The contract specifies two workgroups,
64 scalar elements and one element per invocation. Each workgroup has 32
lanes along X. The literal `0x40000000` is the binary32 representation of
2.0, not an integer to convert at runtime.

```blade
(module Scale
  (export scale)
  (import)

  (contract scale (params (x (slice f32)) (out (mut-slice f32))) (returns unit)
    (uses (read x) (write out))
    (bounds (steps 16))
    (requires (launch 2 64 1) (workgroup 32 1 1)))

  (fn scale (x out)
    (let i (global-id))
    (set! (at out i) (fmul (at x i) (f32 0x40000000)))))
```

With a bootstrapped `blade` on your path:

```sh
blade check scale.blade
blade inspect --gpu scale.blade
blade build --target=spirv scale.blade -o scale.spv
blade build --target=ptx scale.blade -o scale.ptx
blade verify scale.spv
blade verify scale.ptx
```

`check` recognizes the paired `launch` and `workgroup` clauses in the
parsed contract. It checks the kernel and verifies **both** target images
in memory. `inspect --gpu` and `check --format=sexp` run the same checks
and print a summary. `build` checks the requested target and publishes the
verified bytes by renaming a staged file. A failed proof leaves the old
output in place.

A kernel proof is about this launch and these bindings. It does not
establish that the output implements the algorithm you intended. For
example, replacing the scale factor with 3.0 changes the result without
changing the buffer sizes or index bounds. Compare outputs with an
independent reference as well as verifying the image.

## Choose the launch and storage

Use one closed module with one exported function, no imports and no
ambient effects. The function returns `unit`. Declare reads on `slice`
parameters and writes on `mut-slice` parameters. Global outputs cannot be
read inside the kernel. Ordinary Blade syntax still applies, but the
kernel subset excludes general calls, recursion, allocation, handlers,
secret data and arbitrary ghost declarations.

| Requirement | Meaning |
| --- | --- |
| `(launch groups n width)` | Dispatch `groups` workgroups along X. The scalar domain has `n` elements. Width is 1 or 4. |
| `(workgroup x y z)` | Local dimensions. X varies fastest. Use positive dimensions, Z at most 64 and at most 1,024 lanes per group. |
| `(buffer x 64 4 1)` | Bind parameter `x` to 64 typed elements with four-byte alignment and allocation root 1. |
| `(uniform a 1 4 2)` | Bind a read-only table. A map must use a constant in-range index. |
| `(shared-budget 4224)` | Allow up to 4,224 bytes of shared storage per workgroup, including alignment padding. |
| `(shared-array tile f32 1056)` | Allocate shared scratch for one workgroup. |
| `(private-array sum f32 1)` | Allocate one private float per lane. |
| `(subgroup-width 32)` | Require full 32-lane subgroups. Local X must be a multiple of 32. |

By default each parameter has `n / width` elements, natural alignment and a
distinct allocation root. Buffer lengths and indices count **typed
elements**: at width 4 a `v4f32` is one 16-byte element. An explicit stride,
if supplied after the root, must equal the element size. Alignment must
be a power of two from the element size through 4,096 bytes. Roots must be
nonzero and distinct. The host must enforce those assumptions for actual
allocations; separate binding numbers do not make overlapping memory safe.

### Tier 1: maps

A map uses `global-id` as the global index. Blade checks the equation
`n = groups × x × y × z × width` rather than enumerating the whole grid.
There is no implicit tail. Changing 64 to 63 in `Scale` fails this check.
Use `load4` and `store4` with four-wide types, as in the
[streaming triad](../examples/gpu/triad_map.blade).

### Tier 2: workgroups

A shared budget or subgroup declaration enables workgroup operations.
Use integer indices, counted loops and explicit barriers. The checker
tracks which values are uniform across the grid, workgroup or subgroup.
A barrier must be reached uniformly by its workgroup. A collective needs
uniform control in the participating subgroup. A divergence diagnostic
traces instruction IDs back through the controlling expression.

Blade checks the access trace for the declared launch. A lane cannot use
an uninitialized tile or private element. Conflicting shared accesses need
separate barrier phases. Each global output element must be written by
exactly one invocation across the grid. Memory values and floating-point
data cannot decide control flow or addresses. The checker rejects traces
it cannot finish within its limits. It does not sample a few lanes and
extrapolate.

- [Transpose](../examples/gpu/tiled_transpose.blade) uses a 33-float stride
  for a 32-column tile. Dropping the barrier exposes a conflicting access;
  lowering the budget to 4,223 bytes fails the storage check.
- [Prefix scan](../examples/gpu/prefix_scan.blade) uses shuffles within
  subgroups and a shared array of subgroup totals.
- [Tiled matrix product](../examples/gpu/tiled_sgemm.blade) accumulates in
  private storage and synchronizes before reusing shared arrays.

## Read the report

For `Scale`, `(load-widths 1)` describes scalar loads. The checker counts
320 lane instructions and four 128-byte global transactions: two for the
input, two for the output. The transpose reports 4,224 shared bytes,
four workgroup barriers across the grid and zero modeled bank conflicts.
The bank model uses 32 four-byte banks and coalesces broadcasts. These
counts describe the checked access pattern, not device timings or an
occupancy prediction.

## Diagnose a rejection

Kernel instruction IDs start at one. Groups, lanes and bindings start at
zero. External bindings follow parameter order. Shared and private arrays
follow in declaration order.

- **Conflicting accesses.** The diagnostic names the instruction, group,
  lane and binding. Separate shared reads and writes by different lanes
  with a uniform `(barrier)`. A workgroup barrier cannot give two
  invocations exclusive ownership of the same global output.
- **Non-uniform control.** Read the KIR variation path from the barrier or
  collective through the enclosing branch or loop to the varying value.
  Guard the per-lane work, not the barrier.
- **Shared memory.** Compare the reported byte count with `shared-budget`.
  Include alignment padding and keep the total within 65,536 bytes.
- **Image mismatch.** A KIR instruction ID identifies a mismatch with the
  embedded contract, not a source line. Rebuild from the checked module.
  Even an extra newline after the image terminator fails verification.

## Verify and dispatch

`blade verify FILE` selects a verifier by content, not by extension. The
GPU verifier decodes the embedded contract, checks instruction and operand
agreement, repeats the kernel safety checks and requires an exact end of
file. It accepts Blade's canonical SPIR-V 1.5 and PTX 7.8 (`sm_80`)
encodings. It is not a validator for arbitrary third-party shaders. A
successful check does not authenticate the image or prove it came from a
particular source file. Pin the exact bytes that passed verification.

The device entry point is `main`. Bind external buffers in parameter
order. SPIR-V uses descriptor set zero; PTX takes 64-bit device pointers.
The driver must check the actual workgroup and subgroup profile, storage
limits, alignment and floating-point controls. Do not silently change the
launch, round up the grid or replace an unsupported subgroup operation.

To integrate the host, import `GpuHost` with `--std` and supply a `Gpu`
handler. Use explicit upload, download or scoped mapping. Keep buffers
pinned until the fence completes. See the [host API and Linux broker
protocol](../examples/gpu/README.md) and the [CPU interpreter tests and
checker limits](../test/blade/gpu/README.md).
