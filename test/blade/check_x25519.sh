#!/bin/sh
# RFC 7748 X25519. Add --million for the slow Section 5.2 Release test.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=build
if [ "${1:-}" = --built ]; then
    shift
    bin=${1:?missing bootstrap directory}
    shift
else
    ./bootstrap.sh "$bin"
fi
slow=0
if [ "${1:-}" = --million ]; then slow=1; shift; fi
if [ "$#" -gt 0 ]; then
    printf 'usage: %s [--built DIR] [--million]\n' "$0" >&2
    exit 2
fi

d=$(mktemp -d "$bin/x25519.XXXXXXXX")
trap 'wait; rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/x25519.blade
test=test/blade/std_x25519.blade
proof=test/blade/ct_verify_x25519.blade
./check.sh --built "$bin" "$lib" "$test" >"$d/audit"
./check.sh --built "$bin" "$lib" "$proof" >"$d/ct-audit"
grep -Fxq 'trust X25519' "$d/audit"
for file in "$lib" "$proof"; do
    [ "$(grep -c '^  (fn ' "$file")" = "$(grep -Fxc '    (meta ct true)' "$file")" ]
done

# Reduce the ladder's structural step bound by one in a temporary copy.
reduce=no
while IFS= read -r line; do
    case $line in
        '  (fn x25519 '*) reduce=yes ;;
        '    (bounds '*)
            if [ "$reduce" = yes ]; then
                steps=${line##* }
                steps=${steps%%')'*}
                printf '%s %d))\n' "${line% *}" "$((steps - 1))"
                reduce=no
                continue
            fi ;;
    esac
    printf '%s\n' "$line"
done <"$lib" >"$d/short.blade"

# Certify the unmodified library both as standalone CT roots and with
# the two APIs exercised together. The RFC harness is separate test code:
# its assertions branch on public expected answers, not part of the proof.
checks=0
for mode in dev release; do
    case $mode in dev) cc=$bin/blade1 ;; release) cc=$bin/blade_rel ;; esac
    for entry in test/blade/ct_verify_entry.blade "$proof"; do
        "$cc" --mode="$mode" --nonfunc "$lib" "$entry" -o "$d/ct"
        "$bin/blade1" verify "$d/ct"
        "$bin/blade_rel" verify "$d/ct"
        "$d/ct"
        checks=$((checks + 2))
    done
    status=0
    "$cc" --mode="$mode" --nonfunc "$d/short.blade" "$proof" -o "$d/bad" 2>"$d/error" || status=$?
    [ "$status" = 53 ] && [ ! -e "$d/bad" ] && grep -Fxq 'steps budget: x25519' "$d/error" || {
        cat "$d/error" >&2
        printf '%s: expected rejection for the reduced X25519 step bound\n' "$mode" >&2
        exit 1
    }
    "$cc" --mode="$mode" --nonfunc "$lib" "$test" -o "$d/$mode"
done

# Both RFC runs and the trace comparison only read the finished images.
# Join before reporting success; the exit trap also waits on errors.
(
    for mode in dev release; do
        if [ "$mode" = release ] && [ "$slow" = 1 ]; then
            "$d/$mode" --million
            printf '%s\n' 'x25519_million=1'
        else
            "$d/$mode"
        fi
        printf '%s rfc7748_vectors=8 x25519_edges=5\n' "$mode"
    done
) &
rfc=$!

# Distinct secrets must change the result, not the sequence of public
# branches and memory indices. Cross-check the trace images' actual outputs.
"$bin/blade_rel" --mode=trace --nonfunc "$lib" "$test" -o "$d/trace"
trace() {
    scalar=$1
    point=cccccccccccccccccccccccccccccccc
    "$d/trace" "$scalar" "$point" >"$d/out" 2>"$d/trace.$2"
    "$d/release" "$scalar" "$point" >"$d/key.$2"
    [ "$(wc -c <"$d/key.$2")" -eq 32 ]
    cmp "$d/out" "$d/key.$2"
}
trace aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa 1
trace BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB 2
bytes=$(wc -c <"$d/trace.1")
[ "$bytes" -gt 0 ] && [ "$((bytes % 16))" -eq 0 ] || exit 1
cmp "$d/trace.1" "$d/trace.2"
if cmp -s "$d/key.1" "$d/key.2"; then
    printf '%s\n' 'X25519 produced identical keys for both trace runs' >&2
    exit 1
fi
wait "$rfc"
printf 'x25519_step_controls=2 x25519_ct_checks=%d x25519_trace_pairs=1 trace_bytes=%s\n' "$checks" "$bytes"
