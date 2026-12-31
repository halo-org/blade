# System V AMD64 interop

Run `test/integration/c_interop/check.sh` from the repository root after
bootstrapping. It builds two C99 hosts with GCC, as PIE and non-PIE, and
runs the callback tests on four threads. Pass a compiler path as the first
argument to check a different build.

From this directory, with `blade` on PATH:

```sh
blade audit stats.blade
blade build --emit=obj --emit-header=stats.h stats.blade -o library.o
gcc -std=c99 -O2 -pthread -Wl,-z,text threads.c stats.c library.o -o host
./host
```

The header describes the exported functions. A slice takes two argument
registers, one for its element pointer and one for its length in elements.
The pointer is const for a shared slice. A reference takes one register.
Provide the matching record layout in C, as in `totals.h`. Each signature
can use at most six integer registers and return an integer, bool or unit.
The host must satisfy Blade preconditions and keep borrowed memory valid
and exclusive where required.

## Calling C

In `stats.blade`, the private function `accumulate` declares the types and
access modes for `c_stats`. Its sole expression `(extern c_stats mix)` passes
all its parameters in order and appends a pointer to the exported System V
bridge for `mix`. Omit the last name for an ordinary C call. A passed Blade
callback takes scalar arguments. A C function may borrow scalar buffers or
open records of scalar fields but may not return a loan. For mutable slice
arguments, leave a loan mode inferred, as in `rewrite`, or use an exclusive
reference in the signature to enable the checked loan boundary.

For a callback supplied by the host, declare a `callback` axiom instead of
an `extern` axiom. The first u64 argument carries the address in Blade. The
generated prototype uses the corresponding C function-pointer type. Only a
host entry point can supply this argument, directly from its first parameter
at a single call site. It cannot save the address or pass it as data.

Both forms require a local axiom and a qualified `(trust Module.symbol)` in
the adapter's uses row. The audit lists each axiom and the trust boundary.
The C implementation must match the signature, return normally, respect
access modes, retain no borrowed addresses and never reenter Blade except
through a supplied callback. These are assumptions, not C verification.

`c-stack` bounds external stack use, including red-zone and linker costs.
TVal checks the adapter bytes, including the call site, and models the
external call on a separate image with 40 bytes of adapter overhead. A
passed Blade callback adds an edge to the checked export, so its stack is
charged separately and cycles fail verification. `c-steps` covers the entire
C call including all callback invocations. Allow at least 32 more steps for
the adapter. Calls through these adapters enable resource checking for the
object even without `--nonfunc`.
