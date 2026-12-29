# x86-64 instruction checks

Run `make -C test/isa_x86_64 check` on x86-64 Linux with AVX2, GNU Make,
GNU objdump, GCC, Clang and the GCC address and undefined behavior
sanitizer runtimes. The three builds share a fresh bootstrap under
`build/isa_x86_64/inputs`. Use `make -C test/isa_x86_64 census` for just the
static checks with the default C compiler.

## Static coverage

[census.c](census.c) walks Lisp0, both self-hosted compilers and the checked
and raw Release images for each native benchmark. Both build paths count,
even if a checked build accepts the tuned code unchanged.

The walk starts at the ELF entry and stops before the function directory
or Lisp0's trailing data. It recognizes inline literals by the jump and
address that reference them. Lisp0 also puts messages after calls to its
fatal routine. Every direct branch, call, function entry and Lisp0 dispatch
entry must land on a decoded instruction. Every shorter prefix of each
instruction must report a fetch fault.

The walk writes only instruction bytes to `code.bin`. GNU objdump decodes this
stream independently. The comparison checks boundaries, mnemonics, direct
targets and explicit ModRM memory addresses. Offsets in `listing` refer to the
flat stream, not the original ELF. The walk assumes these emitters' layout
and does not execute the stream or validate arbitrary ELF files.

## Execution checks

[diff.c](diff.c) compares generated sequences against hardware. It checks
registers, defined flags, vector state and memory. CPU feature values are
inputs to the model, not queries from it. The report shows which optional
SHA, BMI2 and AVX-512 paths ran natively. Model checks still run without
those features. Only native comparisons count toward `diff_sequences`.

[elf_test.c](elf_test.c) compares small generated programs against known
outputs and exit codes in both the model and Linux. Invalid encodings,
truncated instructions and malformed image controls never run natively.
A rejection can mean the instruction is outside the modeled subset, not
that a processor would reject it.
