#!/bin/sh
set -efu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
[ -x "$bin/blade_rel" ] || ./bootstrap.sh "$bin"
d=$(mktemp -d "$bin/config.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/config.blade
suite=test/blade/std_config.blade
set -- src/std/io.blade src/std/utf8.blade
./check.sh --built "$bin" "$@" "$lib" "$suite" >"$d/view"
grep -Fxq 'trust Config' "$d/view"
if grep -Eq 'linux|\(axiom |\(mmap |\(syscall[0-9]|\(heap [1-9]' "$lib"; then exit 1; fi
"$bin/blade_rel" audit --status "$lib" >"$d/status"
grep -Fq 'ensures [proved] (<= result 5)' "$d/status"

runs=0 audits=0 controls=0
for mode in --mode=dev build --mode=release; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc --invariants "$@" "$lib" "$suite" -o "$d/test"
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/test"
        "$bin/blade_rel" verify "$d/test"
        audits=$((audits + 2))
    fi
    "$d/test"
    runs=$((runs+1))
done

reject() {
    expected=$1 status=0
    shift
    rm -f "$d/bad"
    "$@" 2>"$d/error" || status=$?
    if [ "$status" -ne "$expected" ] || [ -e "$d/bad" ]; then
        cat "$d/error" >&2
        printf 'config %s: expected rejection %s, got %s\n' "$target" "$expected" "$status" >&2
        exit 1
    fi
    controls=$((controls+1))
}

# Check preservation separately from the scalar audit. Neither flag may
# accept a store with just one of its two required upper bounds established.
for guard in 1 2 3 4; do
    i=0 target=
    while IFS= read -r line; do
        case $line in
            '  (fn '*) name=${line#*fn }; fn=${name%% *} ;;
            *'(assert '*)
                i=$((i+1))
                if [ "$guard" -eq "$i" ]; then target=$fn; continue; fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/unsafe.blade"
    [ -n "$target" ]
    for flag in --invariants --nonfunc; do
        reject 6 "$bin/blade_rel" build "$flag" "$@" "$d/unsafe.blade" "$suite" -o "$d/bad"
        grep -Fq "Unproved VC: struct invariant $target:" "$d/error"
    done
done

# Step counts charge called functions and loop bounds. Stack controls
# exercise the native verifier independently of the source checker.
reduce() {
    active=no
    while IFS= read -r line; do
        case $line in
            "  (fn $target"|"  (fn $target "*) active=yes ;;
            '    (bounds '*)
                if [ "$active" = yes ]; then
                    tail=${line#*"($1 "}
                    cost=${tail%%")"*}
                    line=${line%"$tail"}$((cost-1))${tail#"$cost"}
                    active=no
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib"
}
for target in config-init name-ok same-name config-find trim unescape quoted read-value \
    separator assignment lines config-parse emit literal escape write-text write-value render config-write; do
    reduce steps >"$d/less.blade"
    reject 53 "$bin/blade_rel" build --nonfunc "$@" "$d/less.blade" "$suite" -o "$d/bad"
    grep -Fxq "steps budget: $target" "$d/error"
    reduce stack >"$d/less.blade"
    reject 8 "$bin/blade_rel" build --nonfunc "$@" "$d/less.blade" "$suite" -o "$d/bad"
done
printf 'config_runs=%d config_audits=%d config_raw_bytes=256 config_controls=%d\n' "$runs" "$audits" "$controls"
