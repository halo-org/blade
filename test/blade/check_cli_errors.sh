#!/bin/sh
# Compare Dev and Release compiler exits, diagnostics and output preservation.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; *) cd ../.. ;; esac
bin=${1:-build}
if [ "$#" = 0 ]; then ./bootstrap.sh "$bin"; fi
d=
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
d=$(mktemp -d "$bin/cli-errors.XXXXXXXX")
elf=$d/image
btv=$d/manifest
good=$d/source
ct=test/blade/ct_verify_branch.blade
nf=test/blade/nonfunc
cp test/blade/ct_verify_entry.blade "$good"
ln -s source "$d/link"

# Both spellings must succeed silently on stderr and print the same help.
for cc in blade1 blade_rel; do
    for flag in --help -h; do
        if ! "$bin/$cc" "$flag" >"$d/$cc.$flag" 2>"$d/help.err" || [ -s "$d/help.err" ]; then
            cat "$d/help.err" >&2
            echo "$cc $flag: expected exit 0 and no stderr" >&2
            exit 1
        fi
    done
    cmp "$d/$cc.--help" "$d/$cc.-h"
done
cmp "$d/blade1.--help" "$d/blade_rel.--help"
grep -Fq 'Usage:' "$d/blade1.--help"
grep -Fq -- '--cache=DIR' "$d/blade1.--help"
grep -Fq 'blade build --std=LinuxHost examples/fizzbuzz.blade -o fizzbuzz' "$d/blade1.--help"
grep -Fq 'blade verify fizzbuzz' "$d/blade1.--help"

# Invalid source files live outside the canonical fixture set.
program() {
    printf '(module Demo (export %s) (import) (fn %s (params) u64 (bounds (stack 128) (steps 64)) (body (return %s))))\n' \
        "$2" "$2" "$3" >"$d/$1"
}
program previous main 7
program type main true
program scope main unknown
program no-main helper 0
program divisor main '(/ 1 0)'
printf '\377' >"$d/lex"
printf '(module Broken' >"$d/parse"
printf '%s\n' '(module App (export main) (import Lib) (fn main (params) u64
  (bounds (stack 128) (steps 64)) (body (return 0))))' >"$d/app"
printf '%s\n' '(module Lib (export) (import App) (type Item u32))' >"$d/lib"
printf '%s\n' '(module Base (export) (import) (type Data u32))' >"$d/base"
printf '%s\n' '(module Other (export) (import) (type Item u32))' >"$d/other"
printf '%s\n' '(module Demo (export main)
  (import Base
    Other Base)
  (fn main (params) u64 (bounds (stack 64) (steps 16))
    (spec (ensures (== result 0))) (body (return 0))))' >"$d/duplicate"
printf '%s\n' '(module Plan (export) (import) (meta rows (row prod x86_64-linux release))
  (meta source Base "base" true) (meta source Demo "duplicate" true)
  (meta source Other "other" true))' >"$d/rows"
# One byte beyond the verifier input cap, also over the single-source cap.
dd if=/dev/zero bs=1048576 count=4 >"$d/large" 2>/dev/null
printf x >>"$d/large"

cat >"$d/opaque" <<'BLADE'
(module Contract (export main) (import)
  (fn main (params) u64 (bounds (stack 128) (steps 64))
    (spec (ensures (valid result))) (body (return 0))))
BLADE

for cc in blade1 blade_rel; do
    # A missing proof changes the strict exit status, not the report or
    # whether the executable passes machine verification.
    "$bin/$cc" audit --status "$d/opaque" >"$d/status"
    rc=0
    "$bin/$cc" audit --strict "$d/opaque" >"$d/strict" || rc=$?
    [ "$rc" -eq 6 ]
    cmp "$d/status" "$d/strict"
    grep -Fq 'ensures [unproved] (valid result)' "$d/status"
    "$bin/$cc" build "$d/opaque" -o "$d/checked"
    "$bin/$cc" verify "$d/checked"
    [ ! -e "$d/opaque.biface" ]
    [ ! -e "$d/opaque.bproof" ]

    # Start with usable outputs. A valid import cycle is allowed without
    # the cache, which needs a topological order for its dependency digests.
    "$bin/$cc" fmt "$good" >"$d/fmt"
    cmp "$d/fmt" "$good"
    "$bin/$cc" build "$good" -o "$d/$cc.elf"
    "$bin/$cc" verify "$d/$cc.elf"
    "$d/$cc.elf"
    "$bin/$cc" build "$d/app" "$d/lib" -o "$d/cycle"
    "$d/cycle"
    for mode in dev release; do
        "$bin/$cc" "$mode" "$good" "$d/$cc.$mode" "$d/$cc.$mode.btv"
        [ -s "$d/$cc.$mode.btv" ]
        "$d/$cc.$mode"
    done
