#!/bin/sh
set -eu
cd "$1"
./check

# Independent SHA checks: lengths 0..4096 in 17-byte chunks and one-shot.
# The aggregate was generated separately with hashlib over bytes(i%256).
./check digests > digests
expected=e3543a2f2575bf555e984214c2bf0e81584400a9781c1615f5a7877fd7adb6ed
test "$(sha256sum digests | cut -d' ' -f1)" = "$expected"

./check fixtures > pins
read -r policy body < pins
test "$policy" = "$(printf 'verified-only' | sha256sum | cut -d' ' -f1)"
# Erased private program: ARG; CALL A.run; CONST 0; MUL; CONST 0; ADD; END.
program='BCO\001\001\007\000\000\006\000\004\006\000\002\000'
test "$body" = "$(printf '%b' "$program" | sha256sum | cut -d' ' -f1)"
./bverify "$policy" "$body" D.biface D.bproof A.biface > keys
./bverify "$policy" "$body" D.biface - A.biface < D.bproof > streamed
cmp keys streamed
read -r public proof key < keys
test "$public" = "$(sha256sum D.biface | cut -d' ' -f1)"
test "$proof" = "$(sha256sum D.bproof | cut -d' ' -f1)"
test "$key" = ee9c0067e07cb217110ac6a0f7302a97ba9bf92e5dd655010644cedc8243b376

reject() {
    if ./bverify "$@" > rejected; then exit 1; else test "$?" = 1; fi
    test ! -s rejected
}
reject "$policy" "$body" D.biface D.bproof
reject "$policy" "$body" D.biface D.bproof D.biface
reject "$body" "$policy" D.biface D.bproof A.biface
reject "$policy" "$public" D.biface D.bproof A.biface
reject "$policy" "$body" D.biface - A.biface < /dev/null
printf 'proof_cache: stream, SHA-256, proof replay and dependency checks passed\n'
