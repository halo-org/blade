#!/bin/bash
set -eu
export LC_ALL=C
if [[ $0 == */* ]]; then cd -- "${0%/*}"; fi
D=${1:-build/bootstrap}
if [[ $# -gt 1 || -z $D ]]; then
    printf 'usage: %s [output-directory]\n' "$0" >&2
    exit 1
fi

mkdir -p "$D"
hex=
while IFS= read -r line || [[ -n $line ]]; do
    line=${line%%#*}
    hex+=${line//[[:space:]]/}
done <seed/hex0.hex
[[ $hex =~ ^([0-9a-fA-F]{2})+$ ]]
for ((i=0;i<${#hex};i+=2)); do printf '%b' "\\x${hex:i:2}"; done > "$D/hex0"
chmod +x "$D/hex0"
"$D/hex0" < seed/asm0.hex > "$D/asm0"
chmod +x "$D/asm0"
"$D/asm0" < lisp/lisp0.asm > "$D/lisp0"
chmod +x "$D/lisp0"

"$D/lisp0" boot/boot.lisp src/*.blade -o "$D/blade0"
chmod +x "$D/blade0"

# Build the first image of each tier in parallel. Wait on failure too,
# so no background compiler can keep writing after the driver exits.
trap 'wait' EXIT
"$D/blade0" --mode=release src/*.blade -o "$D/blade_rel0" &
release=$!
"$D/blade0" --mode=dev src/*.blade -o "$D/blade1"
wait "$release"

# Verify both first images while rebuilding them. The extra Release
# build from blade1 must also match the verified Release image.
"$D/blade_rel0" --mode=release src/*.blade -o "$D/blade_rel2" &
release=$!
"$D/blade1" --mode=dev src/*.blade -o "$D/blade2" &
dev=$!
"$D/blade1" --mode=release src/*.blade -o "$D/blade_rel" &
from_dev=$!
"$D/blade1" verify "$D/blade1"
"$D/blade_rel0" verify "$D/blade_rel0"
wait "$dev"
wait "$release"
wait "$from_dev"
cmp "$D/blade1" "$D/blade2"
cmp "$D/blade_rel" "$D/blade_rel0"
cmp "$D/blade_rel" "$D/blade_rel2"