done
for suffix in elf dev dev.btv release release.btv; do
    cmp "$d/blade1.$suffix" "$d/blade_rel.$suffix"
done
# Raw compilation may emit a CT candidate that the build gate must reject.
"$bin/blade_rel" --mode=dev "$good" "$ct" -o "$d/secret-branch"
cp "$d/blade1.elf" "$d/corrupt"
printf x >>"$d/corrupt"

reject() {
    expected=$1
    shift
    for cc in blade1 blade_rel; do
        status=0
        "$bin/$cc" "$@" >"$d/stdout" 2>"$d/$cc.err" || status=$?
        if [ "$status" != "$expected" ] || [ -s "$d/stdout" ]; then
            cat "$d/$cc.err" >&2
            printf '%s: expected exit %s and no stdout, got %s: %s\n' "$cc" "$expected" "$status" "$*" >&2
            exit 1
        fi
        if [ "$state" = fresh ]; then
            if [ -e "$elf" ] || [ -e "$btv" ]; then
                echo "$cc published output on failure: $*" >&2
                exit 1
            fi
        else
            cmp "$d/old.elf" "$elf"
            cmp "$d/old.btv" "$btv"
        fi
    done
    cmp "$d/blade1.err" "$d/blade_rel.err"
    controls=$((controls + 1))
}

"$bin/blade1" dev "$d/previous" "$d/old.elf" "$d/old.btv"
controls=0

# Machine records use zero-based, half-open byte spans. Only percent-decode
# a string once. Even a bad last span must not emit a partial record.
cat >"$d/want-records" <<'EOF'
(diagnostic (code E003) (span "src/file (1).blade" 0 5) (related (span "path%22%5c%0a%250a" 2 3) (span "other" 9 10)) (reason "found %22x%22%0aexpected '%25foo'"))
(diagnostic (code E999) (span "src/file (1).blade" 6 6) (related) (reason "%00%09%ff"))
EOF
for cc in blade1 blade_rel; do
    "$bin/$cc" build src/lex.blade src/parse.blade src/check.blade src/diag.blade \
        test/blade/diag_sexp.blade -o "$d/records"
    "$d/records" >"$d/stdout" 2>"$d/actual-records"
    [ ! -s "$d/stdout" ]
    cmp "$d/want-records" "$d/actual-records"
done

# Human coordinates stay one-based even when a line has to scroll.
state=fresh
printf '%140s;tail\r\n' '' >"$d/long"
reject 3 check "$d/long"
grep -Fq -- "--> $d/long:1:141" "$d/blade1.err"
grep -Fxq "$(printf ' 1 | ...%57s;tail' '')" "$d/blade1.err"
grep -Fxq "$(printf '   | %60s^ unexpected here' '')" "$d/blade1.err"
printf '(module Demo\r\n' >"$d/eof"
reject 3 check "$d/eof"
grep -Fq -- "--> $d/eof:2:1" "$d/blade1.err"
grep -Fq -- "::: $d/eof:1:1" "$d/blade1.err"
grep -Fq "note: expected '(export ...)'" "$d/blade1.err"
printf '0x2g\n' >"$d/bad-digit"
reject 3 check "$d/bad-digit"
grep -Fq -- "--> $d/bad-digit:1:4" "$d/blade1.err"
grep -Fq 'help: use 0-9, a-f or A-F' "$d/blade1.err"
printf 'ok\377name\n' >"$d/bad-byte"
reject 3 check "$d/bad-byte"
grep -Fq -- "--> $d/bad-byte:1:3" "$d/blade1.err"
grep -Fq 'note: found byte 0xff' "$d/blade1.err"
grep -Fq 'help: use printable ASCII' "$d/blade1.err"

