#!/bin/sh
# Keep signal cleanup and parallel waits in the parent shell.
set -efu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}" ;; esac
. ./test/blade/check_common.sh
mode=${1:-}
case $#:$mode in
    0:|1:--full|1:--cli|1:--mutations|1:--dst|1:--parity-cold|1:--isa-bench|1:--proof-cache-bench|*:--witness) ;;
    *) echo "usage: ./test.sh [--full|--cli|--proof-cache-bench|--dst|--isa-bench|--parity-cold|--mutations|--witness [bytering|btree INDEX [--replay HEX]]]" >&2; exit 1 ;;
esac

# Prefix the fractional centiseconds so 08 and 09 are not octal.
now_ms() {
    IFS=' .' read -r sec frac rest </proc/uptime
    now=$((sec * 1000 + (1$frac - 100) * 10))
}
now_ms; start=$now
./bootstrap.sh build
now_ms; boot=$now
printf 'ok  %-24s %6d\n' 'dev/release fixed points' 2
check_workspace build/suite.XXXXXXXX
build_entry build "$d/entry"
groups=$("$d/entry" plan "$d" "$mode")
if [ "$mode" = --witness ]; then
    shift
    "$d/witness" "$d/witnesses" "$@"
    exit 0
fi
node=$(command -v node || :)
jobs=
for group in $groups; do
    "$d/entry" group "$d" "$group" "$mode" "$node" >"$d/$group.out" 2>"$d/$group.err" &
    jobs="$jobs $!:$group"
done
# Replay both streams in plan order through the first failed group.
status=0 failed=
for job in $jobs; do
    wait "${job%:*}" || { status=$?; failed=${job#*:}; break; }
done
"$d/entry" report "$d" "$mode" "$failed"
[ "$status" -eq 0 ] || exit "$status"
if [ "$mode" = --full ]; then
    set +f
    for suite in test/blade/check_*.sh test/blade/*/check_*.sh; do
        if [ -x "$suite" ]; then echo "FAIL omitted suite: $suite" >&2; exit 1; fi
    done
fi
read -r total <"$d/total"
now_ms
printf 'PASS assertions=%d bootstrap_ms=%d suite_ms=%d\n' "$total" "$((boot-start))" "$((now-boot))"
