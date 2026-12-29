# Blade grammar examples

The [reference checks](../../test/reference/test_grammar.py) read the five
modules in this directory. These modules use external operations, proof
hints and the Full-only vector type in [sha256.blade](sha256.blade). They
are not standalone executables.

The [checked](checked/) programs and their manifest exercise every named
rule in both the [Full](../blade.ebnf) and [Core](../blade_core.ebnf)
grammars. This is rule coverage, not coverage of every alternative.

- [Pixels](checked/pixels.blade) nests an open record with explicit offsets
  inside an opaque record with an invariant. A recursive call decreases the
  remaining bit count.
- [Samples](checked/samples.blade) uses generic records, enums and functions.
  A local function and an anonymous function satisfy the same operation
  requirement. An or-pattern groups two cases.
- [Words](checked/words.blade) fills four words through exclusive loans.
  A fifth append fails. A byte view checks the last word without copying it.
- [Table](checked/table.fixture) builds the bytes for 270 at compile time
  and sums their decimal digits at runtime in a pure module.
- [Stream](checked/stream.fixture) uses a handler to remember the last valid
  byte. On invalid input it escapes with 255 instead of returning a digit.

Run from the repository root on x86-64 Linux. The
[manifest](checked/digits.manifest) selects one digit program per row.
Both are complete Blade modules. The `.fixture` suffix keeps these
alternative providers out of directory-wide module checks.

```sh
(
  set -eu
  ./bootstrap.sh build
  b=build/blade_rel
  d=grammar/examples/checked
  run() {
    "$b" audit --strict --nonfunc "$@"
    "$b" build --nonfunc "$@" -o build/grammar-example
    build/grammar-example
  }
  for file in "$d"/*.blade; do
    "$b" check "$file"
    run "$file"
  done
  "$b" check --manifest "$d/digits.manifest" --all-rows
  for row in table stream; do
    run --manifest "$d/digits.manifest" --row "$row"
  done
)
```

Each program checks its results with assertions and exits zero on success.
A passing strict audit does not mean every private claim was proved.
See the [verification guide](../../docs/verification.md) for the distinction
between runtime checks and proof evidence.