# The module, not the source basename or cwd, selects each cache pair.
obj="$d/object files"
mkdir "$obj" "$d/a" "$d/b"
printf '%s\n' '(module App (export main) (import Lib) (fn main (params) u64
  (bounds (stack 128) (steps 64)) (body (return (value)))))' >"$d/a/unit"
printf '%s\n' '(module Lib (export value) (import) (fn value (params) u64
  (bounds (stack 64) (steps 32)) (body (return 0))))' >"$d/b/unit"
cp "$d/a/unit" "$d/a/unit.biface"
(
    trap 'chmod 755 "$d/a" "$d/b"' 0
    chmod 555 "$d/a" "$d/b"
    "$bin/blade1" build --cache="$obj/" "$d/a/unit" "$d/b/unit" -o "$d/cold" 2>"$d/log"
    [ "$(grep -c '^cache miss: ' "$d/log")" -eq 2 ]
    cc=$(cd "$bin" && pwd)/blade_rel
    (
        cd "$d"
        rc=0
        "$cc" build --cache=. a/unit b/unit -o App.biface 2>log || rc=$?
        [ "$rc" -eq 8 ] && [ ! -e App.biface ] && [ ! -e Lib.bproof ] || exit 1
        "$cc" '--cache=object files' build a/unit b/unit -o warm 2>log
    )
    [ "$(grep -c '^cache hit: ' "$d/log")" -eq 2 ]
    cmp "$d/cold" "$d/warm"
)
cmp "$d/a/unit" "$d/a/unit.biface"
[ ! -e "$d/a/unit.bproof" ] && [ ! -e "$d/b/unit.biface" ] && [ ! -e "$d/b/unit.bproof" ] || exit 1
rm "$d/a/unit.biface"
"$bin/blade_rel" build --cache "$d/a/unit" "$d/b/unit" -o "$d/bare" 2>"$d/log"
cmp "$d/cold" "$d/bare"
for suffix in biface bproof; do
    cmp "$obj/App.$suffix" "$d/a/unit.$suffix"
    cmp "$obj/Lib.$suffix" "$d/b/unit.$suffix"
done

