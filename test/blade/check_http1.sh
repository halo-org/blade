#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
lib=src/std/http1.blade
suite=test/blade/std_http1.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null
d=$(mktemp -d "$bin/http1.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM

# Both the public trust view and private declarations must be capability-free.
"$bin/blade_rel" audit "$lib" >"$d/view"
grep -Fxq 'trust Http1' "$d/view"
if grep -Eq 'linux|[(](trust|axiom) ' "$lib"; then
    echo 'unexpected capability in Http1' >&2
    exit 1
fi

# Tighten a single bound by one without changing executable code.
reduce() {
    active=no
    while IFS= read -r line; do
        case $line in
            "  (fn $fn"|"  (fn $fn "*) active=yes ;;
            "    (inv "*) case $1 in self.*) active=yes ;; esac ;;
        esac
        case $line in
            *"$1 "*)
                if [ "$active" = yes ]; then
                    tail=${line#*"$1 "}
                    value=${tail%%")"*}
                    line=${line%"$tail"}$((value-1))${tail#"$value"}
                    active=no
                fi ;;
        esac
        printf '%s\n' "$line"
    done <"$lib"
}

reject() {
    expected=$1 status=0
    shift
    "$@" 2>"$d/error" || status=$?
    if [ "$status" -ne "$expected" ]; then
        cat "$d/error" >&2
        echo "$mode $fn: expected exit $expected, got $status" >&2
        exit 1
    fi
    controls=$((controls+1))
}

images=0 audits=0 controls=0
for mode in --mode=dev build --mode=release; do
    cc=$bin/blade_rel
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    "$cc" "$mode" --invariants --nonfunc "$lib" "$suite" -o "$d/test"
    "$d/test"
    images=$((images+1))
    # Raw Release exercises the optimizer, not the native audit subset.
    if [ "$mode" = --mode=release ]; then continue; fi
    "$bin/blade1" verify "$d/test"
    "$bin/blade_rel" verify "$d/test"
    audits=$((audits+2))
    for fn in self.used self.framing self.size; do
        reduce "$fn" >"$d/less.blade"
        reject 6 "$cc" "$mode" --invariants --nonfunc "$d/less.blade" "$suite" -o "$d/rejected"
        test ! -e "$d/rejected"
        grep -q '^Unproved VC: struct invariant ' "$d/error"
    done
    for fn in http-read http-next http-request http-response; do
        reduce steps >"$d/less.blade"
        reject 53 "$cc" "$mode" --invariants --nonfunc "$d/less.blade" "$suite" -o "$d/rejected"
        test ! -e "$d/rejected"
        grep -Fxq "steps budget: $fn" "$d/error"
        reduce stack >"$d/less.blade"
        if [ "$mode" = build ]; then
            reject 8 "$cc" build --invariants --nonfunc "$d/less.blade" "$suite" -o "$d/rejected"
            test ! -e "$d/rejected"
        else
            "$cc" "$mode" --invariants --nonfunc "$d/less.blade" "$suite" -o "$d/small"
            reject 8 "$cc" verify "$d/small"
        fi
    done
done
printf 'http1_images=%d http1_audits=%d http1_controls=%d\n' "$images" "$audits" "$controls"
