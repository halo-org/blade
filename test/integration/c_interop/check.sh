#!/bin/sh
# Run from the repository root after bootstrapping: test/integration/c_interop/check.sh [BLADE]
set -eu
export LC_ALL=C
cc=${1:-build/blade}
src=test/integration/c_interop
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

"$cc" build --nonfunc compiler/syntax/lex.blade compiler/syntax/parse.blade \
    compiler/analysis/check.blade compiler/optimization/mir.blade \
    compiler/optimization/opt.blade compiler/targets/x64.blade \
    compiler/targets/elf64.blade compiler/verification/tval.blade \
    "$src/adapter.blade" -o "$out/adapter"
"$out/adapter"

for name in words stats; do
    "$cc" build --emit=obj --emit-header="$out/$name.h" --nonfunc \
        "$src/$name.blade" -o "$out/$name.o"
    "$cc" build --emit=obj "$src/$name.blade" -o "$out/plain.o"
    cmp "$out/plain.o" "$out/$name.o"
done
"$cc" audit "$src/stats.blade" >"$out/audit"
grep -Fq '(axiom c_stats (extern noescape no-reentry) (c-stack 8192) (c-steps 65536))' "$out/audit"
grep -Fq 'trust StatsApi StatsApi.c_stats StatsApi.c_transform StatsApi.c_signed StatsApi.visitor' "$out/audit"
readelf -rW "$out/stats.o" >"$out/relocations"
readelf -sW "$out/stats.o" >"$out/symbols"
test "$(grep -c R_X86_64_PLT32 "$out/relocations")" -eq 3
for name in c_stats c_transform c_signed; do
    grep -Eq "R_X86_64_PLT32 .* $name - 4$" "$out/relocations"
    grep -Eq "FUNC .*GLOBAL .*UND $name$" "$out/symbols"
done

for mode in '-fPIE -pie' '-fno-pie -no-pie'; do
    flags="-O2 -std=c99 -Wall -Wextra -Werror -pedantic-errors -Wl,-z,text $mode"
    gcc $flags -I"$out" "$src/host.c" "$out/words.o" -o "$out/host"
    gcc $flags -I"$out" -pthread "$src/threads.c" "$src/stats.c" "$out/stats.o" -o "$out/threads"
    "$out/host"
    "$out/threads"
done

reject() {
    reason=$1
    shift
    if "$cc" build "$@" -o "$out/bad.o" 2>"$out/log"; then
        echo "accepted invalid input: $*" >&2
        exit 1
    fi
    grep -Fq "$reason" "$out/log" || { cat "$out/log" >&2; exit 1; }
    test ! -e "$out/bad.o"
}

bad() {
    sed "$1" "$src/stats.blade" >"$out/bad.blade"
    reject "$2" --emit=obj "$out/bad.blade"
}

echo '(module App (export main) (import) (fn main () u64 (bounds (stack 16) (steps 8)) 0))' >"$out/entry.blade"
reject 'unknown option' --emit-header="$out/bad.h" "$out/entry.blade"
reject 'unknown option' --emit=obj --emit-header= "$src/stats.blade"
reject 'header path must differ' --emit=obj --emit-header="$out/bad.o" "$src/stats.blade"
reject 'requires --emit=obj' "$out/entry.blade" "$src/stats.blade"
invalid='invalid System V external declaration'
bad 's/(trust StatsApi.c_stats)//' "$invalid"
bad 's/(trust StatsApi.visitor)//' "$invalid"
bad 's/trust StatsApi.visitor/trust Other.visitor/' "$invalid"
bad 's/(extern noescape no-reentry)/(extern retaining no-reentry)/' "$invalid"
bad 's/(callback noescape no-reentry)/(callback noescape recursive)/' "$invalid"
bad 's/(c-steps 65536)/(c-steps 99999)/' "$invalid"
bad 's/(c-stack 8192)/(c-stack 16384)/' 'object exceeds declared stack bound'
bad 's/(trust StatsApi.c_transform) (read src)/(trust StatsApi.c_transform) (read src) (write dst)/' "$invalid"
bad 's/(hook u64)/(hook u32)/' "$invalid"
bad 's/(e bool) (f u64))/(e bool) (f u64) (g u64))/' "$invalid"
bad 's/(c-steps 128)/(c-steps 0)/' "$invalid"
bad 's/(extern c_stats mix)/(extern c_stats visit)/' 'invalid System V adapter or callback'
bad 's/(extern c_stats mix)/(extern c_stats summarize)/' 'invalid System V adapter or callback'
bad 's/(visit hook src seed)/(visit 0 src seed)/' 'invalid C callback'
bad 's/(visit hook src seed)/(visit hook src hook)/' 'escaping C callback'
bad 's/(rewrite src dst salt bias)/(rewrite dst dst salt bias)/' 'overlapping call loans'
bad 's/(steps 67000)/(steps 65000)/' 'steps budget'

cat >"$out/forged.blade" <<'BLADE'
(module Forged
  (export forge)
  (import StatsApi)
  (fn forge () u64
    (bounds (stack 16384) (steps 8000))
    (call_hook 0 "" 1)))
BLADE
reject 'C callback entry must be called only from C' --emit=obj "$src/stats.blade" "$out/forged.blade"

cat >"$out/escape.blade" <<'BLADE'
(module Escape
  (export length)
  (import)
  (axiom c_retain (extern noescape no-reentry) (c-stack 1024) (c-steps 500))
  (fn escape ((src (slice u8))) (slice u8)
    (uses (read src) (trust Escape.c_retain))
    (bounds (stack 2048) (steps 1024))
    (extern c_retain))
  (fn length ((src (slice u8))) u64
    (uses (read src)) (bounds (stack 64) (steps 64)) (len src)))
BLADE
reject "$invalid" --emit=obj "$out/escape.blade"
test ! -e "$out/bad.h"
echo 'System V objects, callbacks, headers and negative controls passed'
