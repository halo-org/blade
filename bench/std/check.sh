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

# The cost view also lists imports and generic instances. Match the top-level
# functions in the formatted source rather than counting those extra entries.
check_bounds() (
    read -r marker module rest <"$1"
    proved=' '
    while read -r kind fn costs; do
        [ "$kind" = '(cost' ] || continue
        case $costs in *'(stack (bound '[0-9]*'(peak '*) ;; *) continue ;; esac
        case $costs in *'(heap (bound 0) (charged 0) (inferred 0)'*) ;; *) continue ;; esac
        case $costs in *'(steps (bound '[0-9]*'(charged '*) ;; *) continue ;; esac
        proved="$proved$fn "
    done <"$2"
    count=0
    while IFS= read -r line; do
        case $line in '  (fn '*) ;; *) continue ;; esac
        decl=${line#'  (fn '}
        fn=$module.${decl%% *}
        case $proved in
            *" $fn "*) ;;
            *) echo "$fn needs proved stack, zero heap and step bounds" >&2; exit 1 ;;
        esac
        count=$((count + 1))
    done <"$1"
    [ "$count" -gt 0 ] || { echo "No functions found in $1" >&2; exit 1; }
)

check_workspace
for src in bench/std/*.blade; do
    name=${src##*/}
    "$bin/blade_rel" fmt "$src" >"$d/formatted"
    cmp "$src" "$d/formatted"
    "$bin/blade1" check --std "$src"
    "$bin/blade1" --internal-dev --std "$src" -o "$d/dev"
    "$bin/blade_rel" build --std "$src" -o "$d/release"
    "$bin/blade1" inspect --status --std "$src" >"$d/dev.status"
    "$bin/blade_rel" inspect --status --std "$src" >"$d/release.status"
    if ! cmp "$d/dev.status" "$d/release.status"; then
        echo "Dev and Release clause reports differ for $name" >&2
        exit 1
    fi
    "$bin/blade1" inspect --cost --std "$src" >"$d/dev.cost"
    "$bin/blade_rel" inspect --cost --std "$src" >"$d/release.cost"
    if ! cmp "$d/dev.cost" "$d/release.cost"; then
        echo "Dev and Release costs differ for $name" >&2
        exit 1
    fi
    check_bounds "$src" "$d/dev.cost"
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
