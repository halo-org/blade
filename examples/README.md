# Streaming command-line examples

From the repository root on Linux x86-64:

```sh
./bootstrap.sh build
build/blade_rel build --nonfunc examples/wc.blade -o build/wc
build/blade_rel build examples/sha256sum.blade src/std/sha256.blade -o build/sha256sum
printf 'one two\n' | build/wc
printf abc | build/sha256sum
```

[wc](wc.blade) prints `1 2 8` for this input. It counts newlines, words
and bytes. Words are runs of bytes other than ASCII whitespace (9–13 and
32). A word can span several 4 KiB reads.

[sha256sum](sha256sum.blade) fills one 64-byte block at a time and calls
[SHA-256 compression](../src/std/sha256.blade). It prints the digest as
64 lowercase hex digits followed by a newline.

Both programs use stack buffers, no heap and no libc. They return 1 on
read failure, a failed or short write, or if they have not reached EOF
within 2³² reads. This limit bounds the counters even with short reads.

`build` selects audited Release output. Run
`./test/blade/check_examples.sh build` to verify Dev and Release ELFs and
check their output against fixed test vectors. The test also runs raw
Release for output comparison only. The additional `--nonfunc` cost
check applies to `wc`. It cannot check the full SHA-256 module because
`digest-prefixed` uses input-dependent loop limits, even though this
example calls only `compress`.
