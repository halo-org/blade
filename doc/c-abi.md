# Calling between C and Blade on System V AMD64

`blade build --emit=obj` produces a relocatable x86-64 ELF object, not
an executable. A C host supplies the entry point. Export at least one
Blade function. Put `--emit=obj` immediately after `build`. Put the optional
`--emit-header=PATH` next and use a different path for the object.

## Build and link a host

The integration example passes buffers, updates a record and exercises
both callback directions from four threads. From the repository root,
with `blade` on `PATH`:

```sh
src=test/integration/c_interop
mkdir -p build/interop
blade audit "$src/stats.blade"
blade build --emit=obj --emit-header=build/interop/stats.h --nonfunc \
  "$src/stats.blade" -o build/interop/stats.o
gcc -std=c99 -O2 -pthread -Wl,-z,text -fPIE -pie -Ibuild/interop \
  "$src/threads.c" "$src/stats.c" build/interop/stats.o -o build/interop/host
build/interop/host
```

For a non-PIE executable, replace `-fPIE -pie` with `-fno-pie -no-pie`.
Use the same object in both builds. `-Wl,-z,text` rejects dynamic text
relocations. Use `-pthread` when compiling and linking the threaded host.
The host must synchronize shared writes. The example gives each thread
its own mutable state. `test/integration/c_interop/check.sh` exercises
both link modes and checks rejected declarations.

## Match the exported signature

The generated C99 header declares exported functions. Use distinct,
nonreserved C identifiers. The ABI has six integer argument registers.
There is no spill to stack arguments for a wider signature.

| Blade value | C representation | Registers |
| --- | --- | ---: |
| Integer or `bool` | Matching fixed-width integer or `bool` | 1 |
| Reference | Pointer to the referenced value | 1 |
| Slice | Element pointer followed by `size_t` length in elements | 2 |

Return an integer, `bool` or `unit`. The latter maps to `void`. Pass records
by reference, not by value. The header forward-declares record types.
Supply the matching definition, including field order and alignment, as
in `test/integration/c_interop/totals.h`. A shared slice uses a pointer
to const elements. A mutable slice requires writable storage. For example,
`transform` uses all six registers for two slices, a salt and a bias.

The C caller must satisfy preconditions, supply valid lengths and keep
storage alive for the call. Respect exclusive loans and disjointness
requirements. A prototype cannot enforce these obligations.

## Call C under an explicit trust assumption

Declare the axiom in the importing module and use a private, bounded
adapter. This excerpt from `StatsApi` passes a Blade function to C.

```blade
(axiom c_stats (extern noescape no-reentry) (c-stack 8192) (c-steps 65536))

(contract accumulate (params (src (slice u8)) (dst (mut-ref Totals)) (seed u64))
  (returns u64)
  (extern c_stats mix)
  (uses (read src) (write dst) (trust StatsApi.c_stats))
  (bounds (stack 9216) (steps 66000)))

(fn accumulate (src dst seed) (extern c_stats mix))
```

The adapter body is one `extern` expression. It forwards its arguments
in order. The optional final name appends a pointer to the exported
System V bridge for `mix`. This callback takes scalar arguments and costs
one register in the call to `c_stats`. Give the callback explicit bounds.
Its step limit cannot exceed `c-steps`. Omit the name for a plain call.
The object contains an undefined function symbol (`SHN_UNDEF`) and an
`R_X86_64_PLT32` relocation. The linker must resolve it.

Imports may borrow scalar buffers or references to open records with
scalar fields and no invariant. They cannot return a loan. For a mutable
slice adapter, use `mut-slice` and name the destination in the `write`
group. The adapter and its callers must declare the qualified trust
dependency. See `rewrite` and `transform` in `stats.blade`.

`blade audit` lists the axioms and trust dependencies. A pure module
cannot contain or reach these axioms. The C implementation must match the
ABI, honor access modes, retain no borrowed addresses, return normally and not reenter
Blade except through the supplied callback.

## Accept a callback from C

Use a `callback` axiom instead of a named external symbol.

```blade
(axiom visitor (callback noescape no-reentry) (c-stack 8192) (c-steps 4096))

(contract visit (params (hook u64) (src (slice u8)) (seed u64)) (returns u64)
  (extern visitor)
  (uses (trust StatsApi.visitor) (read src))
  (bounds (stack 8704) (steps 4200)))

(fn visit (hook src seed) (extern visitor))
```

The exported `call_hook` takes the callback as its first `u64` parameter.
Its C prototype uses a typed function pointer. Pass that parameter
directly to the adapter at one call site. Blade cannot construct, save
or reuse the address, or call that entry point itself. The adapter calls
the pointer with the remaining arguments. This direction allows scalar
buffers but not borrowed records.

## What the verifier checks

TVal checks adapter instructions, register placement, call targets and
return handling. It measures the native call graph on a verification
image before emitting the object. A passed Blade callback adds a checked
edge to its bridge. Cyclic callback chains fail verification. `blade verify`
checks standalone native images, not linked C programs.

External calls enable resource checking even without `--nonfunc`. The
compiler checks these budgets but cannot prove that the C code meets them.

- `c-stack` accepts 1 to 1048552 bytes. Include the red zone and linker
  overhead. Allow another 40 bytes for the adapter. TVal charges the
  stack of a passed Blade callback separately.
- `c-steps` accepts 1 to 4294967295 steps. Include all invocations of a
  passed callback. Allow at least 32 more steps for the adapter.

Object builds reject process arguments, effect handlers, stack fuel and
the module cache. The native body must fit below 1 MiB before bridges.
The limit is 4096 native frames including export bridges.
