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

# The audit also lists imports and generic instances. Match the top-level
# functions in the formatted source rather than counting those extra entries.
check_bounds() (
    read -r marker module rest <"$1"
    fn= stack=' ' heap=' ' steps=' '
    while read -r kind status arg value rest; do
        case $status in
            fn) fn=$arg ;;
            '[proved]')
                case "$kind $arg $value" in
                    'bounds (stack '*) stack="$stack$fn " ;;
                    'bounds (heap 0)') heap="$heap$fn " ;;
                    'bounds (steps '*) steps="$steps$fn " ;;
                esac ;;
        esac
    done <"$2"
    count=0
    while IFS= read -r line; do
        case $line in '  (fn '*) ;; *) continue ;; esac
        decl=${line#'  (fn '}
        fn=$module.${decl%% *}
        for proved in "$stack" "$heap" "$steps"; do
            case $proved in *" $fn "*) continue ;; esac
            echo "$fn needs proved stack, zero heap and step bounds" >&2
            exit 1
        done
        count=$((count + 1))
    done <"$1"
    [ "$count" -gt 0 ] || { echo "No functions found in $1" >&2; exit 1; }
)

check_workspace
for src in bench/std/*.blade; do
    name=${src##*/}
    "$bin/blade_rel" fmt "$src" >"$d/formatted"
    cmp "$src" "$d/formatted"
    "$bin/blade1" --internal-dev --nonfunc --invariants --std "$src" -o "$d/dev"
    "$bin/blade_rel" build --nonfunc --invariants --std "$src" -o "$d/release"
    "$bin/blade1" audit --status --nonfunc --std "$src" >"$d/dev.audit"
    "$bin/blade_rel" audit --status --nonfunc --std "$src" >"$d/release.audit"
    if ! cmp "$d/dev.audit" "$d/release.audit"; then
        echo "Dev and Release audits differ for $name" >&2
        exit 1
    fi
    check_bounds "$src" "$d/dev.audit"
    for tier in dev release; do
        "$bin/blade1" verify "$d/$tier"
        "$bin/blade_rel" verify "$d/$tier"
        echo "[${name%.blade}]" >>"$d/$tier.out"
        if ! "$d/$tier" --check >"$d/$tier.rows"; then
            echo "$name failed in $tier mode" >&2
            exit 1
        fi
        cat "$d/$tier.rows" >>"$d/$tier.out"
    done
    if ! cmp "$d/dev.rows" "$d/release.rows"; then
        echo "Dev and Release checksums differ for $name" >&2
        exit 1
    fi
done
cmp bench/std/checksums "$d/dev.out"
cmp bench/std/checksums "$d/release.out"
echo 'Standard library benchmarks passed (Dev and Release).'
