#!/bin/sh
# No external validator, binary conversion tools or runtime required.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; *) cd ../.. ;; esac
bin=${1:-build}
if [ "$#" -eq 0 ] && { [ ! -x "$bin/blade_rel" ] || [ ! -x "$bin/blade0" ] || [ ! -x "$bin/blade1" ]; }; then
    ./bootstrap.sh "$bin"
fi
umask 077
# Defer interruption until the temporary directory has an exit trap.
interrupted=0
trap 'interrupted=1' HUP INT TERM
d=$(trap '' HUP INT TERM; mktemp -d "$bin/wasm-check.XXXXXXXX") || exit $?
trap 'trap "" HUP INT TERM; rm -rf "$d" || exit 1' 0
trap 'exit 1' HUP INT TERM
[ "$interrupted" -eq 0 ] || exit 1
src=test/wasm32_native
v=$src/validate_wasm.blade
"$bin/blade_rel" fmt "$v" >"$d/formatted" || exit $?
cmp "$d/formatted" "$v" || exit $?
"$bin/blade_rel" --mode=release "$v" -o "$d/check"
checks=0
controls=0
accept() {
    "$d/check" "$1" || { echo "rejected valid Wasm: $1" >&2; exit 1; }
    checks=$((checks + 1))
}
for path in "$src"/canonical/*.blade "$src"/*.blade; do
    [ "$path" != "$v" ] || continue
    "$bin/blade0" build --target=wasm32 "$path" -o "$d/reference"
    accept "$d/reference"
    for tier in blade1 blade_rel; do
        "$bin/$tier" build --target=wasm32 "$path" -o "$d/rebuilt"
        cmp "$d/reference" "$d/rebuilt" || exit $?
        checks=$((checks + 1))
    done
done

# Build a small valid module from escaped octets. Each control changes
# just one structural property. Only a clean validation failure counts:
# exit 2 (I/O), a signal, or a bounds trap must fail the harness.
magic='\0000asm\0001\0000\0000\0000'
type='\0001\0005\0001\0140\0000\0001\0177'
func='\0003\0002\0001\0000'
exported='\0007\0005\0001\0001f\0000\0000'
code='\0012\0006\0001\0004\0000\0101\0000\0013'
head=$magic$type$func$exported
printf '%b' "$head$code" >"$d/good"
accept "$d/good"
reject() {
    name=$1
    shift
    printf '%b' "$@" >"$d/bad" || exit $?
    rc=0
    "$d/check" "$d/bad" || rc=$?
    if [ "$rc" -ne 1 ]; then
        echo "control $name: expected validator exit 1, got $rc" >&2
        exit 1
    fi
    controls=$((controls + 1))
}
reject magic '\0001asm\0001\0000\0000\0000' "$type$func$exported$code"
reject version '\0000asm\0002\0000\0000\0000' "$type$func$exported$code"
reject order "$magic$func$type$exported$code"
reject duplicate "$magic$type$type$func$exported$code"
reject trailing "$head$code" '\0000'
reject cut "$head" '\0012\0006\0001\0004\0000\0101\0000'
reject length "$head" '\0012\0005\0001\0004\0000\0101\0000\0013'
reject uleb_padding "$head" '\0012\0206\0000\0001\0004\0000\0101\0000\0013'
reject uleb_overflow "$head" '\0012\0206\0200\0200\0200\0020\0001\0004\0000\0101\0000\0013'
reject sleb_padding "$head" '\0012\0007\0001\0005\0000\0101\0200\0000\0013'
reject sleb_overflow "$head" '\0012\0012\0001\0010\0000\0101\0200\0200\0200\0200\0010\0013'
reject type "$magic" '\0001\0005\0001\0140\0000\0001\0176' "$func$exported$code"
reject type_index "$magic$type" '\0003\0002\0001\0001' "$exported$code"
reject export_index "$magic$type$func" '\0007\0005\0001\0001f\0000\0001' "$code"
reject export_kind "$magic$type$func" '\0007\0005\0001\0001f\0002\0000' "$code"
reject code_count "$head" '\0012\0006\0002\0004\0000\0101\0000\0013'
reject body_length "$head" '\0012\0006\0001\0003\0000\0101\0000\0013'
reject end "$head" '\0012\0006\0001\0004\0000\0101\0000\0005'
reject call "$head" '\0012\0006\0001\0004\0000\0020\0001\0013'
reject local "$head" '\0012\0006\0001\0004\0000\0040\0000\0013'
reject result "$head" '\0012\0004\0001\0002\0000\0013'
reject memory "$head" '\0012\0011\0001\0007\0000\0101\0000\0050\0002\0000\0013'
reject stack "$head" '\0012\0007\0001\0005\0000\0101\0000\0152\0013'
reject branch "$head" '\0012\0006\0001\0004\0000\0014\0001\0013'
reject data "$head$code" '\0013\0006\0001\0000\0101\0000\0013\0000'
printf 'wasm_pure_checks=%s wasm_pure_controls=%s\n' "$checks" "$controls"
