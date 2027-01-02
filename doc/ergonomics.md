# Bindings, cleanup and inline tests

## Bytes and mutable locals

`'a'` is the integer literal `97`, not a one-byte slice. Use one printable
ASCII character or one of these escapes in single quotes.

| Literal | Byte |
| --- | ---: |
| `'\0'` | 0 |
| `'\t'` | 9 |
| `'\n'` | 10 |
| `'\r'` | 13 |
| `'\''` | 39 |
| `'\\'` | 92 |

Double-quoted strings accept `\n`, `\r`, `\t`, `\\` and `\"`. The zero
escape `\0` is for character literals only. Use `"\r\n"` for the two bytes
of a protocol line ending.

`(mut x expr)` is shorthand for `(let (mut x) expr)`. The initializer runs
once. Use `(type u64 0)` to give the binding an explicit type and `set!` to
change it. Rebinding `x` changes the local, not its initializer. In a pure
function you can update `(mut row (Row n))` when `Row` contains only a
count. You can also use `row` as handler state with `(state row)`. A
constructor or factory that returns a record without loans gives you a
separate value. Binding a slice to a mutable name does not give you
exclusive access to its bytes. See [borrowing storage](contracts.md#borrow-storage).

## Test private code in its module

Save this as `lines.blade`. The scanner counts at most eight leading tabs.

```blade
(module Lines
  (export main)
  (import)

  (contract skip-tabs (params (s (slice u8))) (returns u64) (uses (read s)))

  (fn skip-tabs (s)
    (mut n (type u64 0))
    (for i 0 8
      (when (== i (len s)) (return n))
      (when (!= (at s i) '\t') (return n))
      (set! n (+ n 1)))

    n)

  (test "tabs stop before CRLF"
    (assert (== (skip-tabs "\t\t\r\n") 2))
    (assert (== (at "\r\n" 1) '\n')))

  (contract main (params) (returns u64) (uses) (ensures (== result 0)))

  (fn main () 0))
```

```sh
blade test lines.blade
blade check --tests lines.blade
blade build lines.blade -o lines
```

A top-level `(test "name" ...)` takes no parameters. An empty `()` after
the name is optional. With inline tests, `blade test` checks the program
and runs a generated entry point instead of calling the application's
`main`. A test-only module needs no `main`. Tests run in input order, then
declaration order within each input. The first failed assertion stops the
run. Without inline tests, `blade test` runs the ordinary entry point.

If an `assert` written in the test body fails, the program prints
`FAIL test "name" at file:line:column` to standard error and exits with
status 255. Change the expected count above to 3 to try it. An assertion
inside a helper does not get this test label.

For a test program that reads a seed, `blade test --replay HEX` passes
`--replay` and the seed as the first two arguments, before any arguments
you supply after `--`. Use 1 to 16 hex digits. The test program must
interpret the seed.

Tests are private to the declaring module. They obey the same type, loan,
effect and purity checks as its functions. Use `--tests` with `check` or
`build` to include them explicitly. Ordinary builds strip the test
declarations before checking their bodies. Adding or removing these
tests leaves the production ELF byte-for-byte identical. A production
build alone does not establish that the tests type-check.

## Propagate a failure or choose a fallback

`try` and `or-else` recognize two-variant enums with `Some` and `None`, or
`Ok` and `Err`. `Some`, `Ok` and `Err` carry a payload. `None` does not.
The enum name, tag numbers and declaration order need not match a
particular convention. Generic instances work too.

The compiler expands both forms into local bindings and branches. Neither
needs a heap allocation or a runtime helper. Each yields a value. Use a
`let` binding with `_` to discard it.

- `(try expr)` evaluates `expr` once. It yields the success payload or
  returns the original `None` or `Err` from the enclosing function. The
  return type must accept that same enum. There is no conversion between
  different result instances.
- `(or-else expr fallback)` also evaluates `expr` once. It yields the
  success payload or evaluates `fallback` on failure. The fallback must
  produce the payload type. It does not run on success.

## Leave a scope in a defined order

`defer` attaches cleanup to the current body. The compiler inserts the
cleanup at exits. There is no runtime registration stack. The cleanup
itself still executes and counts toward the resource budget.

Only reached declarations apply. Evaluate the outgoing value first,
then run cleanups from inner to outer scope, newest first in each scope.
Statements within one cleanup run in source order. This applies to normal
completion, `return`, failed `try` and the scopes exited by `escape`. A
loop body cleans up on each iteration. An escape unwinds skipped call
frames up to the receiving handler. A resuming operation or task suspension
does not exit the caller's scope. This is not trap recovery.

Cleanup uses the bindings visible at the declaration and reads them when
it runs. Do not refer to later bindings or shadow a binding at a cleanup
exit. A cleanup must be nonempty. It cannot contain another `defer`,
`return`, `escape` or `try`.

In this example the first call records `21`. On the second call `try`
returns before the second `defer`, so the trace contains only `1`. Save it
as `cleanup.blade` and inspect the two helpers with
`blade inspect --contracts cleanup.blade`. Neither promises what it writes.
The caller cannot use the implementation of an opaque helper as evidence
for its assertions. Expect `blade test cleanup.blade` to report `E006`
before running the program.

```blade
(module Cleanup
  (export main)
  (import)

  (enum Count u8
    (Ok 0 u64)
    (Err 1 u64))

  (contract note (params (trace (mut-slice u8)) (digit u8)) (returns unit)
    (uses (write trace)))

  (fn note (trace digit) (set! (at trace 0) (+ (* (at trace 0) 10) digit)))

  (contract increment (params (value Count) (out (mut-slice u8))) (returns Count)
    (uses (read value) (write out)))

  (fn increment (value out)
    (defer
      (note out 1))
    (let n (try value))
    (defer
      (note out 2))
    (Ok (+ n 1)))

  (contract main (params) (returns u64) (uses) (ensures (== result 0)))

  (fn main ()
    (let (mut out) (type (array u8 1)))
    (let good (type Count (Ok 6)))
    (let bad (type Count (Err 3)))
    (assert (== (or-else (increment good out) 0) 7))
    (assert (== (at out 0) 21))
    (set! (at out 0) 0)
    (assert (== (or-else (increment bad out) 0) 0))
    (assert (== (at out 0) 1))
    0))
```

## Check inferred limits

Blade checks resource limits even when you omit `bounds`. It derives peak
stack bytes and steps. It also infers heap use for a private body, but an
export promises zero heap bytes. A written budget without `heap` also
permits zero heap bytes. See [types and resource bounds](types-and-resources.md)
for symbolic limits. Keep explicit limits when a change in cost must break
the build. Certificates and the ARM64 and Wasm32 targets require explicit
bounds.

Use `blade inspect --cost` to inspect stack peaks and compare charged and
inferred costs. Look for `(bound inferred)` where the compiler derived the
limit. Calls charge declared heap and step limits when available. The
inferred cost uses the body. Steps measure bounded work, not elapsed time.

`check`, `build` and `test` reject excessive or unbounded costs. A decreasing
loop still needs a provable trip bound. Unbounded call cycles fail the
native stack check.

## Reuse module checks

`--cache=DIR` opts into an on-disk cache of module interfaces and proofs.
Use an existing directory and acyclic imports. Run these commands from
the repository root.

```sh
mkdir -p build/cache
blade build --cache=build/cache examples/meter/meter.blade examples/meter/main.blade -o build/meter
blade test --cache=build/cache examples/meter/meter.blade examples/meter/main.blade
blade bench --cache=build/cache --trials 3 examples/meter/meter.blade examples/meter/main.blade
```

A native build writes a `.biface` and `.bproof` pair per module. A missing
half or invalid pair is an error, not a miss. Retry with a fresh directory.
`blade check --cache=DIR` can [reuse proofs](proofs.md#reuse-proofs-and-check-the-native-result)
without writing module interfaces.

Module cache hits and misses go to standard error. A hit does not skip running
the tests or benchmark. An inline test build is distinct from the
application build. For `test` and `bench`, put the cache option before
`--`. Arguments after `--` go to the program.
