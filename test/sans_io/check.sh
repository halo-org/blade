#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
cc=$bin/blade_rel
[ -x "$cc" ] || ./bootstrap.sh "$bin"
d=$(mktemp -d "$bin/sans.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
checks=0 controls=0
check() {
    "$@" || { printf 'sans-io assertion failed: %s\n' "$*" >&2; exit 1; }
    checks=$((checks+1))
}
reject() {
    reason=$1 rc=0
    shift
    compiler=$cc
    if [ "$1" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$@" >"$d/out" 2>"$d/err" || rc=$?
    if [ "$rc" -ne 56 ] || ! grep -Fq "sans-io: $reason" "$d/err" || [ -e "$d/bad" ]; then
        printf 'expected sans-io rejection (%s), got %s: %s\n' "$reason" "$rc" "$*" >&2
        cat "$d/err" >&2
        exit 1
    fi
    controls=$((controls+1))
}

set -- examples/sans_io/replay.blade examples/sans_io/rpc.blade
./check.sh --built "$bin" "$@" >/dev/null
for mode in --mode=dev build --mode=release; do
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --nonfunc --invariants "$@" -o "$d/plain"
    "$compiler" "$mode" --nonfunc --sans-io Rpc --invariants "$@" -o "$d/test"
    check cmp "$d/plain" "$d/test"
    if [ "$mode" != --mode=release ]; then
        check "$bin/blade1" verify "$d/test"
        check "$cc" verify "$d/test"
    fi
    check "$d/test"
done
"$cc" audit --status --sans-io Replay "$@" >"$d/view"
check grep -Fxq 'sans-io Replay Replay.offered Replay.exchange Replay.reject Replay.main Rpc.advance Rpc.stop Rpc.send Rpc.tick' "$d/view"
reject Missing build --sans-io Missing "$@" -o "$d/bad"
reject trace --mode=trace --sans-io Replay "$@" -o "$d/bad"

# Both the named root and the policy bit distinguish otherwise identical
# native cache entries. A hit must still run the closure walk.
cp "$@" "$d/"
set -- "$d/replay.blade" "$d/rpc.blade"
"$cc" build --cache "$@" -o "$d/plain" 2>"$d/log"
for pair in Rpc:miss Rpc:hit Replay:miss Replay:hit; do
    "$cc" build --cache --sans-io "${pair%:*}" "$@" -o "$d/checked" 2>"$d/log"
    check test "$(grep -c "^cache ${pair#*:}:" "$d/log")" -eq 2
    check cmp "$d/plain" "$d/checked"
done

app=$d/app.blade
probe() {
    cat >"$app" <<BLADE
(module Bad (export main) (import $1)
  $2
  (fn main (params) u64 (uses) (bounds (stack 2048) (steps 8192))
    (spec (ensures (== result 0))) (body $3 (return 0))))
BLADE
}
both() {
    why=$1
    shift
    reject "$why" --mode=dev --sans-io Bad "$app" "$@" -o "$d/bad"
    reject "$why" build --sans-io Bad "$app" "$@" -o "$d/bad"
    reject "$why" audit --sans-io Bad "$app" "$@"
}
# The ordinary VC, cost and native gates accept this declaration. Do not
# execute it. A failed policy check must preserve the prior cache pair.
write='(call write 1 "x")'
probe '' '' "$write"
"$cc" build --nonfunc --cache "$app" -o "$d/unsafe" 2>"$d/log"
check "$cc" verify "$d/unsafe"
"$cc" audit --strict "$app" >"$d/view"
for ext in biface bproof; do cp "$app.$ext" "$d/$ext"; done
reject 'Bad.main: write' build --sans-io Bad --cache --nonfunc "$app" -o "$d/bad"
for ext in biface bproof; do check cmp "$app.$ext" "$d/$ext"; done
both 'Bad.main: write'
probe '' '' "(when false (body $write))"
both 'Bad.main: write'
probe '' "(fn hidden (params) unit (bounds (stack 512) (steps 64)) (body $write (return unit)))" ''
both 'Bad.hidden: write'
probe '' "(fn emit (generic T) (params (x T)) T (uses) (bounds (stack 512) (steps 1024)) (spec (ensures (== result x))) (body $write (return x))) (instance chosen emit u64)" '(call chosen 1)'
both 'Bad.chosen: write'
probe '' '(fn again (params) unit (bounds (stack 64) (steps 64)) (body (call again) (return unit)))' ''
both 'Bad.again: cycle'
for op in read openat close mmap munmap exit-group exit_group argc argv clock_gettime ptr view-as unknown syscall0 syscall1 syscall2 syscall3 syscall4 syscall5 syscall6; do
    probe '' '' "(call $op 0)"
    both "Bad.main: $op"
done
probe '' '(fn poke (params (a (mut-slice u8))) unit (uses (read a)) (bounds (stack 128) (steps 64)) (body (put a 0 1) (return unit)))' ''
both 'Bad.poke: a'
copy='(fn copy (params (a (mut-slice u8)) (b (slice u8))) unit (uses (write a) (read b)) (bounds (stack 128) (steps 64)) (body (put a 0 (at b 0)) (return unit)))'
probe '' "$copy" '(var buf (array u8 8)) (call copy buf buf)'
both 'Bad.main: alias'
probe '' "$copy" '(var buf (array u8 8)) (let alias (window buf 0 8)) (call copy buf alias)'
both 'Bad.main: alias'
probe '' "$copy" '(var a (array u8 8)) (var b (array u8 8)) (put b 0 9) (call copy a b) (assert (== (at a 0) 9))'
"$cc" build --sans-io Bad "$app" -o "$d/disjoint"
check "$d/disjoint"

# Resolution matters: an ordinary pure declaration can shadow a builtin.
probe '' '(fn write (params) u64 (bounds (stack 64) (steps 32)) (body (return 7)))' '(assert (== (write) 7))'
"$cc" build --sans-io Bad "$app" -o "$d/pure"
check "$d/pure"

# Same public operation and contract, different private transitive effect.
probe Port '' '(call submit)'
port=$d/port.blade
provider() {
    cat >"$port" <<BLADE
(module Port (export submit) (import)
  $1
  (fn forward (params) unit $2 (bounds (stack 128) (heap $3) (steps 1024))
    (body $4 (return unit)))
  (fn submit (params) u64 (bounds (stack 512) (steps 2048))
    (spec (ensures (== result 0))) (body (call forward) (return 0))))
BLADE
}
provider '(axiom oracle (depends host))' '' 0 ''
both 'Port.submit: axiom' "$port"
provider '' '(uses (trust oracle))' 0 ''
both 'Port.forward: trust' "$port"
provider '' '' 1 ''
both 'Port.forward: heap' "$port"
provider '' '' 0 '(let bytes (mmap 4096))'
both 'Port.forward: mmap' "$port"
provider '' '' 0 "$write"
both 'Port.forward: write' "$port"
m=$d/platforms.blade
cat >"$m" <<'BLADE'
(module Platforms (export) (import)
  (meta rows (row local x86_64-linux release) (row live x86_64-linux release (flag real)))
  (meta source Bad "app.blade" true)
  (meta source Port "mock.blade" (not (flag real)))
  (meta source Port "port.blade" (flag real)))
BLADE
cp "$port" "$d/live"
provider '' '' 0 ''
cp "$port" "$d/mock.blade"
"$cc" audit --sans-io Bad --manifest "$m" --all-rows >"$d/rows"
check test "$(grep -c '^sans-io Bad Bad.main Port.forward Port.submit$' "$d/rows")" -eq 2
"$cc" build --sans-io Bad --cache --manifest "$m" --row live -o "$d/live-test" 2>"$d/log"
check "$d/live-test"
cp "$d/live" "$port"
reject 'Port.forward: write' build --cache --sans-io Bad --manifest "$m" --row live -o "$d/bad"
reject 'Port.forward: write' audit --sans-io Bad --manifest "$m" --all-rows
"$cc" build --sans-io Bad --manifest "$m" --row local -o "$d/mock"
check "$d/mock"
printf 'sans_io_schedules=87360 sans_io_checks=%d sans_io_controls=%d\n' "$checks" "$controls"