for state in fresh existing; do
    if [ "$state" = existing ]; then
        cp "$d/old.elf" "$elf"
        cp "$d/old.btv" "$btv"
    fi
    reject 1
    reject 1 --mode=unknown "$good" -o "$elf"
    reject 1 build "$good" --output "$elf"
    reject 1 build --target=unknown "$good" -o "$elf"
    reject 1 build "$good" -o "$good"
    reject 1 fmt "$good" "$good"
    reject 1 audit --strict
    for flag in --cache --invariants --nonfunc; do
        reject 1 build "$flag" "$flag" "$good" -o "$elf"
    done

    # Inspection and direct compilation group input failures under 3.
    reject 3 check "$d/missing"
    reject 3 fmt "$d/lex"
    reject 3 audit "$d/parse"
    reject 4 core bench/blade/simd_dot.blade
    reject 2 verify "$d/missing"
    reject 2 build --target=arm64 "$d/missing" -o "$elf"
    reject 2 build "$good" -o "$d"
    reject 2 build "$good" -o "$d/link"
    reject 4 build --target=wasm32 "$good" -o "$elf"
    reject 7 build --target=arm64 "$good" -o "$elf"
    reject 8 verify "$d/corrupt"
    reject 8 verify "$d/secret-branch"
    reject 9 verify "$d/large"

    # The certificate pipeline checks types at 4 and lowers to MIR at 5.
    for mode in dev release; do
        reject 1 "$mode" "$good" "$elf" "$elf"
        reject 1 "$mode" "$good" "$good" "$btv"
        reject 1 "$mode" "$good" "$elf" "$good"
        reject 2 "$mode" "$good" "$d/link" "$btv"
        reject 2 "$mode" "$good" "$elf" "$d/link"
        reject 2 "$mode" "$good" "$d" "$btv"
        reject 2 "$mode" "$good" "$d/missing/image" "$btv"
        reject 2 "$mode" "$good" "$elf" "$d"
        reject 2 "$mode" "$d/missing" "$elf" "$btv"
        reject 3 "$mode" "$d/parse" "$elf" "$btv"
        reject 4 "$mode" "$d/type" "$elf" "$btv"
        reject 4 "$mode" "$d/scope" "$elf" "$btv"
        reject 5 "$mode" "$d/no-main" "$elf" "$btv"
        reject 6 "$mode" "$d/divisor" "$elf" "$btv"
        reject 9 "$mode" "$d/large" "$elf" "$btv"
    done

    reject 3 build "$d/missing" -o "$elf"
    reject 3 build "$good" "$good" -o "$elf"
    reject 4 build "$d/app" -o "$elf"
    grep -Fq "error[E004]: imported module 'Lib' was not provided" "$d/blade1.err"
    cp "$d/blade1.err" "$d/missing-import.err"
    reject 4 build --cache "$d/app" -o "$elf"
    cmp "$d/missing-import.err" "$d/blade1.err"
    [ ! -e "$d/app.biface" ] && [ ! -e "$d/app.bproof" ] || exit 1

    # Repetition is local to a single import list, independent of provider order.
    reject 4 build "$d/base" "$d/duplicate" "$d/other" -o "$elf"
    grep -Fxq "error[E004]: duplicate import of module 'Base'" "$d/blade1.err"
    grep -Fq -- "--> $d/duplicate:3:11" "$d/blade1.err"
    grep -Fq -- "::: $d/duplicate:2:11" "$d/blade1.err"
    cp "$d/blade1.err" "$d/duplicate.err"
    reject 4 build --cache "$d/duplicate" "$d/base" "$d/other" -o "$elf"
    cmp "$d/duplicate.err" "$d/blade1.err"
    [ ! -e "$d/duplicate.biface" ] && [ ! -e "$d/duplicate.bproof" ] || exit 1
    reject 4 audit "$d/duplicate"
    cmp "$d/duplicate.err" "$d/blade1.err"
    reject 4 audit --status "$d/duplicate"
    cmp "$d/duplicate.err" "$d/blade1.err"
    reject 4 audit --strict "$d/duplicate" "$d/base" "$d/other"
    cmp "$d/duplicate.err" "$d/blade1.err"
    reject 4 check --std "$d/duplicate" "$d/base" "$d/other"
    cmp "$d/duplicate.err" "$d/blade1.err"
    reject 4 audit --strict --manifest "$d/rows" --all-rows
    cmp "$d/duplicate.err" "$d/blade1.err"

    reject 6 build test/multimodule/bad-return.blade -o "$elf"
    reject 6 build --invariants "$nf/inv-literal.blade" -o "$elf"
    reject 8 build --cache "$d/app" "$d/lib" -o "$elf"
    grep -Fq 'Cyclic module imports' "$d/blade1.err"
    reject 1 build --cache= "$good" -o "$elf"
    reject 1 --cache="$obj" build --cache "$good" -o "$elf"
    reject 8 build --cache="$d/missing" "$good" -o "$elf"
    reject 8 build --cache="$obj" "$d/a/unit" "$d/b/unit" -o "$obj/App.bproof"
    grep -Fq 'Cache path conflicts' "$d/blade1.err"
    cmp "$obj/App.bproof" "$d/a/unit.bproof"
    cp "$d/a/unit" "$d/App.biface"
    reject 8 build --cache="$d" "$d/App.biface" "$d/b/unit" -o "$elf"
    grep -Fq 'Cache path conflicts' "$d/blade1.err"
    cmp "$d/a/unit" "$d/App.biface"
    printf x >>"$obj/Lib.bproof"
    reject 8 build --cache="$obj" "$d/a/unit" "$d/b/unit" -o "$elf"
    cp "$d/b/unit.bproof" "$obj/Lib.bproof"
    reject 8 build "$good" "$ct" -o "$elf"
    reject 12 build "$d/scope" -o "$elf"
    reject 21 build "$d/type" -o "$elf"
    for case in 50:negative 51:missing 52:heap 53:steps 54:cycle 55:stagnant; do
        reject "${case%:*}" build --nonfunc "$nf/${case#*:}.blade" "$nf/lib.blade" -o "$elf"
    done
    cmp test/blade/ct_verify_entry.blade "$good"
done
# Preflight must also allow a successful rebuild over the previous pair.
"$bin/blade_rel" release "$good" "$elf" "$btv"
cmp "$d/blade1.release" "$elf"
cmp "$d/blade1.release.btv" "$btv"
printf 'cli_exit_controls=%d\n' "$controls"
