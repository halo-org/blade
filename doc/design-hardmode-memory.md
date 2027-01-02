# Two-phase memory contracts

Size and map storage in the host. Pass typed slices to a processing kernel
that declares `(pure)` and `(heap 0)`. Repeat setup at a phase boundary if
the next phase needs more space. The caller chooses the capacity and handles
failure. Neither a pure kernel nor a collection can request more memory
from the system. A zero heap charge does not bound stack space or copies.

## Account for setup

Heap counts requested bytes, not live bytes. For a helper whose only heap
charge is a single guarded `mmap` of an entry parameter, let C be its
published ceiling. If the caller proves an argument ceiling K no larger
than C, charge K at that call. For example, a 4096-byte request to a helper
bounded by 1 GiB fits `(heap 4096)` but fails `(heap 4095)`. An unknown or
larger argument ceiling does not reduce the published charge. Do not apply
this shortcut to multiple or repeated allocations or recursive helpers.

A literal is its own ceiling. A guard that rejects `n > N` before the
request bounds a `u64` by the literal N. A product `(* n S)` with literal
stride S has ceiling N times S only if that product fits in a `u64`.
Check the count before multiplying. Testing a wrapped byte size alone does
not establish that the storage fits the elements.

E052 reports excess or unbounded heap use. Its help reads "declare a
sufficient constant `'(heap BYTES)'` bound and use a constant mmap length
or a u64 guarded by a literal ceiling".

## Lay out the host workspace

Use `Workspaces` outside the pure module. All offsets and sizes are in bytes.

1. Start a `Layout` with `(layout-init capacity)`. Call
   `(layout-reserve (mut-ref l) count stride align (mut-ref out))` for each
   region. Count and stride must be positive. Alignment must be a power of
   two from 1 through 4096, the alignment available at the mapping base.
   Round the previous end up to the requested alignment. Check for overflow
   and require count to fit in the remaining capacity divided by stride.
   Success writes a `Span` with `offset` and `size` and advances
   `(layout-used (ref l))` to the new end. Failure changes neither output.
2. Initialize a `Workspace` with `(workspace-empty)`. Call
   `(workspace-map 0 (mut-ref w) n)` once for the required extent. This
   needs `linux` and `(trust Workspaces.mmap)`. The mapping must be empty
   and n must be in 1 through 1073741824. A successful mapping supplies n
   zeroed bytes for the lifetime of the process. Read the mapped length
   with `(workspace-size (ref w))`.
3. Check `WorkspaceStatus` before using any result. `Ok` means success.
   `Invalid` denotes bad dimensions, alignment or mapping arguments,
   `Overflow` denotes unrepresentable arithmetic and `Oom` denotes too
   little capacity or a failed mapping.
4. For a single typed loan, `(workspace-u32 (mut-ref w) span)` and
   `(workspace-u64 (mut-ref w) span)` check the range, alignment and whole
   element count. Check the status before accessing the items. Bind the
   result to a mutable local to write through the typed view.
   For simultaneous loans, pass `(workspace-bytes (mut-ref w))` to a host
   function. Partition its slice parameter with `window` and use `view-as`
   only on suitably aligned windows of byte-safe layouts.

## Borrow and budget the kernel

A writable argument may share a backing allocation with another argument
only when the loan checker proves the ranges disjoint. For example,
`(window mem 0 mid)` and `(window mem mid (- n mid))` share an immutable
split point. The first range excludes the split point. Two disjoint literal
ranges also work. Overlap, unknown relative order and borrowing the whole
parent alongside a writable child remain errors. Layout success alone does
not tell the checker that two arbitrary offsets are ordered. Keep `mmap`,
`view-as` and ambient I/O out of pure code.

Use `(len m.entries)` in `steps` for a direct slice or mutable slice field
of an entry struct or a struct borrowed by `ref` or `mut-ref`. This names
the entry length, not a later replacement slice. A loop bounded by this
length contributes that factor. At a call with argument `table`, substitute
`(len table.entries)` for `(len m.entries)`. The existing degree, term
count and coefficient checks still apply. An insufficient bound fails with
E053. See [resource bounds](types-and-resources.md#bound-a-scan-by-the-input-length).

## Reuse storage

In `Scratch`, `(scratch-init buf)` starts a sealed cursor over a caller's
mutable byte slice. Its used length never exceeds
`(scratch-capacity (ref s))`. Save `(scratch-mark (ref s))` before temporary work.
`(scratch-try-reserve (mut-ref s) n (mut-ref out))` advances by n and
writes the previous offset and size n to a `ScratchSpan`. If n exceeds
remaining capacity it returns false without changing the cursor or span.
Write a byte with `(scratch-put (mut-ref s) index byte)`. An index outside
the used prefix returns false without a write. Read a window of the prefix
from `(scratch-bytes (mut-ref s))`.
End all such loans before `(scratch-rewind (mut-ref s) mark)`. Rewinding
past the current end returns false without moving it. Rewind does not
clear memory. Discard spans in the retired suffix before reusing it.

For persistent collections, supply disjoint destination storage:

- `(imap-rehash-into (mut-ref m) entries slots)`
- `(str-map-rehash-into (mut-ref m) entries keys)`
- `(ring-grow-into (mut-ref r) buf)`

Validate the destination shape and capacity for all live data before any
write. Failure returns false with the collection and backing buffers
unchanged. Success switches the descriptor to the caller's replacement
storage. Maps preserve live bindings. The ring preserves logical byte order
and starts at head zero. No operation implicitly frees the old backing.

## Inspect stack and copy costs

Read the `stack` peak in `blade inspect --cost` as a call-chain cost. The
peak includes more than the local frame. A function with a local frame of
at least 4096 bytes or a by-value aggregate copy of at least 1024 bytes
gets an extra field:
`(advisory (frame-bytes N) (large-frame) (large-copy (bytes W) (at OFFSET)))`.
Only applicable flags appear. W is the largest such copy width, not a
cumulative cost. OFFSET locates the site in the source file. Prefer a
caller-provided destination and initialize it in place. Small functions
have no advisory. Symbolic steps report `bound` and `charged` without
repeating the charge as an inferred value.
