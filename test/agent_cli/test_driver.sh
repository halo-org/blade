#!/bin/sh
set -eu
exe=$1
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
printf 'module A\narg x 0 7\neffect io\naxiom ffi.read\nreturn x\n' >"$d/a"
printf 'module B\nimport A\nreturn 2\n' >"$d/b"
printf 'module C\nimport B\narg x 0 4\nlet y = x + 1\nreturn y\n' >"$d/c"
run() { "$exe" "$@" "$d/c" "$d/a" "$d/b"; }

run --emit=biface >"$d/c.biface"
run --emit=bproof >"$d/c.bproof"
run --emit=cache --biface="$d/c.biface" --bproof="$d/c.bproof" >"$d/status"
printf '{"cache":{"A":"miss","B":"miss","C":"miss"},"m":"C","v":1}\n' | cmp - "$d/status"
run --emit=cache --warm --biface="$d/c.biface" --bproof="$d/c.bproof" >"$d/status"
printf '{"cache":{"A":"hit","B":"hit","C":"hit"},"m":"C","v":1}\n' | cmp - "$d/status"
for q in --query=goal --query=type --query=effects --query=bounds --emit=trust-manifest; do
    run "$q" >"$d/out"
    "$exe" "$q" "$d/c" "$d/b" "$d/a" | cmp - "$d/out"
    run "$q" --sexpr >"$d/out"
    "$exe" --sexpr "$q" "$d/c" "$d/b" "$d/a" | cmp - "$d/out"
done
run --query=effects | grep -q '"effects":\["io"\]'
run --emit=trust-manifest | grep -q '"A":\["ffi.read"\]'
# Cache replay and protocol errors must never leak a partial artifact.
reject() {
    code=$1
    shift
    rc=0
    run "$@" >"$d/out" 2>"$d/err" || rc=$?
    test "$rc" = 2 && test ! -s "$d/out" || exit 1
    printf '{"code":"%s","v":1}\n' "$code" | cmp - "$d/err"
}
reject usage --query=goal --query=type
reject usage --sexpr --emit=bproof
: >"$d/empty.biface"
reject proof --emit=cache --warm --biface="$d/empty.biface"
printf '\0' >>"$d/c.bproof"
reject proof --emit=cache --warm --bproof="$d/c.bproof"
printf 'module C\nimport B\narg x 0 255\nlet y = x + 1\nreturn y\n' >"$d/c"
rc=0
run --emit=bproof >"$d/out" 2>"$d/err" || rc=$?
test "$rc" = 1 && test ! -s "$d/out" || exit 1
grep -q '"code":"overflow"' "$d/err"
