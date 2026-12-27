# Standard library mutation tests

Run `./test.sh --mutations` from the repository root for the mutation suites
and per-edit verdicts. `./test.sh --full` runs the same suites as parallel
jobs but prints only kill counts on success.

`campaign.cases` lists each source and the files needed to test it. The
first column selects a job. The runner compares the engine's edit list
and each edit against the CLI, checks the original program first and
verifies each emitted image with both compilers. Only a test trap or a
proof failure counts toward the suite total. Compile rejections, reduced
models and equivalent edits have separate counts.

Each equivalent edit needs two lines in `equivalent.cases`, in campaign and
edit order. Copy the exact survivor record and explain why the change
cannot affect the public result for valid inputs. An untested boundary
is not evidence of equivalence. The runner checks the record and count,
not the reasoning. Recheck that reasoning when a source changes.

## Boundary probes

The runner checks supplemental tests on the original before applying them
to survivors. `capacity.blade` initializes a full-size map twice to check
that initialization clears occupied slots. `dense.blade` constructs a valid
CBOR document with one event per byte. A root array with 15 children and
four more array levels of width 16 gives exactly
`1 + 15 * (1 + 16 + 256 + 4096 + 65536) = 1048576` events. Validation still
needs a final call to see the end of the document.

The JSON cumulative length limit is `2^64 - 1`. Testing equality at full
scale would require reading almost 16 EiB. For that single guard edit,
the runner substitutes `2^17 - 1` for the unique limit literal in both
scratch copies. `offset.blade` sends 65536 spaces, then 65535, then one.
Whitespace advances the offset by one per byte without emitting a token.
Prepending `2^64 - 2^17` spaces at full scale leaves the same remaining
length at each step. The original guard admits the exact fit and rejects
the next byte. The mutant rejects the exact fit. This is a reduced-model
kill, not an execution at the full limit or an equivalent edit.
