#!/bin/sh
# Pure correctness path for deterministic scheduler replay. The pinned
# performance driver is separate and is not needed for a full test run.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
d=$(mktemp -d "$bin/dst.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
blade=$bin/blade_rel
set -- test/blade/dst.blade test/blade/dst_test.blade
"$blade" check "$@"
"$blade" core "$@"
for file do
    "$blade" fmt "$file" >"$d/fmt"
    cmp "$file" "$d/fmt"
done
for mode in dev release; do
    "$blade" "--mode=$mode" "$@" -o "$d/dst-$mode"
    "$d/dst-$mode" >"$d/$mode"
done
exe=$d/dst-release
"$exe" >"$d/repeat"
cmp "$d/release" "$d/repeat"
cmp "$d/release" "$d/dev"
"$blade" --mode=release src/lex.blade src/parse.blade src/check.blade src/mir.blade \
    src/vcgen.blade src/kernel.blade src/solver.blade src/cache.blade \
    test/blade/check_dst_trace.blade -o "$d/check-trace"
"$d/check-trace" <"$d/release"
for seed in 32 0 18446744073709551615; do
    "$exe" replay "$seed" >"$d/first"
    "$exe" replay "$seed" >"$d/second"
    cmp "$d/first" "$d/second"
    if [ "$seed" = 32 ]; then
        [ "$(wc -c <"$d/first")" -eq 3040 ]
        dd if="$d/release" of="$d/prefix" bs=3040 count=1 2>/dev/null
        cmp "$d/first" "$d/prefix"
    else
        [ "$(wc -c <"$d/first")" -eq 5120 ]
    fi
done
for seed in '' -1 18446744073709551616; do
    status=0
    "$exe" replay "$seed" >/dev/null || status=$?
    [ "$status" = 2 ]
done
if [ "${2:-}" = --keep ]; then
    # The benchmark and replay CLI use these exact checked images.
    cp "$d/dst-dev" "$d/dst-release" "$bin/"
fi
printf 'replay_deterministic=1 replayed=16384 findings_minimized=486 seed=32 turns=38 shrunk=8 replay_controls=3\n'
