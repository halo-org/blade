#!/bin/sh
set -eu
canon=$1
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cat >"$d/ordered" <<'S1'
(module Console
  (export main read)
  (import Log Sys)
  (axiom Log.write (sig u8 unit))
  (axiom Sys.read (sig u8))
  (fn read (params) u8
    (uses)
    (bounds (stack 8) (heap 0) (steps 4))
    (body
      (return (Sys.read))))
  (fn main (params) unit
    (uses)
    (bounds (stack 8) (heap 0) (steps 8))
    (body
      (call Log.write (read))
      (return unit))))
S1
"$canon" --check <"$d/ordered"
"$canon" --fmt <"$d/ordered" | cmp - "$d/ordered"
for rule in 's/main read/read main/' 's/Log Sys/Sys Log/' 's/^  /    /'; do
    sed "$rule" "$d/ordered" >"$d/raw"
    "$canon" --verify <"$d/raw"
    status=0
    "$canon" --check <"$d/raw" 2>"$d/error" || status=$?
    test "$status" = 1
    grep -q 'canonical layout' "$d/error"
    "$canon" --fmt <"$d/raw" | cmp - "$d/ordered"
done
"$canon" --rules >"$d/catalog"
test "$(wc -l <"$d/catalog")" = 10
