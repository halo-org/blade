# Workspace frequency report

Run from the repository root after `./bootstrap.sh build`:

```sh
b=./build/blade_rel
a=examples/workspace_sync
$b audit --strict --nonfunc --std $a/report.blade $a/check.blade
$b test --nonfunc --std $a/report.blade $a/check.blade
$b test --nonfunc --std $a/report.blade $a/sync.blade $a/sim.blade
$b audit --status --nonfunc --std $a/report.blade $a/sync.blade $a/main.blade
$b build --nonfunc --std $a/report.blade $a/sync.blade $a/main.blade -o build/workspace_sync
$b verify build/workspace_sync
bin=$PWD/build/workspace_sync
(
  cd "$(mktemp -d)" || exit 1
  echo '4 9 9 2' > first.log
  echo '2 9' > second.log
  WORKSPACE_REPORT=summary.txt "$bin" first.log second.log
  cat summary.txt
)
```

The CLI accepts one to four `.log` files, each up to 1,024 bytes. Separate
unsigned decimal IDs with spaces, tabs or line breaks. Empty files are valid.
The report counts up to 256 events and 32 distinct IDs. Its `top` section
lists the three most frequent IDs, breaking ties by lower ID. `by-id` lists
all counts in ascending numeric ID order. Both sections use `ID count` rows.

Set `WORKSPACE_REPORT` to a `.txt` destination. Use relative paths of at
most 128 bytes without parent components, in a trusted directory. The path
check does not resolve symlinks. The CLI writes `summary.txt.tmp` for the
example above and renames it only after a complete write and close. This
provides atomic replacement, not crash durability. A console failure after
rename can report failure even though the new file is in place.

`report.blade` is the pure aggregation and formatting core. The strict audit
checks it and its dependencies, including loop and output bounds. `sync.blade`
reads the environment and files through effects. Both programs use zero heap.
The full status audit also covers imported libraries with unproved contracts.
`sim.blade` checks captured output, missing configuration, malformed and empty
inputs, and read, partial-write and rename faults. It verifies that failed
writes leave the old file in place and remove the temporary file.
