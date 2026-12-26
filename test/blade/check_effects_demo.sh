#!/bin/sh
set -ef
base=examples/effects_demo
color=$base/color.blade
app=$base/app.blade
trial=$base/replay.blade
host=src/std/host.blade
linux=src/std/entry/host_linux.blade
memory='src/std/host_data.blade src/std/host_mem.blade src/std/entry/host_mem.blade'

# The CLI audit enumerates files one at a time. Resolve the complete
# replay closure but project just the module requested by the driver.
if [ "${1:-}" = --cli ]; then
    cc=$2 action=$3 file=$4 view=$5
    set -- "$file" "$host" $memory
    for f in "$color" "$app" "$trial"; do
        if [ "$file" != "$f" ]; then set -- "$@" "$f"; fi
    done
    if [ "$action" = check ]; then exec "$cc" check "$@"; fi
    "$cc" audit "$@" >"$view"
    read -r head module <"$file"
    while IFS= read -r line; do
        case $line in "pure $module"|"pure $module "*) ;; 'pure '*) continue ;; esac
        printf '%s\n' "$line"
        case $line in "trust $module") exit 0 ;; esac
    done <"$view"
    exit 1
fi

. "${0%/*}/check_common.sh"
private_build "$@"
checks=0 controls=0
check() {
    "$@" || { echo "effects demo failed: $*" >&2; exit 1; }
    checks=$((checks+1))
}
reject() {
    rc=0 want=$1 diagnostic=$2; shift 2
    rm -f "$d/rejected"
    "$cc" "$@" >"$d/log" 2>&1 || rc=$?
    if [ "$rc" != "$want" ] || [ -e "$d/rejected" ] || ! grep -Fq "$diagnostic" "$d/log"; then
        cat "$d/log" >&2
        echo "expected exit $want ($diagnostic), got $rc: $*" >&2; exit 1
    fi
    controls=$((controls+1))
}
change() (
    count=0
    while IFS= read -r line; do
        case $line in
            *"$1"*) line=${line%%"$1"*}$2${line#*"$1"}; count=$((count+1)) ;;
        esac
        printf '%s\n' "$line"
    done
    [ "$count" = 1 ]
)
for target in linux arm64 wasm32; do
    "$base/target.sh" "$target" "$cc" >"$d/$target.blade"
done
for file in "$app" "$trial" "$color" "$d/linux.blade" "$d/arm64.blade" "$d/wasm32.blade"; do
    for compiler in "$cc" "$bin/blade1"; do
        "$compiler" fmt "$file" >"$d/fmt"
        check cmp "$file" "$d/fmt"
    done
    check "$cc" core "$file"
done
for compiler in "$cc" "$bin/blade1"; do
    "$compiler" audit --strict "$color" "$d/linux.blade" "$host" "$linux" >"$d/status"
    check grep -Fxq 'export op Color.Letters.upper handlers=1 calls=1 normal_exits=1' "$d/status"
    check grep -Fq 'ensures [proved] (== result (- x 32))' "$d/status"
    check grep -Fq 'proved_clauses=9 unproved_clauses=0 ' "$d/status"
    "$compiler" audit "$color" "$app" "$host" $memory "$trial" >"$d/mem"
    check grep -E '^pure TestColors .*Color.run .*App.app .*Replay.replay .*TestColors.main ' "$d/mem" >/dev/null
done
change '(call Paint.bad-byte index)' '(call write 1 "bad")' <"$color" >"$d/bad"
reject 56 'pure: Color.normalize: write' check "$d/bad"
change '(decode src short)' '(decode src (== out.lf 10))' <"$color" >"$d/bad"
reject 4 'exclusively borrowed' check "$d/bad"
change '(escape false)' '(escape 1)' <"$color" >"$d/bad"
reject 4 'escape type differs' check "$d/bad"
for kind in linux arm64 wasm32; do
    if [ "$kind" = linux ]; then
        file=$color; set -- build --nonfunc "$d/linux.blade" "$host" "$linux"
    else
        file=$d/$kind.blade; set -- build "--target=$kind"
    fi
    change '(Letters.upper x)' '(Letters.upper 96)' <"$file" >"$d/bad"
    reject 6 'requires normalize' "$@" "$d/bad" -o "$d/rejected"
    change '(return (- x 32))' '(return (- x 31))' <"$file" >"$d/bad"
    reject 6 'ensures upper' "$@" "$d/bad" -o "$d/rejected"
done

