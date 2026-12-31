#!/bin/sh
set -eu
src=$(CDPATH= cd "$(dirname "$0")" && pwd)
blade=${1:-"$src/../../build/blade"}
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

for file in "$src"/*.blade; do
    "$blade" fmt "$file" >"$out/canonical"
    cmp "$file" "$out/canonical"
done

# Resource audits need an executable entry point.
"$blade" audit --strict --nonfunc "$src/lib.blade" "$src/test.blade" >"$out/pure"
grep ' unproved_clauses=0 .* unproved_bounds=0$' "$out/pure"
"$blade" build --nonfunc "$src/lib.blade" "$src/test.blade" -o "$out/test"
"$blade" verify "$out/test"
"$out/test"

# Only object builds resolve extern adapters and check their resource bounds.
"$blade" audit "$src/app.blade"
"$blade" audit --status "$src/app.blade" >"$out/imports"
grep ' unproved_clauses=0 ' "$out/imports"
"$blade" build --emit=obj --emit-header="$out/lib.h" --nonfunc \
    "$src/lib.blade" -o "$out/lib.o"
ar rcs "$out/libgray.a" "$out/lib.o"
"$blade" build --emit=obj --emit-header="$out/app.h" --nonfunc \
    "$src/lib.blade" "$src/app.blade" -o "$out/app.o"

cat >"$out/expected" <<'TEXT'
host: 65536 samples at four gains passed
bridge: widths 1 through 4096 passed
TEXT
for mode in '-fPIE -pie' '-fno-pie -no-pie'; do
    flags="-std=c99 -O2 -pthread -Wall -Wextra -Werror -pedantic-errors -Wl,-z,text $mode"
    gcc $flags -I"$out" "$src/host.c" "$out/libgray.a" -o "$out/host"
    gcc $flags -I"$out" "$src/bridge.c" "$out/app.o" -o "$out/bridge"
    "$out/host" >"$out/result"
    "$out/bridge" >>"$out/result"
    cmp "$out/expected" "$out/result"
    cat "$out/result"
done
