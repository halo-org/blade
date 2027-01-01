# Derive a configuration tool

Build two Linux commands from the same [record definitions](records.derive).
The first command parses options and writes a configuration. The second checks
that the configuration survives a JSON and CSV round trip. Both use fixed
buffers and zero heap.

Run the following commands from the repository root after `./bootstrap.sh build`.
They pass the [Derive module](../../std/macros/derive.blade) explicitly.

## Parse flags and choose an output format

```sh
d=examples/derive_config
set -- "$d/main.blade" "$d/records.derive" std/macros/derive.blade
./build/blade audit --strict --nonfunc "$@"
./build/blade test --nonfunc "$@"
./build/blade build --nonfunc "$@" -o build/derive-config
./build/blade verify build/derive-config
build/derive-config --help
build/derive-config --format CSV --name 'pool,west' --workers=8 --trace
```

The last command writes two lines with CRLF endings.

```csv
name,workers,trace
"pool,west",8,true
```

[The CLI](main.blade) packs up to eight arguments into a 32,768-byte buffer.
Each argument has a starting offset and a byte count.
`cli-parse-Flags` updates defaults for the supplied options.
The `dispatch` macro matches the case-sensitive labels of `Format` using
`show-Format`. The renderer uses `eq-Format` to select a writer.

| Option | Accepted values | Default |
| --- | --- | --- |
| `--format` | `JSON`, `CSV` or `Show` | `JSON` |
| `--name` | 1 to 64 printable ASCII bytes | `nightly` |
| `--workers` | 1 to 32 | `4` |
| `--trace` | Presence sets the flag | `false` |
| `--help` | Print generated usage and exit | `false` |

JSON and Show produce one line ending in LF. Show prints raw values for
inspection. Use JSON for input to the second command.

## Check both encodings

```sh
d=examples/derive_config
set -- --std "$d/roundtrip.blade" "$d/decode.derive" "$d/records.derive" std/macros/derive.blade
./build/blade audit --status --nonfunc "$@"
./build/blade test --nonfunc "$@"
./build/blade build --nonfunc "$@" -o build/derive-roundtrip
./build/blade verify build/derive-roundtrip
build/derive-roundtrip '{"trace":true,"name":"pool,west","workers":8}'
build/derive-roundtrip "$(build/derive-config --name 'pool,west' --workers=8 --trace)"
```

[The checker](roundtrip.blade) accepts one JSON argument of up to 65,536 bytes.
With no arguments it uses a built-in sample. It [decodes](decode.derive) all
three fields in any order, applies the same validation, encodes the record and
decodes it again. Separate buffers keep both names alive for `eq-Config`.
It writes the CSV row without a header only after `Csv` and `Io` recover all
three values. Both commands above write `"pool,west",8,true` followed by CRLF.

Both executables exit with 0 on success, 2 for invalid input and 3 for an
encoding, consistency or write failure. For example, `--workers=0` and a JSON
object with duplicate keys fail with 2.

## Check the proof boundary

The CLI passes strict audit. The checker adds `Json`, `Utf8`, `Io` and `Csv`
through `--std`. Use `audit --status` to see the unproved clauses in those
libraries. The example modules have no unproved clauses or bounds. The proofs
cover the stated contracts, not the round trip itself. The checker tests the
round trip on each input.

The `.derive` files contain top-level macro calls. The native compiler expands
these files before parsing. The raw formatter does not. See the
[macro guide](../../doc/macros.md) for the generated interfaces and limits.