# Bound controls change only one function at a time. A zero-byte ARM
# leaf has no smaller unsigned cap. Dev checks stack at verify time.
native_limits() {
    file=$1 names=$2; shift 2
    for name in $names; do
        lower_bound "$name" steps <"$file" >"$d/low"
        reject 53 "steps budget: $name" "$tier" --nonfunc "$d/low" "$@" -o "$d/rejected"
        lower_bound "$name" stack <"$file" >"$d/low"
        if [ "$tier" = build ]; then
            reject 8 'declared stack bound exceeded' build --nonfunc "$d/low" "$@" -o "$d/rejected"
        else
            "$cc" "$tier" --nonfunc "$d/low" "$@" -o "$d/short"
            verify_both 8 "$d/short" 2>"$d/error"
            grep -Fq 'declared stack bound exceeded' "$d/error"
            controls=$((controls+1))
        fi
    done
}
core_names='normalize digit decode width report run'
app_names='read-color send-line convert app'
for tier in --mode=dev build; do
    for name in cli replay; do
        case $name in
            cli) set -- "$color" "$d/linux.blade" "$host" "$linux" ;;
            replay) set -- "$color" "$app" "$host" $memory "$trial" ;;
        esac
        "$cc" "$tier" --nonfunc --invariants "$@" -o "$d/$name.$tier"
        "$bin/blade1" "$tier" --nonfunc --invariants "$@" -o "$d/peer"
        check cmp "$d/peer" "$d/$name.$tier"
        verify_both 0 "$d/$name.$tier"
    done
    check "$d/replay.$tier"
    native_limits "$color" "$core_names" "$d/linux.blade" "$host" "$linux"
    native_limits "$d/linux.blade" "$app_names" "$color" "$host" "$linux"
    native_limits "$app" "$app_names" "$color" "$host" $memory "$trial"
    native_limits "$trial" 'trial main' "$color" "$app" "$host" $memory
done
for target in arm64 wasm32; do
    file=$d/$target.blade
    "$cc" build "--target=$target" "$file" -o "$d/$target"
    for compiler in "$bin/blade0" "$bin/blade1"; do
        "$compiler" build "--target=$target" "$file" -o "$d/peer"
        check cmp "$d/$target" "$d/peer"
    done
    for name in $core_names; do
        lower_bound "$name" steps <"$file" >"$d/low"
        reject 53 "steps budget: $name" build "--target=$target" "$d/low" -o "$d/rejected"
        case $target:$name in arm64:width|arm64:report) continue ;; esac
        lower_bound "$name" stack <"$file" >"$d/low"
        reject 8 'target stack peak requires' build "--target=$target" "$d/low" -o "$d/rejected"
    done
done
"$cc" --mode=dev test/arm64/sim.blade -o "$d/sim"
"$d/sim" "$d/arm64" "$d/arm" >/dev/null
words() {
    for v do
        printf '%b' "$(printf '\\0%03o' "$((v&255))" "$(((v>>8)&255))" "$(((v>>16)&255))" "$(((v>>24)&255))")"
    done
}
vector() {
    printf '%b' "$1" >"$d/input"
    printf '%s\n' "$2" >"$d/expected"
    for tier in --mode=dev build; do
        rc=0; "$d/cli.$tier" <"$d/input" >"$d/actual" || rc=$?
        check test "$rc" = "$3"
        check cmp "$d/expected" "$d/actual"
    done
    n=$(wc -c <"$d/input")
    { words 32768 "$n" 65536 "$n" 65536 8; cat "$d/input"; } >"$d/request"
    { words "$3"; cat "$d/expected"; } >"$d/response"
    "$d/arm" <"$d/request" >"$d/actual"
    check cmp "$d/response" "$d/actual"
}
vector '' '!LENGTH' 1
vector '#0f9' '#00FF99' 0
vector '#abC\n' '#AABBCC' 0
vector '#A9b0Fc' '#A9B0FC' 0
vector '#ffffff\n' '#FFFFFF' 0
vector '#11223344' '!LENGTH' 1
vector '0123' '!BYTE:0' 1
vector '#zZz' '!BYTE:1' 1
vector '#a\000b' '!BYTE:2' 1
vector '#FF0xzz' '!BYTE:4' 1
vector '#12345g\n' '!BYTE:6' 1
printf '#fff' >"$d/input"
rc=0; "$d/cli.build" <"$d/input" >&- || rc=$?; check test "$rc" = 1
if command -v node >/dev/null 2>&1; then node "$base/parity.mjs" "$d"; fi
printf 'effects_demo_checks=%s effects_demo_controls=%s\n' "$checks" "$controls"
