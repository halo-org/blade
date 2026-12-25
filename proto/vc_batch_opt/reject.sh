#!/bin/sh
set -eu
reject() {
    status=0
    ./replay base || status=$?
    test "$status" -eq 1
}
reject < edited.bvc
head -c -1 single.bvc | reject
(cat single.bvc; echo x) | reject
# Corrupt a function key, the initial offset and the first proof opcode.
for offset in 8 16008 56012; do
    cp single.bvc corrupt.bvc
    printf '\377\377\377\377' | dd of=corrupt.bvc bs=1 seek="$offset" conv=notrunc status=none
    reject < corrupt.bvc
done
rm corrupt.bvc
