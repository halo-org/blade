#!/bin/sh
# Run after ./bootstrap.sh build. Only the profiler runs, never the input ELF.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
check_workspace build/profile-test.XXXXXXXX
cc=build/blade_rel
src=bench/elf_profile.blade
"$cc" fmt "$src" >"$d/canonical"
cmp "$src" "$d/canonical"
"$cc" build --nonfunc "$src" -o "$d/profile"
"$cc" verify "$d/profile"

# Equal bodies with distinct stack declarations exercise the tie break.
# Both Release spellings must produce the same frame prefix and functions.
cat >"$d/input" <<'BLADE'
(module Sample (export main) (import)
  (fn a (params) u64 (bounds (stack 64) (steps 8)) (body (return 3)))
  (fn b (params) u64 (bounds (stack 80) (steps 8)) (body (return 3)))
  (fn main (params) u64 (bounds (stack 512) (steps 128))
    (body (var x u64 0) (for i 0 1 (body (set! x (+ (a) (b))))) (return x))))
BLADE
for mode in build --mode=release; do
    first=198
    rm -f "$d/elf"
    "$cc" "$mode" --nonfunc "$d/input" -o "$d/elf"
    "$cc" verify "$d/elf"
    if [ "$mode" = build ]; then cp "$d/elf" "$d/built"; else cmp "$d/built" "$d/elf"; fi
    "$d/profile" "$d/elf" >"$d/report"
    size=$(wc -c <"$d/elf")
    case $size in ''|0*|*[!0-9]*) exit 1 ;; esac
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
    expect_output 5 wc -l <"$d/report"
done

# The full table must account for every function byte, in descending order.
"$d/profile" "$cc" >"$d/top"
expect_output 22 wc -l <"$d/top"
./bench/profile_size.sh "$cc" --all >"$d/all"
{
    IFS= read -r header
    read -r columns
    test "$columns" = 'rank id start size declared_stack'
    total=$(wc -c <"$cc")
    case $total in ''|0*|*[!0-9]*) exit 1 ;; esac
    n=0 sum=0 peak=0 prev=$total
    while read -r rank id start width stack; do
        for field in "$rank" "$id" "$start" "$width" "$stack"; do
            case $field in ''|0?*|*[!0-9]*) exit 1 ;; esac
        done
        n=$((n+1))
        test "$rank" -eq "$n"
        test "$width" -gt 0
        test "$width" -le "$prev"
        if [ "$stack" -gt "$peak" ]; then peak=$stack; fi
        if [ "$width" -eq "$prev" ]; then test "$id" -gt "$previous_id"; fi
        prev=$width previous_id=$id sum=$((sum+width))
    done
    test "$n" -ge 20
    trailer=$((16*n+16))
    sizes="total_bytes=$total code_bytes=$((total-120-trailer)) trailer_bytes=$trailer"
    test "$header" = "$sizes fn_count=$n function_bytes=$sum max_declared_stack=$peak"
} <"$d/all"
expect_output "$((n+2))" wc -l <"$d/all"
# The default view must be the header and the first twenty ranked rows.
i=0
while [ "$i" -lt 22 ]; do
    IFS= read -r line
    printf '%s\n' "$line"
    i=$((i+1))
done <"$d/all" >"$d/prefix"
cmp "$d/prefix" "$d/top"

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
expect_output "$((size-1))" wc -c <"$d/bad"
reject "$d/bad"
cat "$d/elf" "$d/elf" >"$d/bad"
expect_output "$((size*2))" wc -c <"$d/bad"
reject "$d/bad"
# Damage the ELF class, thunk link, first offset, policy, count and magic.
printf '\377' >"$d/byte"
for offset in 4 128 "$table" $((table+4)) $((size-16)) $((size-1)); do
    rm -f "$d/bad"
    cp "$d/elf" "$d/bad"
    cmp "$d/elf" "$d/bad"
    dd if="$d/byte" of="$d/bad" bs=1 seek="$offset" conv=notrunc 2>/dev/null
    reject "$d/bad"
done
printf 'profile_rows=%s profile_controls=%s\n' "$n" "$controls"
