# Compile postfix expressions to Linux executables

Run these commands from the repository root on x86-64 Linux. Both the
interpreter and the generated executable print `-10` followed by a newline.

```sh
./bootstrap.sh build
build/blade build --nonfunc examples/exprc/*.blade -o build/exprc
build/blade verify build/exprc
build/exprc --interpret '2 3 + 4 6 - *'
build/exprc -o build/answer '2 3 + 4 6 - *'
build/answer
```

Pass the expression as one quoted argument. Separate tokens with spaces,
tabs or line breaks. A literal has one to nineteen decimal digits and an
optional leading minus sign. Its value must fit in a signed 64-bit word.
`neg` negates one operand and `~` complements its bits. The binary operators
are `+`, `-`, `*`, `&`, `|` and `^`. Arithmetic wraps modulo 2^64. For
example, `9223372036854775807 1 +` prints `-9223372036854775808`.

The input limit is 8,192 bytes, 255 tokens and a tree height of 64, counting
a literal as height one. Exactly one result must remain. The CLI exits
with status 2 for bad arguments or expressions, or 3 for an output error.
`-o` creates a new file and never overwrites an existing one. If writing
or closing fails, discard the incomplete file.

## Comparing the two evaluators

`parse` stores a tree in postfix order, one node per token. `valid` replays
the stack of subtree roots to check each child index, operator arity and
height. `eval` reads previously computed values by node index. `interpret`
formats the final value as signed decimal. These functions use no heap.

`emit` compiles the operations, not the interpreter's answer. After each
node, the machine stack contains one 64-bit value per live subtree root.
A literal pushes its immediate in 11 bytes. A unary operation replaces the
top value in 5 bytes. Binary operations pop the right operand into RCX
and the left into RAX, then push the result in 6 bytes total, or 7 for
multiplication. A final one-byte pop restores the stack and leaves the
answer in RAX. `body-size` counts these bytes before emission. Both
`emit` and `link` return zero without writing on an invalid tree or a short
output buffer.

`link` adds a 120-byte ELF header and program header for one read-only
executable segment, then a 93-byte output routine after the expression.
The routine preserves the sign, divides the unsigned magnitude by ten and
fills a 32-byte stack buffer backwards. It writes the digits and newline
to stdout and calls `exit_group` with status 0 on a complete write or 1 on
failure.

Run `examples/exprc/check.sh` to check the inline tests, build and verify
`exprc`, and compare output bytes and exit status across the interpreter,
expected results and generated programs. `blade verify` checks the compiler
executable, not the standalone ELF programs it generates.
