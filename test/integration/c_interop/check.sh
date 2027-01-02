#!/bin/sh
# Run from the repository root after bootstrapping: test/integration/c_interop/check.sh [BLADE]
set -eu
export LC_ALL=C
cc=${1:-build/blade}
src=test/integration/c_interop
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

"$cc" build compiler/syntax/lex.blade compiler/syntax/parse.blade \
    compiler/analysis/check.blade compiler/optimization/mir.blade \
    compiler/optimization/opt.blade compiler/targets/x64.blade \
    compiler/targets/elf64.blade compiler/verification/tval.blade \
    "$src/adapter.blade" -o "$out/adapter"
"$out/adapter"

for name in words stats; do
    "$cc" build --emit=obj --emit-header="$out/$name.h" \
        "$src/$name.blade" -o "$out/$name.o"
    "$cc" build --emit=obj "$src/$name.blade" -o "$out/plain.o"
    cmp "$out/plain.o" "$out/$name.o"
done
"$cc" inspect --assumptions "$src/stats.blade" >"$out/assumptions"
grep -Fq '(axiom c_stats (extern noescape no-reentry) (c-stack 8192) (c-steps 65536))' "$out/assumptions"
grep -Fq 'trust StatsApi StatsApi.c_stats StatsApi.c_transform StatsApi.c_signed StatsApi.visitor' "$out/assumptions"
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

echo '(module App (export main) (import) (contract main (params) (returns u64) (uses) (bounds (stack 16) (steps 8))) (fn main () 0))' >"$out/entry.blade"
reject 'unknown option' --emit-header="$out/bad.h" "$out/entry.blade"
reject 'unknown option' --emit=obj --emit-header= "$src/stats.blade"
reject 'header path must differ' --emit=obj --emit-header="$out/bad.o" "$src/stats.blade"
reject 'requires --emit=obj' "$out/entry.blade" "$src/stats.blade"
invalid='invalid System V external declaration'
trust='extern adapter requires explicit trust in its local axiom'
bad 's/(trust StatsApi.c_stats)//' "$trust"
bad 's/(trust StatsApi.visitor)//' "$trust"
bad 's/trust StatsApi.visitor/trust Other.visitor/' "$trust"
bad 's/(extern noescape no-reentry)/(extern retaining no-reentry)/' "$invalid"
bad 's/(callback noescape no-reentry)/(callback noescape recursive)/' "$invalid"
bad 's/(c-steps 65536)/(c-steps 99999)/' "$invalid"
bad 's/(c-stack 8192)/(c-stack 16384)/' 'object exceeds declared stack bound'
bad 's/(trust StatsApi.c_transform) (read src)/(trust StatsApi.c_transform) (read src) (write dst)/' 'duplicate parameter in uses'
bad '/trust StatsApi.c_transform/s/ (write dst)//' 'missing parameter access in uses'
bad 's/(hook u64)/(hook u32)/' "$invalid"
bad '/contract signed-byte/s/(e bool) (f u64))/(e bool) (f u64) (g u64))/; s/(fn signed-byte (a b c d e f)/(fn signed-byte (a b c d e f g)/; s/(signed-byte a b c d e f)/(signed-byte a b c d e f 0)/' "$invalid"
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
  (contract forge (params) (returns u64) (uses (trust StatsApi.visitor))
    (bounds (stack 16384) (steps 8000)))
  (fn forge ()
    (call_hook 0 "" 1)))
BLADE
reject 'C callback entry must be called only from C' --emit=obj "$src/stats.blade" "$out/forged.blade"

cat >"$out/escape.blade" <<'BLADE'
(module Escape
  (export length)
  (import)
  (axiom c_retain (extern noescape no-reentry) (c-stack 1024) (c-steps 500))
  (contract escape (params (src (slice u8))) (returns (slice u8))
    (extern c_retain)
    (uses (read src) (trust Escape.c_retain))
    (bounds (stack 2048) (steps 1024)))
  (fn escape (src) (extern c_retain))
  (contract length (params (src (slice u8))) (returns u64)
    (uses (read src)) (bounds (stack 64) (steps 64)))
  (fn length (src) (len src)))
BLADE
reject "returned slice may outlive its backing storage" --emit=obj "$out/escape.blade"
test ! -e "$out/bad.h"
echo 'System V objects, callbacks, headers and negative controls passed'
