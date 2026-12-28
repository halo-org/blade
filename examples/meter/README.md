# A counter with a limit

[Meter](meter.blade) keeps its tick count private. Call `value` with a shared
loan to read it. Call `tick` with an exclusive loan to increment it. At 100,
`tick` returns false and leaves the count unchanged.

Run from the repository root after building the compiler.

```sh
build/blade_rel build --nonfunc examples/meter/*.blade -o build/meter
build/meter
build/blade_rel audit --status --nonfunc examples/meter/*.blade
```

The [client](main.blade) starts at zero, checks each increment and tries one
extra tick. It exits silently on success. The audit distinguishes the resource
bounds from the contracts. A passing client does not prove a clause marked
`[unproved]`.
