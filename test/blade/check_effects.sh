#!/bin/sh
# Check the source boundary separately from the machine image and its result.
set -f
. "${0%/*}/check_common.sh"
private_build "$@"
checks=0 controls=0
check() {
    "$@" || { echo "effect check failed: $*" >&2; exit 1; }
    checks=$((checks+1))
}
reject() {
    want=$1 pattern=$2 rc=0
    shift 2
    rm -f "$d/rejected"
    "$cc" "$@" >"$d/out" 2>"$d/err" || rc=$?
    if [ "$rc" != "$want" ] || [ -e "$d/rejected" ] || ! grep -Fq "$pattern" "$d/err" ||
       ! grep -Fq "error[E0$(printf '%02d' "$want")]:" "$d/err"; then
        cat "$d/err" >&2
        echo "expected $want ($pattern), got $rc: $*" >&2
        exit 1
    fi
    controls=$((controls+1))
}
change() (
    n=0
    while IFS= read -r line; do
        case $line in
            *"$1"*) line=${line%%"$1"*}$2${line#*"$1"}; n=$((n+1)) ;;
        esac
        printf '%s\n' "$line"
    done
    [ "$n" = 1 ] || { echo "expected one match for $1" >&2; exit 1; }
)
execute() {
    code=0
    verify_both 0 "$d/image"
    "$d/image" >"$d/out" || code=$?
    check test "$code" = "$1"
    check test ! -s "$d/out"
}
positive() (
    answer=$1; shift
    for tier in --mode=dev --mode=release build; do
        "$bin/blade1" "$tier" --invariants --nonfunc "$@" -o "$d/peer"
        "$cc" "$tier" --nonfunc --invariants "$@" -o "$d/image"
        cmp "$d/peer" "$d/image"
        verify_both 0 "$d/image"
        code=0
        "$d/image" >"$d/out" || code=$?
        [ "$code" = "$answer" ] && [ ! -s "$d/out" ] || exit 1
    done
)
for name in services app io probe forward ct; do
    f=test/blade/effects_$name.blade
    cp "$f" "$d/$name.blade"
    for compiler in "$cc" "$bin/blade1"; do
        "$compiler" fmt "$f" >"$d/fmt"
        check cmp "$f" "$d/fmt"
    done
    check "$cc" core "$f"
done
svc=$d/services.blade app=$d/app.blade io=$d/io.blade probe=$d/probe.blade
fast=$d/forward.blade ct=$d/ct.blade bad=$d/bad.blade
check positive 17 "$fast"
check positive 0 "$ct"
check positive 0 "$svc" "$io" "$probe"
check "$cc" check "$probe" "$io" "$svc"
"$cc" audit "$svc" "$app" >"$d/view"
check grep -Fxq 'open App.app' "$d/view"
check grep -Fq '(uses Console Clock Log)' "$d/view"
check grep -Fxq '(effect Clock (op tick (params) u32))' "$d/view"
"$cc" audit "$svc" "$io" "$probe" >"$d/view"
check grep -Fxq 'pure Services' "$d/view"
check grep -Fxq 'pure IoBoundary IoBoundary.request IoBoundary.closed IoBoundary.send' "$d/view"
check grep -Fxq 'trust IoBoundary' "$d/view"
for event in miss hit; do
    "$cc" build --cache "$svc" "$io" "$probe" -o "$d/image" 2>"$d/log"
    check test "$(grep -c "^cache $event:" "$d/log")" = 3
    execute 0
done
cp "$io" "$d/good"
change '(^ x 1)' '(^ x (u32 1))' <"$d/good" >"$io"
"$cc" build --cache "$svc" "$io" "$probe" -o "$d/image" 2>"$d/log"
check test "$(grep -c '^cache miss:' "$d/log")" = 3
execute 0
cp "$d/good" "$io"
change '(export closed)' '(export closed request)' <"$io" >"$bad"
reject 56 'pure: IoBoundary.request: open effect' check "$svc" "$bad"
change '(uses Console)' '' <"$app" >"$bad"
reject 4 "unhandled effect 'Console'" check "$svc" "$bad"
change '(uses Console Clock Log)' '(uses Clock Log)' <"$app" >"$bad"
reject 4 "unhandled effect 'Console'" audit "$svc" "$bad"
change '(uses Read)' '(uses Other)' <"$fast" >"$bad"
reject 4 'unknown effect' build "$bad" -o "$d/rejected"
change '(uses Read)' '(uses Read Read)' <"$fast" >"$bad"
reject 4 'duplicate effect' check "$bad"
change '(with Read' '(with Read (op readone (params (v u64)) u64 (body (return v)))' <"$fast" >"$bad"
reject 4 'duplicate operation' check "$bad"
change '(effect Read' '(effect Read (op flush (params) unit)' <"$fast" >"$bad"
reject 4 'missing operation' check "$bad"
change '(op readone (params (v u64)) u64))' '(op readone (params (x u64)) u64))' <"$fast" >"$bad"
reject 4 'operation signature mismatch' build "$bad" -o "$d/rejected"
change '(return (id v))' '(escape v)' <"$fast" >"$bad"
reject 4 'unsupported escape' check "$bad"
change '(op readone (params (v u64)) u64))' '(op readone (params (v u64)) u64 (spec (ensures (== result v)))))' <"$fast" >"$bad"
reject 4 'unsupported operation contract' check "$bad"
change '(return (id v))' '(return (Read.readone v))' <"$fast" >"$bad"
reject 4 "unhandled effect 'Read'" check "$bad"
change '(return (id v))' '(return (main))' <"$fast" >"$bad"
reject 4 'effect specialization cycle' build "$bad" -o "$d/rejected"
change '(return (id v))' '(return (argc))' <"$fast" >"$bad"
reject 4 'explicit linux' check "$bad"
change '(return (mix x))' '(return (closed x))' <"$ct" >"$bad"
reject 4 'effect specialization cycle' build "$bad" -o "$d/rejected"
change '(return (^ x 90))' '(when (== x 90) (body (return 0))) (return (^ x 90))' <"$ct" >"$bad"
reject 8 'constant-time' build "$bad" -o "$d/rejected"
for flag in dev release; do
    reject 4 'effects require' "$flag" "$fast" "$d/rejected" "$d/cert"
done
for target in arm64 wasm32; do
    reject 4 'effects require' build "--target=$target" "$fast" -o "$d/rejected"
done
for f in "$fast" "$svc"; do
    if "$bin/lisp0" boot/boot.lisp "$f" -o "$d/rejected" >"$d/log" 2>&1; then exit 1; fi
    check grep -Fq 'effects require Direct' "$d/log"
    check test ! -e "$d/rejected"
done
printf 'effects_checks=%d effects_controls=%d\n' "$checks" "$controls"
