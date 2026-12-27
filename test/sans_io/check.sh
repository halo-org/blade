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
    "$@" || { printf 'purity assertion failed: %s\n' "$*" >&2; exit 1; }
    checks=$((checks+1))
}
reject() {
    reason=$1 rc=0
    shift
    compiler=$cc
    if [ "$1" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$@" >"$d/out" 2>"$d/err" || rc=$?
    if [ "$rc" -ne 56 ] || ! grep -Fq "pure: $reason" "$d/err" || [ -e "$d/bad" ]; then
        printf 'expected purity rejection (%s), got %s: %s\n' "$reason" "$rc" "$*" >&2
        cat "$d/err" >&2
        exit 1
    fi
    controls=$((controls+1))
}

failure() {
    want=$1 reason=$2 rc=0
    shift 2
    "$cc" "$@" >"$d/out" 2>"$d/err" || rc=$?
    if [ "$rc" -ne "$want" ] || ! grep -Fq "$reason" "$d/err" || [ -e "$d/bad" ]; then
        cat "$d/err" >&2
        printf 'expected status %s (%s), got %s: %s\n' "$want" "$reason" "$rc" "$*" >&2
        exit 1
    fi
    controls=$((controls+1))
}

# Keep input paths fixed while switching the set of marked roots.
select_roots() {
    for module in replay rpc; do
        while IFS= read -r line; do
            case $line in
                '  (pure)') continue ;;
                '(module '*)
                    printf '%s\n' "$line"
                    case $1 in both|"$module") printf '%s\n' '  (pure)' ;; esac
                    continue ;;
            esac
            printf '%s\n' "$line"
        done <"test/integration/sans_io/$module.blade" >"$d/$module.blade"
    done
}
set -- "$d/replay.blade" "$d/rpc.blade"
select_roots both
./check.sh --built "$bin" "$@" >/dev/null
for mode in --mode=dev build --mode=release; do
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    select_roots neither
    "$compiler" "$mode" --nonfunc --invariants "$@" -o "$d/plain"
    select_roots both
    "$compiler" "$mode" --nonfunc --invariants "$@" -o "$d/test"
    check cmp "$d/plain" "$d/test"
    if [ "$mode" != --mode=release ]; then
        check "$bin/blade1" verify "$d/test"
        check "$cc" verify "$d/test"
    fi
    check "$d/test"
done
for option in '' --status --strict; do
    rc=0 want=0
    if [ "$option" = --strict ]; then want=6; fi
    "$cc" audit $option "$@" >"$d/view" || rc=$?
    check test "$rc" -eq "$want"
    check grep -Fxq 'pure Replay Replay.offered Replay.exchange Replay.reject Replay.main Rpc.advance Rpc.stop Rpc.send Rpc.tick' "$d/view"
    check grep -Fxq 'pure Rpc Rpc.advance Rpc.stop Rpc.send Rpc.tick' "$d/view"
    check test "$(grep -c '^pure ' "$d/view")" -eq 2
done
for cmd in build --mode=dev audit check; do
    failure 1 "unknown option '--sans-io'" "$cmd" --sans-io Missing "$d/absent" -o "$d/bad"
