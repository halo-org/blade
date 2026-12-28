# A counter with a limit

[Meter](meter.blade) keeps its tick count private. Call `value` with a shared
loan to read it. Call `tick` with an exclusive loan to increment it. At 100,
`tick` returns false and leaves the count unchanged.

From the repository root, run `./bootstrap.sh build` once before trying
these commands.

```sh
build/blade_rel build --nonfunc examples/meter/*.blade -o build/meter
build/blade_rel verify build/meter
build/meter
build/blade_rel audit --status --nonfunc examples/meter/*.blade
```

The [client](main.blade) starts at zero, checks each increment and tries one
extra tick. It exits silently on success. The audit prints a separate result
for each clause. Compare the `[proved]` stack and step limits for `Meters.tick`
with its `[unproved]` postconditions. Passing this test does not prove the
postconditions for every caller.
