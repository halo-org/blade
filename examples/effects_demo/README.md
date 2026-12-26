# Normalize a CSS hex color

Read one `#RGB` or `#RRGGBB` token with an optional final LF. Write eight
bytes, including the LF. Success returns 0. Invalid input returns 1 and
reports `!LENGTH` or `!BYTE:N` with the first bad byte's zero-based offset.
Length is checked first. The CLI also returns 1 on I/O failure.

From the repository root:

```sh
./bootstrap.sh build
e=examples/effects_demo
"$e/target.sh" linux >build/colors-app.blade
build/blade_rel build --nonfunc "$e/color.blade" build/colors-app.blade \
    src/std/host.blade src/std/entry/host_linux.blade -o build/colors
build/blade_rel verify build/colors
printf '#cF0\n' | build/colors     # #CCFF00
printf '#01gXYZ' | build/colors   # !BYTE:3 (exit 1)
```

In [color.blade](color.blade), `normalize` proves that the input to
`Letters.upper` is lowercase ASCII `a` through `f`. The handler proves the
exact conversion and output range. `Paint.rgb` commits the digits only
after all of them pass. `Paint.bad-byte` saves the offset in the last
output digit and escapes through `normalize`, `digit` and `decode`. The
`handle` in `run` yields `false`. Its caller writes the diagnostic prefix
without losing the saved offset. No heap allocation or dynamic dispatch
is needed. The tag tests and call frames still cost steps and stack.

[app.blade](app.blade) uses `Host.Console`. It needs at most nine input
bytes to decide the result. [replay.blade](replay.blade) runs the same
application with an in-memory console under `(pure)`, including short
transfers and injected failures. The checked-in app bounds cover that
stateful handler. [target.sh](target.sh) tightens them for Linux.

```sh
for t in wasm32 arm64; do
    "$e/target.sh" "$t" >"build/colors-$t.blade"
    build/blade_rel build "--target=$t" "build/colors-$t.blade" -o "build/colors.$t"
done
./test/blade/check_effects_demo.sh build
```

For either callable target, the script audits the pure module first,
then projects its header to a single `run` export and adjusts stack caps.
The bodies and step bounds are unchanged. Pass input address, byte count
and a disjoint eight-byte output address in the two-page linear memory.
Keep both buffers beyond static data. ARM64 also takes the base in `x3`.
The test uses offsets 32768 and 65536, runs the ELF in the simulator and
checks Wasm in V8 when Node is available.

`run` costs 1,166 structural steps and zero heap bytes. Its exact stack
bound is 272 bytes on native Dev and audited Release, 288 bytes on ARM64
and 140 abstract live bytes on Wasm, not the engine's native stack.
