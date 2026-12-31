# Render a camera row across the C ABI

Convert 16-bit samples to 8-bit grayscale in two ways. A C host can pass a
whole row to Blade, or Blade can ask a C sensor driver to read the row and
call Blade once per sample. Both paths use the same zero-heap kernel.

On x86-64 Linux with GCC, ar and pthreads, run from the repository root:

```sh
./bootstrap.sh build
examples/c_interop/run.sh
```

The [script](run.sh) runs both programs as PIE and non-PIE. It checks
all 65,536 sample values at four gains on four threads, then compares
both paths at every width from 1 to 4,096. To inspect the generated C99
headers and relocatable objects, run these commands from this directory
with `blade` on PATH:

```sh
out=$(mktemp -d)
blade audit --strict --nonfunc lib.blade test.blade
blade build --nonfunc lib.blade test.blade -o "$out/test"
blade verify "$out/test"
"$out/test"
blade build --emit=obj --emit-header="$out/lib.h" --nonfunc lib.blade -o "$out/lib.o"
ar rcs "$out/libgray.a" "$out/lib.o"
gcc -std=c99 -O2 -pthread -Wl,-z,text -I"$out" host.c "$out/libgray.a" -o "$out/host"
"$out/host"
blade audit app.blade
blade audit --status app.blade
blade build --emit=obj --emit-header="$out/app.h" --nonfunc lib.blade app.blade -o "$out/app.o"
gcc -std=c99 -O2 -Wl,-z,text -I"$out" bridge.c "$out/app.o" -o "$out/bridge"
"$out/bridge"
```

## Call the library

[host.c](host.c) passes each slice as a pointer and a count **in elements**.
Keep the input and output valid and disjoint throughout the call. The
`gray8` kernel computes `sample * (gain + 1) >> 24`. At gain 65535 this
selects the high byte. `render_gray` returns the number of samples. It
returns zero without writing for an empty row, a row over 4,096 samples,
a short output buffer or zero gain.

## Call the driver

[app.blade](app.blade) accepts a C meter function through the generated
function-pointer parameter of `capture_row`. Blade calls the meter for the
gain, then passes its own `gray8` callback to `sensor_row` in
[bridge.c](bridge.c). The caller supplies the exact width. A zero return
means the width was invalid, the meter was disabled or the driver reported
another count. Discard the output on failure. A driver may have written a
partial row.

The strict audit covers [lib.blade](lib.blade) with [test.blade](test.blade)
as its entry point. Only object builds accept C adapters, so the separate
`audit --status` checks local contracts in `app.blade` but marks bounds
unproved. The `--nonfunc` object build checks those bounds. TVal checks
adapter instructions and stack use, including the edge to `gray8`. It
does not verify C code. Each private adapter names its `axiom` in a
`uses (trust ...)` declaration. The C function must match the ABI, respect
buffer lengths and access modes, retain no pointers, return normally and
call back only through the supplied converter. Its declared stack and step
limits are trusted. The step limit includes all callbacks.
