# First project and verification channels

Save the first line of a message to an in-memory file. Use a pure scanner
so you can prove the length bound without reasoning about file handles.
Then run the same handler with stack storage and with a mapped workspace.

Follow the [quick start](../README.md#quick-start) first. Save each module
in a separate file at the repository root. Blade has no source comments.
Use descriptive names and keep design notes alongside the files. Avoid
syntax names such as `heap`, `stack` and `field` at the head of a list,
even for record fields. For example, use `(frames u64)`, not `(stack u64)`.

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
blade check prefix.blade
blade prove prefix.blade
blade audit --status prefix.blade
blade audit --strict prefix.blade
```

Expect six checked obligations from `prove` but only one proved clause
from `audit --status`. These commands answer different questions.

| Command | What does success mean? |
| --- | --- |
| `check` | The source passed checks including purity, loans and applicable contract conditions. This can reject a condition with `E006` even without a full proof search. |
| `prove` | Blade discharged the generated proof obligations, including safety checks such as indexing. It checks dependencies too. It does not run the program. |
| `audit --status` | The public interface passed the audit rules. The report distinguishes established clauses from open ones. Open clauses do not make the report fail. |
| `audit --strict` | All imports are present and the audit has evidence for exported contracts and struct invariants. Open private clauses can remain. |
| `inspect --why-unproved Module.name` | The query ran. It explains missing audit evidence for one declaration without trying to prove it. |

Give every exported function explicit `uses` and a meaningful `ensures`.
Even `--status` can stop with `E004` for a missing postcondition. Neither
status nor strict audit reads a previous `prove` result or proof cache.
A successful proof does not guarantee a successful `check` or strict audit,
or vice versa. Use [the proof guide](proofs.md) to investigate a failed goal.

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
blade test --nonfunc --std=LinuxHost prefix.blade notes.blade app.blade
blade build --nonfunc --std=LinuxHost prefix.blade notes.blade app.blade -o build/notes
blade verify build/notes
build/notes
```

Both runs print `saved` after the file size check. No file named `note`
appears on disk. [LinuxHost](../std/entry/host_linux.blade) supplies `main`
and handles `Console`, not file operations. See [host I/O](host-and-storage.md)
for file adapters. Put `--nonfunc` before `--std` or `--std=LinuxHost`,
the sources next and `-o OUTPUT` last for `build`. See the
[command reference](../README.md#command-line-reference).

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
blade test --nonfunc --std prefix.blade notes.blade mapped.blade
blade audit --status --nonfunc --std prefix.blade notes.blade mapped.blade
blade inspect --why-unproved Workspaces.workspace-map --std prefix.blade notes.blade mapped.blade
```

The test is silent on success. `--nonfunc` checks resource bounds on the
complete native program. The audit still reports open clauses in
`Workspaces`. The query explains, for example, where the audit lacks
return evidence. Neither the successful run nor the scanner proof covers
those clauses.
