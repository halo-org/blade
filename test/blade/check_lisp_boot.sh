#!/bin/sh
# No host compiler or binary conversion tools. Optionally verify and use an
# existing build/lisp0 by passing its path (relative to the repository root).
set -efu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
mkdir -p build
check_workspace build/lisp-boot.XXXXXXXX

# Keep only octal escapes in shell strings, never NULs or raw ELF data.
bytes() {
    octets=$(printf '\\0%03o' "$@") || exit $?
    printf '%b' "$octets"
}
hex() {
    set --
    while IFS= read -r line || [ -n "$line" ]; do
        for word in ${line%%#*}; do
            case $word in *[!0-9a-fA-F]*) exit 1;; esac
            while [ -n "$word" ]; do
                [ "${#word}" -ge 2 ] || exit 1
                rest=${word#??}
                set -- "$@" "0x${word%"$rest"}"
                word=$rest
            done
        done
    done
    bytes "$@"
}
hex <seed/hex0.hex >"$d/hex0"
chmod +x "$d/hex0"
"$d/hex0" <seed/hex0.hex >"$d/copy"
cmp "$d/hex0" "$d/copy"
"$d/hex0" <seed/asm0.hex >"$d/asm0"
chmod +x "$d/asm0"
"$d/asm0" <lisp/lisp0.asm >"$d/lisp0"
chmod +x "$d/lisp0"
vm=${1:-$d/lisp0}
if [ "$#" -gt 0 ]; then cmp "$d/lisp0" "$vm"; fi
suite=test/blade/lisp0_check.lisp
checks=$("$vm" "$suite")
[ "$checks" = 31 ]
"$vm" "$suite" elf "$vm"

empty=$d/empty
: >"$empty"
fixed() {
    rc=$1; shift
    expect_status "$rc" "$vm" boot/fixed.lisp "$@" >"$d/result" 2>"$d/log" || {
        cat "$d/log" >&2; exit 1
    }
    checks=$((checks+1))
}
a=$d/a b=$d/b
printf 'a\000b' >"$a"
printf 'a\000c' >"$b"
fixed 0 "$a" "$a" "$b" "$b" "$b"
read -r ok <"$d/result" && [ "$ok" = 1 ] || exit 1
fixed 1 "$a" "$b" "$b" "$b" "$b"
fixed 1 "$a" "$a" "$b" "$empty" "$b"
fixed 1 "$a" "$a" "$b" "$b" "$a"
fixed 1 "$a" "$a" "$b" "$b" "$d/missing"
fixed 1 /dev/zero /dev/zero "$b" "$b" "$b"

programs=0
runs=0
run() {
    expect=$1 ref=$2 status=0
    shift 2
    "$@" >"$d/actual" 2>"$d/stderr" || status=$?
    if [ "$status" != "$expect" ] || [ -s "$d/stderr" ]; then
        printf '%s: status %s, expected %s and empty stderr\n' "$*" "$status" "$expect" >&2
        exit 1
    fi
    cmp "$ref" "$d/actual"
    runs=$((runs+1))
}
compile() {
    name=$1
    shift
    set -- "test/boot/$name.blade" "$@"
    "$vm" boot/boot.lisp "$@" -o "$d/$name" >"$d/stdout" 2>&1
    cmp "$empty" "$d/stdout"
    "$vm" "$suite" elf "$d/$name"
    "$vm" "$suite" erase "$@" >"$d/erased.blade"
    "$vm" boot/boot.lisp "$d/$name.bare" "$d/erased.blade" >"$d/stdout" 2>&1
    cmp "$empty" "$d/stdout"
    cmp "$d/$name" "$d/$name.bare"
    programs=$((programs+1))
}
for p in hello echo fib features sha256 mini; do compile "$p"; done
compile quicksort test/boot/sort.blade
set -- src/arena.blade src/lex.blade src/parse.blade src/fmt.blade
compile front "$@"
for src do run 0 "$src" "$d/front" <"$src"; done
printf '(module' >"$d/input"
run 2 "$empty" "$d/front" <"$d/input"
run 1 "$empty" "$d/front" <"$empty"

printf 'Hello, Blade!\n' >"$d/want"
run 0 "$d/want" "$d/hello"
run 0 "$empty" "$d/echo"
printf 'argv\n\na b\nλ\n' >"$d/want"
run 0 "$d/want" "$d/echo" argv '' 'a b' λ
bytes 0x73 0xd9 0x04 0 >"$d/want" # 317811 as little-endian u32
run 0 "$d/want" "$d/fib"
run 40 "$empty" "$d/features"
run 41 "$empty" "$d/features" a
run 42 "$empty" "$d/features" a b
run 43 "$empty" "$d/features" a b c
run 0 "$empty" "$d/quicksort" <"$empty"
bytes 255 0 42 9 0 255 127 >"$d/input"
bytes 0 0 9 42 127 255 255 >"$d/want"
run 0 "$d/want" "$d/quicksort" <"$d/input"
set --
i=0
while [ "$i" -lt 256 ]; do set -- "$@" "$i"; i=$((i+1)); done
bytes "$@" >"$d/want"
run 0 "$d/want" "$d/quicksort" <"$d/want"
set --
while [ "$i" -gt 0 ]; do i=$((i-1)); set -- "$@" "$i"; done
bytes "$@" >"$d/input"
run 0 "$d/want" "$d/quicksort" <"$d/input"

sha() {
    printf %s "$1" >"$d/input"
    hex >"$d/want" <<EOF
$2
EOF
    run 0 "$d/want" "$d/sha256" <"$d/input"
}
sha '' e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
sha abc ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
sha aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa 9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318
printf a >>"$d/input"
run 1 "$empty" "$d/sha256" <"$d/input"

mini() {
    printf '%s\n' "$1" >"$d/input"
    run 0 "$empty" "$d/mini" "$d/input" "$d/child-$2"
    "$vm" "$suite" elf "$d/child-$2"
    run "$2" "$empty" "$d/child-$2"
}
mini 0 0
mini '1 + 41' 42
mini '128+255+128' 255
printf 12+x >"$d/input"
run 4 "$empty" "$d/mini" "$d/input" "$d/bad"
[ ! -e "$d/bad" ]
[ "$programs" = 8 ]
printf 'lisp_checks=%s programs=%s identical_erased=%s native_runs=%s\n' \
    "$checks" "$programs" "$programs" "$runs"
