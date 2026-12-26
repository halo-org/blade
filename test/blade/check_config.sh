#!/bin/sh
set -f
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/config.blade
suite=test/blade/std_config.blade
set -- src/std/io.blade src/std/utf8.blade
./check.sh --built "$bin" "$@" "$lib" "$suite" >"$d/view"
grep -Fxq 'trust Config' "$d/view"
expect_miss 'unexpected capability in Config' grep -Eq 'linux|\(axiom |\(mmap |\(syscall[0-9]|\(heap [1-9]' "$lib"
"$bin/blade_rel" audit --status "$@" "$lib" >"$d/status"
grep -Fq 'ensures [proved] (<= result 5)' "$d/status"

runs=0 audits=0 controls=0
for mode in --mode=dev build --mode=release; do
    rm -f "$d/test"
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --nonfunc --invariants "$@" "$lib" "$suite" -o "$d/test"
    if [ "$mode" != --mode=release ]; then
        verify_both 0 "$d/test"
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
    if [ "$expected" = 8 ]; then grep -Fq 'CFG peak requires' "$d/error"; fi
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
for target in config-init name-ok same-name config-find trim unescape quoted read-value \
    separator assignment lines config-parse emit literal escape write-text write-value render config-write; do
    lower_bound "$target" steps <"$lib" >"$d/less.blade"
    reject 53 "$bin/blade_rel" build --nonfunc "$@" "$d/less.blade" "$suite" -o "$d/bad"
    grep -Fxq "steps budget: $target" "$d/error"
    lower_bound "$target" stack <"$lib" >"$d/less.blade"
    reject 8 "$bin/blade_rel" build --nonfunc "$@" "$d/less.blade" "$suite" -o "$d/bad"
done
printf 'config_runs=%d config_audits=%d config_raw_bytes=256 config_controls=%d\n' "$runs" "$audits" "$controls"
