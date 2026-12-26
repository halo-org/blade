#!/bin/sh
# Run identical fragment transactions in Dev and audited Release.
export CDPATH=
. "${0%/*}/unit_common.sh"
. test/blade/check_common.sh
lib=src/std/html.blade
runner=test/blade/std_html.blade
./check.sh --built "$bin" "$lib" "$runner" >"$d/audit"
grep -Fxq 'trust Html' "$d/audit"
"$blade" audit --status "$lib" >"$d/status"
grep -q '^pure Html .* Html.html-open ' "$d/status"

reject() {
    expected=$1 reason=$2 rc=0
    shift 2
    "$@" 2>"$d/err" || rc=$?
    if [ "$rc" != "$expected" ] || [ -e "$d/rejected" ]; then
        cat "$d/err" >&2
        fail "$mode: expected $expected ($reason), got $rc"
    fi
    grep -Fq "$reason" "$d/err" || fail "$mode: missing diagnostic: $reason"
}

# Mutate only the temporary copy. A dead helper is still in the closure.
mutate() {
    changed=0
    while IFS= read -r line; do
        case "$1:$line" in
            'depth:          (set! w.depth (+ d 1))')
                line='          (set! w.depth (+ d 2))'
                changed=$((changed+1)) ;;
            *':  (import)')
                if [ "$1" != depth ]; then
                    changed=$((changed+1))
                    printf '%s\n' "$line"
                    line="(fn hidden (params) unit (bounds (stack 1024) (heap $2) (steps 2000000)) (body $3 (return unit)))"
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib" >"$d/bad.blade"
    [ "$changed" -eq 1 ] || fail "expected one $1 mutation"
}

images=0 steps=0 stacks=0 controls=0
for mode in --mode=dev build; do
    cc=$blade
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    rm -f "$d/test" "$d/plain"
    set -- "$cc" "$mode" --nonfunc --invariants
    "$@" "$lib" "$runner" -o "$d/test"
    "$cc" "$mode" "$lib" "$runner" -o "$d/plain"
    cmp "$d/test" "$d/plain"
    verify_both 0 "$d/test"
    "$d/test"
    images=$((images+1))

    mutate depth
    reject 6 'struct invariant html-open' "$@" "$d/bad.blade" "$runner" -o "$d/rejected"
    mutate heap 1 ''
    reject 56 'pure: Html.hidden: heap' "$@" "$d/bad.blade" "$runner" -o "$d/rejected"
    mutate io 0 '(call write 1 "x")'
    reject 56 'pure: Html.hidden: write' "$@" "$d/bad.blade" "$runner" -o "$d/rejected"
    mutate alias 0 '(var w HtmlWriter) (var b (array u8 1)) (call html-init (ref w) false) (call html-text (ref w) b b)'
    reject 56 'pure: Html.hidden: alias' "$@" "$d/bad.blade" "$runner" -o "$d/rejected"
    controls=$((controls+4))

    # Both tiers bind every budget, including private helpers and the runner.
    for src in "$lib" "$runner"; do
        left=$lib right=$runner
        if [ "$src" = "$lib" ]; then left=$d/short.blade; else right=$d/short.blade; fi
        before=$steps
        while IFS= read -r line; do
            case $line in '  (fn '*) fn=${line#*'(fn '}; fn=${fn%% *} ;; *) continue ;; esac
            lower_bound "$fn" steps <"$src" >"$d/short.blade"
            reject 53 "steps budget: $fn" "$@" "$left" "$right" -o "$d/rejected"
            steps=$((steps+1))
            lower_bound "$fn" stack <"$src" >"$d/short.blade"
            if [ "$mode" = build ]; then
                reject 8 'CFG peak requires' "$@" "$left" "$right" -o "$d/rejected"
            else
                rm -f "$d/short"
                "$@" "$left" "$right" -o "$d/short"
                [ -s "$d/short" ] || fail "missing Dev image for $fn"
                reject 8 'CFG peak requires' "$cc" verify "$d/short"
            fi
            stacks=$((stacks+1))
        done <"$src"
        expect_output "$((steps-before))" grep -c '^  (fn ' "$src"
    done
done
printf 'html_images=%d html_step_controls=%d html_stack_controls=%d html_controls=%d\n' \
    "$images" "$steps" "$stacks" "$controls"
