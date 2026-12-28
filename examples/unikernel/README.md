# Build and inspect a Multiboot2 guest

Run from the repository root on Linux x86-64:

```sh
./bootstrap.sh build
examples/unikernel/check.sh
build/metal build/metal.elf
build/blade_rel audit --status --nonfunc examples/unikernel/image.blade \
  examples/unikernel/metal.blade
```

The host tool `build/metal` writes a 24,576-byte ELF image to standard
output when called without arguments. With one path it checks that file
instead. A successful check exits silently with status 0. Status 1 means
extra arguments, 2 means an I/O or allocation failure, 3 means the wrong
file length or a failed close, and 4 means an invalid image.

`check.sh` saves the image as `build/metal.elf` and the trust declarations
as `build/metal.audit`. It compares images from different compiler modes,
checks every stack and step budget one unit below its declared limit, and
rejects altered headers, instructions, descriptors and page tables.
**The check never boots the guest.** Do not run the ELF as a Linux program.

## What the checker accepts

[MetalImage](image.blade) constructs and checks one fixed layout, not
arbitrary Multiboot2 programs. The two load segments start at physical
addresses `0x100000` and `0x101000`. The first page contains the header,
entry code and GDT. The writable segment contains four paging structures
and an IDT, followed in memory by a guard page and four stack pages.
The page tables leave the guard unmapped. No mapped page is both writable
and executable.

Under the machine assumptions in [Metal](metal.blade), the 32-bit entry
at `0x100100` switches to long mode. The guest writes `OK` to VGA text
memory and attempts to send `Blade` followed by a newline through COM1.
It halts on completion or a serial timeout.

The audit proves the resource bounds of the host code. It reports the
symbolic image and page permissions contracts as unproved. The byte
checks exercise those properties for this layout. They do not establish
that a boot loader or physical machine satisfies the assumptions.
