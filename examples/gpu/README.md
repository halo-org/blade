# GPU dispatch

A handler supplies the device. The caller supplies the byte budget, allocates
buffers and chooses when to transfer or map data. Launch never converts a
host slice to a device pointer.

## Check and build a kernel

From the repository root with a bootstrapped compiler:

	kernel=examples/gpu/tiled_transpose.blade
	build/blade check "$kernel"
	build/blade inspect --gpu "$kernel"
	build/blade build --target=spirv "$kernel" -o build/transpose.spv
	build/blade build --target=ptx "$kernel" -o build/transpose.ptx
	build/blade verify build/transpose.spv
	build/blade verify build/transpose.ptx

Use one closed module with a single exported function. Its contract must
include both launch and workgroup requirements. The ordinary parser reads
the module. The kernel checker accepts only the
[device subset](../../test/blade/gpu/README.md#source-gate). It checks both
targets in memory, without a GPU. A build publishes only the selected,
verified image. Both formats use entry point main.

The inspector shows the launch, scalar or vector load widths, shared bytes,
barrier count and estimated memory traffic. For this transpose, a 32×32
workgroup uses a tile with a 33-float row stride. The extra column brings
the allocation to 4,224 bytes and avoids shared bank conflicts. Try
triad_map.blade for four-wide loads, prefix_scan.blade for a scan across
subgroups or tiled_sgemm.blade for a matrix product with two tile phases.

Verification recognizes Blade's SPIR-V 1.5 and PTX 7.8 (sm_80) images by
content. It checks the encoded launch contract against the instructions and
repeats the kernel safety proofs. It is not a general validator for foreign
shader modules or a check that a particular device supports the launch.

## Try the CPU handler

Import GpuHost and pass --std to resolve the host API. The
[GPU tests](../../test/blade/gpu/README.md) exercise dispatch with a CPU
handler, without a Vulkan or CUDA installation. The replay tests use the
compiler's internal test harness. They do not certify the host module
under public `blade check`. A host proof failure such as `E006` still
blocks a checked host build even when the kernel itself passes.

The host test shows how to handle all three operations of Gpu. The replay
handler pins a verified SPIR-V or PTX image with gpu-pin. It checks the
request against the decoded kernel and runs the interpreter over the
caller's device memory. It takes one or two input buffers and a final
output, allocated in external binding order. Size the memory and scratch
with gpu-bytes and gpu-scratch. The replay handler requires a ready output
before a workgroup launch. Upload it or initialize it through a write mapping.

- gpu-arena accepts a byte budget from 1 through 2⁴⁰. Check gpu-lost after
  reservation. A budget outside this range or a zero generation from the
  handler leaves the arena unusable. gpu-alloc bumps an aligned offset. A zero
  root from gpu-info means the allocation failed. gpu-unused supplies the
  absent second input of a two-buffer kernel. Release every owner, including
  empty ones. Close the arena only after all releases.
- gpu-upload and gpu-download explicitly transfer a whole allocation.
  gpu-map obtains a nonzero mapping token from the handler. Access the
  handler's mapped region only during this loan. A write mapping must
  initialize the entire allocation. gpu-unmap confirms the release fence.
  The arena permits one mapping at a time.
- gpu-dispatch borrows inputs and takes an exclusive output loan through
  completion. gpu-submit instead consumes all three owners. gpu-await
  consumes the Flight. Check gpu-finished before using any result. gpu-take
  moves a single owner out by slot (0, 1 or 2). gpu-drain consumes the
  completion and releases any owners left in it.
- An ambiguous completion, lost device or bad acknowledgement quarantines
  the arena. Do not unpin, reuse or free that memory until the driver has
  independently established that no device access remains. There is no
  implicit retry or automatic deallocation.

## Bind a Linux broker

Supply an exclusive, connected Linux SOCK_SEQPACKET descriptor, with a
receive timeout and sufficient socket buffers, as handler state. Forward
control, upload and download to gpu-broker, gpu-broker-upload and
gpu-broker-download respectively. A short or failed transfer is an error.
Discard the connection after an error. Stage at most 1 MiB per record.
Larger transfers require an explicit mapping.

Each request is one 256-byte little-endian record of 32 unsigned 64-bit
words. Words 0 through 7 are BLDGPU1 followed by NUL, command, device,
arena generation, registered module ID, fence, arena byte budget and
binding count. Each of the three remaining eight-word slots contains
device, allocation root, generation, element type, length, byte offset,
byte count and phase. The slot order is X, optional Y, Z. Single-buffer
commands use X. Numeric values are defined in std/gpu/gpu.blade.

For upload, send the staging bytes in the next record. The response is a
264-byte record echoing every request byte followed by a nonzero result:

| Command | Successful result |
| --- | --- |
| Reserve | New, unique arena generation |
| Allocate, Release | Allocation root |
| Upload, Download | Exact byte count |
| MapRead, MapWrite, Unmap | Mapping token |
| Launch, Wait | Unique fence for this submission |
| Close | Arena generation |

Download follows the response with a separate data record. MapRead must
make device writes visible. Unmap must finish any required host flush.
The broker owns the allocation table. It must validate every field and
reject stale generations, duplicate ownership, out-of-budget requests,
incompatible bindings, accesses to outstanding buffers and invalid state
transitions. Never trust a handle or module merely because a client sent it.

## Use the C adapter

Generate the header used by driver.h and link the object into the broker:

	build/blade build --emit=obj --emit-header=build/blade_gpu.h --nonfunc \
	    examples/gpu/adapter.blade -o build/blade_gpu.o

Include build and examples/gpu on the header search path. The broker
supplies the callbacks for its Vulkan or CUDA implementation. Register
only modules that passed independent artifact verification. Pin the
registered bytes and actual allocation generations, offsets, access
modes and extents. Construct the trusted launch template from this ledger,
not from the incoming packet. Match the declared exact dispatch count,
local shape, float controls and subgroup requirements against the device.
Do not silently change precision or insert tail workgroups. Each lease
accepts one launch and its matching wait. The adapter checks wire identity
against the lease, not the correctness of the broker's ledger or callbacks.
