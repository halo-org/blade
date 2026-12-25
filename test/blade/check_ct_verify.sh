#!/bin/sh
# Run after ./bootstrap.sh build. Optional arguments: bootstrap dir, std dir.
# Use complete, unmodified library modules, including their stack contracts.
set -eu
export LC_ALL=C
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
std=${2:-src/std}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
tmp=$(mktemp -d "$bin/ct-verify.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
entry=test/blade/ct_verify_entry.blade
verified=0
rejected=0
check() {
    expected=$1
    for verifier in "$bin/blade1" "$bin/blade_rel"; do
        status=0
        "$verifier" verify "$tmp/image" || status=$?
        if [ "$status" != "$expected" ]; then
            printf '%s/%s: %s verify expected %d, got %d\n' \
                "$mode" "$case" "$verifier" "$expected" "$status" >&2
            exit 1
        fi
    done
    if [ "$expected" = 0 ]; then
        verified=$((verified+1))
    else
        rejected=$((rejected+1))
    fi
}
compile() {
    "$bin/blade_rel" "--mode=$mode" "$@" "$entry" -o "$tmp/image"
}
for f in test/blade/ct_verify_*.blade; do
    "$bin/blade_rel" fmt "$f" >"$tmp/canonical"
    cmp "$f" "$tmp/canonical"
done
for mode in dev release; do
    case=public
    compile test/blade/ct_verify_public.blade
    check 0
    case=corrupted
    printf 'x' >>"$tmp/image"
    check 8
    for case in field array branch select lookup store loop length divisor dividend shift join backedge stack; do
        compile "test/blade/ct_verify_$case.blade"
        check 8
    done
    for case in ct sha256; do
        compile "$std/$case.blade"
        check 0
    done
    if [ -f "$std/hmac.blade" ]; then
        case=hmac
        compile "$std/hmac.blade" "$std/ct.blade" "$std/sha256.blade"
        check 0
    fi
done
printf 'ct_verified_images=%d ct_rejected_images=%d\n' "$verified" "$rejected"
