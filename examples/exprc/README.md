# Compile postfix expressions to Linux executables

Run these commands from the repository root on x86-64 Linux. Both the
interpreter and the generated executable print `-10` followed by a newline.

```sh
./bootstrap.sh build
build/blade prove examples/exprc/*.blade
build/blade build --nonfunc examples/exprc/*.blade examples/exprc/linux/*.blade -o build/exprc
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

## What the proof covers

Run `build/blade prove examples/exprc/*.blade` to check the pure machine
in `machine.blade`. To replay certificates, create an empty directory and
add `--cache=DIR` after `prove`. The module contains the executable ALU,
byte writers and decimal primitives used by the Linux application, followed
by the specifications and proofs. The proof kernel checks both the runtime
contracts and the ghost lemmas.

- `GhostExpr` has separate unary and binary operators so a well-formed
  expression cannot request the wrong arity. `eval` specifies the value.
  The arithmetic uses explicit wrapping `u64` operations. The bitwise cases
  use the same primitives as the interpreter, whose contracts check the
  corresponding bitwise operations.
- `compile` constructs a typed postfix `Program`. `ThenBinary l r op` means
  emit `l`, then `r`, then the packet for `op`. The machine pops the right
  operand first. `agree` proves the result by induction on tree depth.
  `state` proves that running the compiled program on any stack leaves
  `Push (eval e) s`. The three `emit-` lemmas show that this stack effect
  composes in emission order, including when the right child runs above
  the left child's result.
- `compiler-correct` proves `output (compile e) seed = interpret e seed`
  after the final pop. Both sides use the signed decimal specification.
  Its one-byte `Seq u8` seed supplies storage for a singleton sequence.
  Each character overwrites that byte, including the sign and newline.
  The unsigned magnitude of a signed word takes at most 19 decimal digits.
- Each nonliteral operator tag stores the complete instruction packet in
  display order, including the pops and push. `write-byte` proves the low
  byte and the shifted remainder. `put-little` and `put-opcode` check the
  write bounds and preserve the slice length.

The theorem is about the typed machine, not arbitrary x86 instructions or
ELF files. It does not verify the correspondence between a packet's bytes
and processor semantics. The Linux adapter in `linux/` handles parsing,
validation, array indexing, packet placement, the decimal buffer, ELF layout
and system calls. The adapter is built with resource checks and tested,
not proved equivalent to the ghost model. `blade verify` checks the native
compiler executable, not the standalone programs it generates.

Run `examples/exprc/check.sh` to exercise both layers. It checks that changing
an operation, operand order, induction step or output invalidates a proof
even with a warm cache. It compares the entire compiler ELF with and without
the ghost definitions, checks exact instruction bytes for every operator
and runs 150 generated programs against the interpreter and expected output.
