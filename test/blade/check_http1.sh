#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
lib=src/std/http1.blade
suite=test/blade/std_http1.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null

# Both the public trust view and private declarations must be capability-free.
"$bin/blade_rel" audit "$lib" >"$d/view"
grep -Fxq 'trust Http1' "$d/view"
expect_miss 'unexpected capability in Http1' grep -Eq 'linux|[(](trust|axiom) ' "$lib"

# Tighten just the chosen field in the struct invariant.
reduce_field() {
    changed=0
    while IFS= read -r line; do
        case $line in
            '    (inv '*"$1 "*)
                tail=${line#*"$1 "}
                value=${tail%%")"*}
                line=${line%"$tail"}$((value-1))${tail#"$value"}
                changed=$((changed+1)) ;;
        esac
        printf '%s\n' "$line"
    done <"$lib"
    [ "$changed" -eq 1 ]
}

reject() {
    expected=$1 status=0
    shift
    "$@" 2>"$d/error" || status=$?
    if [ "$status" -ne "$expected" ] || [ -e "$d/rejected" ]; then
        cat "$d/error" >&2
        echo "$mode $fn: expected exit $expected, got $status" >&2
        exit 1
    fi
    if [ "$expected" = 8 ]; then grep -Fq 'CFG peak requires' "$d/error"; fi
    controls=$((controls+1))
}

images=0 audits=0 controls=0
for mode in --mode=dev build --mode=release; do
    rm -f "$d/test"
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --invariants --nonfunc "$lib" "$suite" -o "$d/test"
    "$d/test"
    images=$((images+1))
    # Raw Release exercises the optimizer, not the native audit subset.
    if [ "$mode" = --mode=release ]; then continue; fi
    verify_both 0 "$d/test"
    audits=$((audits+2))
    for fn in self.used self.framing self.size; do
        reduce_field "$fn" >"$d/less.blade"
        reject 6 "$cc" "$mode" --invariants --nonfunc "$d/less.blade" "$suite" -o "$d/rejected"
        grep -q '^Unproved VC: struct invariant ' "$d/error"
    done
    for fn in http-read http-next http-request http-response; do
        lower_bound "$fn" steps <"$lib" >"$d/less.blade"
        reject 53 "$cc" "$mode" --invariants --nonfunc "$d/less.blade" "$suite" -o "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/error"
        lower_bound "$fn" stack <"$lib" >"$d/less.blade"
        if [ "$mode" = build ]; then
            reject 8 "$cc" build --invariants --nonfunc "$d/less.blade" "$suite" -o "$d/rejected"
        else
            "$cc" "$mode" --invariants --nonfunc "$d/less.blade" "$suite" -o "$d/$mode.$fn"
            [ -s "$d/$mode.$fn" ]
            reject 8 "$cc" verify "$d/$mode.$fn"
        fi
    done
done
printf 'http1_images=%d http1_audits=%d http1_controls=%d\n' "$images" "$audits" "$controls"