done
failure 4 'imported module' check "$d/replay.blade"
reject 'Replay.main: trace' --mode=trace "$@" -o "$d/bad"
select_roots neither
"$cc" build --cache "$@" -o "$d/plain" 2>"$d/log"
for pair in rpc:miss rpc:hit replay:miss replay:hit both:miss both:hit; do
    select_roots "${pair%:*}"
    "$cc" build --cache "$@" -o "$d/checked" 2>"$d/log"
    check test "$(grep -c "^cache ${pair#*:}:" "$d/log")" -eq 2
    check cmp "$d/plain" "$d/checked"
done

app=$d/app.blade
probe() {
    cat >"$app" <<BLADE
(module Bad ${4-(pure)} (export main) (import $1)
  $2
  (fn main (params) u64 (uses) (bounds (stack 2048) (steps 8192))
    (spec (ensures (== result 0))) (body $3 (return 0))))
BLADE
}
both() {
    why=$1
    shift
    reject "$why" --mode=dev "$app" "$@" -o "$d/bad"
    reject "$why" build "$app" "$@" -o "$d/bad"
    reject "$why" audit "$app" "$@"
    reject "$why" check "$app" "$@"
}
# The ordinary VC, cost and native gates accept this declaration. Do not
# execute it. A failed policy check must preserve the prior cache pair.
write='(call write 1 "x")'
probe '' '' "$write" ''
"$cc" build --nonfunc --cache "$app" -o "$d/unsafe" 2>"$d/log"
check "$cc" verify "$d/unsafe"
"$cc" audit --strict "$app" >"$d/view"
for ext in biface bproof; do cp "$app.$ext" "$d/$ext"; done
probe '' '' "$write"
reject 'Bad.main: write' build --cache --nonfunc "$app" -o "$d/bad"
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
"$cc" build "$app" -o "$d/disjoint"
check "$d/disjoint"

# A pure header applies even when the module has no functions.
printf '%s\n' '(module Empty (pure) (export) (import) (meta tag true))' >"$app"
"$cc" audit "$app" >"$d/view"
check grep -Fxq 'pure Empty' "$d/view"
printf '%s\n' '(module Empty (pure) (export) (import) (axiom oracle true))' >"$app"
reject 'Empty: axiom' audit "$app"
for header in '(pure) (pure) (export) (import)' '(pure 1) (export) (import)' \
              '(export) (pure) (import)' '(export) (import) (pure)'; do
    printf '(module Bad %s (meta k 0))\n' "$header" >"$app"
    failure 3 'error[E003]' build "$app" -o "$d/bad"
    failure 3 'error[E003]' core "$app"
done
for uses in '(read a a)' '(read a) (write a)' '(read a ghost)'; do
    probe '' "(fn helper (params (a (slice u8))) unit (uses $uses) (bounds (stack 64) (steps 64)) (body (return unit)))" ''
    reject 'Bad.helper:' check "$app"
done
probe '' '(fn open (generic T) (params (x T)) T (bounds (stack 64) (steps 64)) (body (return x)))' ''
reject 'Bad.open: template' audit "$app"
probe '' '(fn traced (params) unit (meta ct true) (bounds (stack 64) (steps 64)) (body (return unit)))' ''
reject 'Bad.traced: trace' --mode=trace "$app" -o "$d/bad"
printf '(module Lib (pure) (export copy) (import) %s)\n' "$copy" >"$d/lib"
probe Lib '' '(var buf (array u8 8)) (let alias (window buf 0 8)) (call copy alias buf)' ''
reject 'Bad.main: alias' build "$app" "$d/lib" -o "$d/bad"
probe Lib '' '(var buf (array u8 8)) (let alias (view-as u8 buf)) (call copy buf alias)' ''
reject 'Bad.main: alias' check "$app" "$d/lib"
probe Lib '' '(var buf (array u8 8)) (call copy buf (select true "a" "b"))' ''
check "$cc" check "$app" "$d/lib"
probe Lib '' '(var buf (array u8 8)) (let alias (select true buf buf)) (call copy buf alias)' ''
reject 'Bad.main: select' audit "$app" "$d/lib"
probe Lib '' '(var a (array u8 8)) (var b (array u8 8)) (call copy a b)' ''
"$cc" --mode=trace "$app" "$d/lib" -o "$d/trace"
check test -s "$d/trace"
# Resolution matters: an ordinary pure declaration can shadow a builtin.
probe '' '(fn write (params) u64 (bounds (stack 64) (steps 32)) (body (return 7)))' '(assert (== (write) 7))'
"$cc" build "$app" -o "$d/pure"
check "$d/pure"

# Same public operation and contract, different private transitive effect.
probe Port '' '(call submit)'
port=$d/port.blade
provider() {
    cat >"$port" <<BLADE
(module Port ${5-} (export submit) (import)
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
provider '' '' 0 '' '(pure)'
failure 4 'Incompatible provider exports' check --manifest "$m" --all-rows
cp "$d/mock.blade" "$port"
"$cc" audit --manifest "$m" --all-rows >"$d/rows"
check test "$(grep -c '^pure Bad Bad.main Port.forward Port.submit$' "$d/rows")" -eq 2
"$cc" build --cache --manifest "$m" --row live -o "$d/live-test" 2>"$d/log"
check "$d/live-test"
cp "$d/live" "$port"
reject 'Port.forward: write' build --cache --manifest "$m" --row live -o "$d/bad"
reject 'Port.forward: write' audit --manifest "$m" --all-rows
"$cc" build --manifest "$m" --row local -o "$d/mock"
check "$d/mock"
printf '%s\n' '(module Bad (pure) (export) (import) (meta rows true))' >"$m"
failure 4 'manifest cannot declare' audit --manifest "$m" --all-rows
printf 'sans_io_schedules=87360 sans_io_checks=%d sans_io_controls=%d\n' "$checks" "$controls"
