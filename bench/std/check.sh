#!/bin/sh
# Verify both code generation tiers and compare every checksum, without timings.
set -eu
case $0 in */*) here=${0%/*} ;; *) here=. ;; esac
. "$here/../../test/blade/check_common.sh"
check_root
usage='Usage: bench/std/check.sh [BUILD]'
if [ "$#" -gt 1 ]; then echo "$usage" >&2; exit 2; fi
bin=${1:-build}
case $bin in
    -h|--help) echo "$usage"; exit 0 ;;
    -*) echo "$usage" >&2; exit 2 ;;
esac
if [ ! -x "$bin/blade1" ] || [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
check_workspace
for src in bench/std/*.blade; do
    name=${src##*/}
    "$bin/blade1" --internal-dev --nonfunc --invariants --std "$src" -o "$d/dev"
    "$bin/blade_rel" build --nonfunc --invariants --std "$src" -o "$d/release"
    for tier in dev release; do
        "$bin/blade1" verify "$d/$tier"
        "$bin/blade_rel" verify "$d/$tier"
        echo "[${name%.blade}]" >>"$d/$tier.out"
        "$d/$tier" --check >>"$d/$tier.out"
    done
done
cmp bench/std/checksums "$d/dev.out"
cmp bench/std/checksums "$d/release.out"
echo 'Standard library benchmarks passed (Dev and Release).'
