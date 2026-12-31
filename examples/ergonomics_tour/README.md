# Blade ergonomics tour

Each file is a standalone pure program. Its `main` checks a sample in
memory and exits with status zero on success. The entry point declares
stack and step limits and a zero-byte heap budget. Helpers omit `bounds`
so the compiler infers their costs.

From the repository root, run one program with the bootstrapped compiler.
Change `file` to try the others.

```sh
file=examples/ergonomics_tour/defer_cleanup.blade
build/blade audit --strict --nonfunc "$file"
build/blade cost "$file"
build/blade test --nonfunc "$file"
build/blade build --nonfunc "$file" -o build/tour
build/blade verify build/tour
build/tour
```

`blade test` runs the inline tests instead of `main`. A normal build omits
those tests. Add `--tests` to `audit --strict --nonfunc` to include them
in the report.

## Close a line on every exit

[defer_cleanup.blade](defer_cleanup.blade) renders up to three uppercase
ASCII tags as a JSON array followed by a newline. Each loop iteration
closes its own quote. Function-level `defer` blocks run in reverse order,
so the closing bracket precedes the newline. A bad tag stops the loop
and returns false. The cleanup still turns `A!B` into a complete line
containing `["A","?"]`. An oversized batch returns before touching the
previous line.

## Parse a duration

[result_pipeline.blade](result_pipeline.blade) accepts `MM:SS` followed
by LF or CRLF, with an optional leading tab. Both fields range from
`00` to `59`. The sample `"\t09:14\r\n"` represents 554 seconds.

`try` propagates a missing digit from `pair`. The first `or-else` maps a
missing pair to 60, outside the valid range. The next `try` propagates
which field failed. Only the caller chooses whether to replace that
error with a default. A successful parse of `00:00` keeps zero without
evaluating the fallback.

## Filter a batch of log records

[log_filter.blade](log_filter.blade) accepts batches of up to 256 bytes.
Each LF-separated row contains a level (`I` or `E`), a colon and two
millisecond digits. The last row need not end in LF. `scan` rejects an
oversized batch without changing the summary.

`mut` binds the start of the next row. Each row borrows a window of the
input. `defer` counts the row even if `try` exits on a bad digit. The
`or-else` fallback counts malformed rows. Only valid `E` rows contribute
to the error count and total time. For `"I:99\nE:12\nE:03\n"` the result
is three rows, two errors and 15 milliseconds.
