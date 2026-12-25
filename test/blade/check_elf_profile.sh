#!/bin/sh
# Run after ./bootstrap.sh build. Only the profiler runs, never the input ELF.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
d=$(mktemp -d build/profile-test.XXXXXXXX)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
cc=build/blade_rel
src=bench/elf_profile.blade
"$cc" fmt "$src" >"$d/canonical"
cmp "$src" "$d/canonical"
"$cc" build --nonfunc "$src" -o "$d/profile"
"$cc" verify "$d/profile"

# Equal bodies with distinct stack declarations exercise the tie break.
# The loop requests the compact 168-byte prefix in raw Release only.
cat >"$d/input" <<'BLADE'
(module Sample (export main) (import)
  (fn a (params) u64 (bounds (stack 64) (steps 8)) (body (return 3)))
  (fn b (params) u64 (bounds (stack 80) (steps 8)) (body (return 3)))
  (fn main (params) u64 (bounds (stack 512) (steps 128))
    (body (var x u64 0) (for i 0 1 (body (set! x (+ (a) (b))))) (return x))))
BLADE
for mode in build --mode=release; do
    first=198
    if [ "$mode" = --mode=release ]; then first=168; fi
    "$cc" "$mode" --nonfunc "$d/input" -o "$d/elf"
    "$d/profile" "$d/elf" >"$d/report"
    size=$(wc -c <"$d/elf")
    table=$((size-64))
    stub=$((table-28))
    {
        read -r total code rest
        test "$total $code" = "total_bytes=$size code_bytes=$((table-120))"
        test "$rest" = "trailer_bytes=64 fn_count=3 function_bytes=$((stub-first)) max_declared_stack=512"
        read -r columns
        test "$columns" = 'rank id start size declared_stack'
        read -r rank id main length stack
        test "$rank $id $stack" = '1 3 512'
        test "$((main+length))" -eq "$stub"
        read -r rank id start width stack
        test "$rank $id $start $stack" = "2 1 $first 64"
        test "$width" -gt 0
        test "$width" -lt "$length"
        read -r last
        test "$last" = "3 2 $((first+width)) $width 80"
        test "$((first+2*width))" -eq "$main"
    } <"$d/report"
    test "$(wc -l <"$d/report")" -eq 5
done

# The full table must account for every function byte, in descending order.
"$d/profile" "$cc" >"$d/top"
test "$(wc -l <"$d/top")" -eq 22
./bench/profile_size.sh "$cc" --all >"$d/all"
{
    read -r total code trailer count bytes peak
    read -r columns
    n=0 sum=0 prev=$(wc -c <"$cc")
    while read -r rank id start width stack; do
        n=$((n+1))
        test "$rank" -eq "$n"
        test "$width" -le "$prev"
        if [ "$width" -eq "$prev" ]; then test "$id" -gt "$previous_id"; fi
        prev=$width previous_id=$id sum=$((sum+width))
    done
    test "$count $bytes" = "fn_count=$n function_bytes=$sum"
} <"$d/all"

controls=0
reject() {
    status=0
    "$d/profile" "$1" >"$d/out" || status=$?
    test "$status" -eq 3
    test ! -s "$d/out"
    controls=$((controls+1))
}
reject "$src"
dd if="$d/elf" of="$d/bad" bs=1 count=$((size-1)) 2>/dev/null
reject "$d/bad"
cat "$d/elf" "$d/elf" >"$d/bad"
reject "$d/bad"
# Damage the ELF class, thunk link, first offset, policy, count and magic.
for offset in 4 128 "$table" $((table+4)) $((size-16)) $((size-1)); do
    cp "$d/elf" "$d/bad"
    printf '\377' | dd of="$d/bad" bs=1 seek="$offset" conv=notrunc 2>/dev/null
    reject "$d/bad"
done
printf 'profile_rows=%s profile_controls=%s\n' "$n" "$controls"
