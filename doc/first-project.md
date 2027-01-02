# First project: save one line

Build and test a two-module program that finds the first line of a
message. Prove its length bound without using file handles. Then inspect
two ways to store the line in an in-memory file.

Follow the [quick start](../README.md#quick-start) first. Save each module
in a separate file at the repository root. Blade has no source comments.
Use descriptive names and keep design notes alongside the files. Avoid
syntax names such as `heap`, `stack` and `field` at the head of a list,
even for record fields. For example, use `(frames u64)`, not `(stack u64)`.

## Print a greeting

Save this as `hello.blade`. The `App` module exports a function named
`app`, not `run` or `main`. It asks for a console. `--std=LinuxHost`
supplies `main` and connects the console to standard input and output.

```blade
(module App
  (export app)
  (import Host)

  (contract app (params) (returns u64)
    (uses Console)
    (ensures (<= result 1)))

  (fn app ()
    (let sent (Console.write-out "Hello, world!\n"))
    (return (u64 (!= sent 14)))))
```

```sh
blade check --std=LinuxHost hello.blade
blade build --std=LinuxHost hello.blade -o build/hello && build/hello
```

`check` is silent on success. The program prints `Hello, world!` and a
newline. It returns 0 if the write sent all 14 bytes and 1 otherwise.

To call Linux directly, save this version as `direct.blade`. It provides
its own `main`, so omit `--std=LinuxHost`. File descriptor 1 is standard
output.

```blade
(module Greeting
  (export main)
  (import)

  (contract main (params) (returns u64)
    (uses linux)
    (ensures (<= result 1)))

  (fn main ()
    (let sent (write 1 "Hello, world!\n"))
    (return (u64 (!= sent 14)))))
```

```sh
blade test direct.blade
blade inspect --cost direct.blade
```

Neither version needs explicit resource bounds. To set limits, insert
`(bounds (stack 64) (heap 0) (steps 32))` after `uses` and before
`ensures` in either contract. Run `check` again to verify the limits.

## Read a command-line argument

Save this version of `App` as `code.blade`. It expects one two-byte
code and writes it to standard output. Add `Args` to `uses` alongside
`Console`. Both effects come from `Host`.

```blade
(module App
  (export app)
  (import Host)

  (contract app (params) (returns u64) (uses Console Args) (ensures (<= result 1)))

  (fn app ()
    (when (!= (Args.count) 1) (return 1))
    (mut code (type (array u8 2)))
    (when (!= (Args.copy 0 code) 2) (return 1))
    (let sent (Console.write-out code))
    (if (== sent 2) 0 1)))
```

```sh
blade check --std=LinuxHost code.blade
blade build --std=LinuxHost code.blade -o build/code && build/code en
```

The program prints `en` without a newline. `Args.count` excludes the
program name, so `(Args.copy 0 code)` reads the first user argument.
It returns the byte count, or `-1` without copying if the index is
missing, the buffer is too small or the argument exceeds 4096 bytes.
`build/code eng` exits with status 1 and prints nothing.

## Prove the scanner

Save as `prefix.blade`. The result counts bytes before the first newline,
or all the bytes if there is none. The contract promises only that the
result fits the input.

```blade
(module Lines
  (pure)
  (export width)
  (import)

  (contract width (params (s (slice u8))) (returns u64)
    (uses (read s))
    (ensures (<= result (len s))))

  (fn width (s)
    (for i 0 (len s)
      (when (== (at s i) '\n') (return i)))

    (len s)))
```

```sh
blade check --format=sexp prefix.blade
blade inspect --status prefix.blade
blade inspect --why-unproved Lines.width prefix.blade
```

`check` reports six checked obligations, including the index checks in
the loop. `inspect --status` reports just one proved clause, the written
postcondition. `--why-unproved` lists no gaps for `Lines.width`. The two
inspections run the contract prover on the supplied source. They do not
read a previous proof result or replace `check`. See [checking proofs](proofs.md)
for how to investigate a failed goal.

A scanner that always returned zero would meet this contract. Check
actual widths in a separate file named `prefix-tests.blade`:

```blade
(module LineTests
  (export main)
  (import Lines)

  (contract main (params) (returns u64) (uses) (ensures (<= result 1)))

  (fn main ()
    (let n (width "a\nb"))
    (if (== n 1) 0 1))

  (test "line endings"
    (assert (== (width "a\nb") 1))
    (assert (== (width "abc") 3))
    (assert (== (width "") 0))))
```

```sh
blade test prefix.blade prefix-tests.blade
blade build prefix.blade prefix-tests.blade -o build/prefix &&
  blade verify build/prefix && build/prefix
```

All commands are silent on success. `test` runs the three assertions
instead of `main`. The executable starts at `main`, which returns zero if
the first line has width one. The shell runs the image only if both the
build and the independent verification succeed.

The remaining examples reuse `prefix.blade` without `prefix-tests.blade`.
They add standard library dependencies. You can inspect the storage costs
even if a proof in one of those dependencies stops the build.

## Save the line in memory

Save as `notes.blade`. `record-line` asks for a `Note.save` operation. The
handler in `run` supplies it. Repeat the operation's parameter **names** as
well as its types. `(state fs)` gives the handler access to the writable
file system. The call to `store` borrows it for one operation.

```blade
(module Notes
  (export session)
  (import Lines Fs)

  (effect Note
    (contract save (params (text (slice u8))) (returns bool) (uses (read text))))

  (contract record-line (params (s (slice u8))) (returns bool) (uses Note (read s)))

  (fn record-line (s) (Note.save (window s 0 (width s))))

  (contract store (params (fs (mut-ref MemFs)) (text (slice u8))) (returns bool)
    (uses (write fs) (read text)))

  (fn store (fs text)
    (let fd (mem-fs-open fs "note" FsMode.CreateNew))
    (when (== fd FsError) (return false))
    (let n (mem-fs-write fs fd text))
    (and (mem-fs-close fs fd) (== n (len text))))

  (contract run (params (fs (mut-ref MemFs))) (returns bool) (uses (write fs)))

  (fn run (fs)
    (handle (record-line "hello\nworld")
      (with Note (state fs)
        (op save ((text (slice u8))) bool
          (return (store fs text))))))

  (contract session (params (files (mut-slice MemFs))) (returns bool)
    (uses (write files))
    (ensures (implies result (== (len files) 1))))

  (fn session (files)
    (when (!= (len files) 1) (return false))
    (let fs (mut-ref (at files 0)))
    (when (not (run fs)) (return false))
    (== (mem-fs-stat-size fs "note") 5)))
```

## Run with a console

Save as `app.blade`. `mem-fs-storage` initializes one `MemFs` in exactly
`MemFsWords` words of caller storage. With any other length it returns an
empty slice. `session` checks that length before borrowing the first slot.

```blade
(module App
  (export app)
  (import Notes Fs Host)

  (contract app (params) (returns u64) (uses Console) (ensures (<= result 1)))

  (fn app ()
    (mut words (type (array u64 MemFsWords)))
    (when (not (session (mem-fs-storage words))) (return 1))
    (if (== (Console.write-out "saved\n") 6) 0 1)))
```

```sh
blade inspect --cost --std=LinuxHost prefix.blade notes.blade app.blade
blade test --std=LinuxHost prefix.blade notes.blade app.blade
blade build --std=LinuxHost prefix.blade notes.blade app.blade -o build/notes &&
  blade verify build/notes && build/notes
```

[LinuxHost](../std/entry/host_linux.blade) supplies `main` and handles
`Console` and `Args`, not file operations. See [host I/O](host-and-storage.md)
for file adapters. Put `--std` or `--std=LinuxHost` before the sources
and `-o OUTPUT` last for `build`.

The cost report shows the stack needed by the in-memory file system.
`test` and `build` also require proofs in the imported modules. An `E006`
in `Fs` stops verification before the program runs. On success the
program prints `saved` after checking the file size. No file named
`note` appears on disk.

## Move the file system off the stack

Use `mapped.blade` **instead of** `app.blade`. This host supplies its own
`main` because the console host allows zero heap bytes. It requests one
64 KiB mapping, views it as words and lends only the required prefix to
`MemFs`. The [workspace guide](types-and-resources.md) covers planning
multiple regions.

```blade
(module Mapped
  (export main)
  (import Notes Fs Workspaces)

  (contract run-mapped (params) (returns bool) (uses linux (trust Workspaces.mmap)))

  (fn run-mapped ()
    (mut space (type Workspace (workspace-empty)))
    (when (!= (workspace-map 0 (mut-ref space) 65536) WorkspaceStatus.Ok)
      (return false))
    (let words (view-as u64 (workspace-bytes (mut-ref space))))
    (when (< (len words) MemFsWords) (return false))
    (session (mem-fs-storage (window words 0 MemFsWords))))

  (contract main (params) (returns u64)
    (uses linux (trust Workspaces.mmap))
    (bounds (heap 65536) (steps 1000000))
    (ensures (<= result 1)))

  (fn main () (if (run-mapped) 0 1)))
```

```sh
blade inspect --status --std prefix.blade notes.blade mapped.blade
blade inspect --why-unproved Workspaces.workspace-map --std prefix.blade notes.blade mapped.blade
blade test --std prefix.blade notes.blade mapped.blade
```

Look for `resource-check-required` on the mapping budget. It means the
local report does not establish the bound. `test` checks the budget and
requires all proof obligations before it runs the program. A successful
run is silent. The proof of `Lines.width` alone establishes nothing about
allocation or file storage.
