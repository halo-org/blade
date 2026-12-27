#!/bin/sh
# Check the source boundary separately from the machine image and its result.
set -efu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
private_build "$@"
checks=0 controls=0
check() {
    "$@" || { echo "effect check failed: $*" >&2; exit 1; }
    checks=$((checks+1))
}
reject() {
    want=$1 pattern=$2 rc=0
    shift 2
    rm -f "$d/rejected"
    "$cc" "$@" >"$d/out" 2>"$d/err" || rc=$?
    code=$(printf '%02d' "$want") || exit $?
    if [ "$rc" != "$want" ] || [ -e "$d/rejected" ] || ! grep -Fq "$pattern" "$d/err" ||
       ! grep -Fq "error[E0$code]:" "$d/err"; then
        cat "$d/err" >&2
        echo "expected $want ($pattern), got $rc: $*" >&2
        exit 1
    fi
    controls=$((controls+1))
}
reject_vc() {
    pattern=$1 rc=0
    shift
    rm -f "$d/rejected"
    "$cc" "$@" >"$d/out" 2>"$d/err" || rc=$?
    if [ "$rc" != 6 ] || [ -e "$d/rejected" ] || ! grep -Fq "Unproved VC: $pattern" "$d/err"; then
        cat "$d/err" >&2
        echo "expected unproved $pattern, got $rc: $*" >&2
        exit 1
    fi
    controls=$((controls+1))
}
change() (
    n=0
    while IFS= read -r line; do
        case $line in
            *"$1"*) line=${line%%"$1"*}$2${line#*"$1"}; n=$((n+1)) ;;
        esac
        printf '%s\n' "$line"
    done
    [ "$n" = 1 ] || { echo "expected one match for $1" >&2; exit 1; }
)
execute() {
    code=0
    verify_both 0 "$d/image"
    "$d/image" >"$d/out" || code=$?
    check test "$code" = "$1"
    check test ! -s "$d/out"
}
# check invokes this function in an OR-list, which disables errexit even in
# the subshell. A stale image must never rescue a failed compile or audit.
positive() (
    answer=$1; shift
    for tier in --mode=dev --mode=release build; do
        "$bin/blade1" "$tier" --invariants --nonfunc "$@" -o "$d/peer" || exit $?
        "$cc" "$tier" --nonfunc --invariants "$@" -o "$d/image" || exit $?
        cmp "$d/peer" "$d/image" || exit $?
        verify_both 0 "$d/image" || exit $?
        code=0
        "$d/image" >"$d/out" || code=$?
        [ "$code" = "$answer" ] || exit 1
        [ ! -s "$d/out" ] || exit 1
    done
)
for name in services app io probe forward ct wire alias loanentry charge abort nested contract lengths stateless console portable transport; do
    f=test/effects/$name.blade
    cp "$f" "$d/$name.blade"
    for compiler in "$cc" "$bin/blade1"; do
        "$compiler" fmt "$f" >"$d/fmt" || exit $?
        check cmp "$f" "$d/fmt"
    done
    check "$cc" core "$f"
done
svc=$d/services.blade app=$d/app.blade io=$d/io.blade probe=$d/probe.blade
fast=$d/forward.blade ct=$d/ct.blade bad=$d/bad.blade
# Handler methods and functions share a final expression, not nested blocks.
method_tail() {
    change "(return $2)" "$2" <"$d/$1.blade" >"$d/tail"
    "$cc" fmt "$d/tail" >"$d/fmt"
    check cmp "$d/fmt" "$d/tail"
    for tier in --mode=dev --mode=release --mode=trace build; do
        fresh_build "$d/explicit" "$cc" "$tier" --nonfunc --invariants "$d/$1.blade"
        fresh_build "$d/image" "$cc" "$tier" --nonfunc --invariants "$d/tail"
        check cmp "$d/explicit" "$d/image"
    done
    execute "$3"
}
# An empty unit method still leaves the handler state untouched.
change '(set! s.flag 1)' '' <"$d/loanentry.blade" >"$d/idle"
change '(return unit)' '' <"$d/idle" >"$bad"
check positive 1 "$bad"
method_tail abort unit 0
method_tail nested 2 0
method_tail forward '(id v)' 17
change '(id v)' 'true' <"$d/tail" >"$bad"
reject 21 "expected 'u64', found 'bool'" build "$bad" -o "$d/rejected"
check grep -Fq "$bad:30:17" "$d/err"
change '(id v)' '(when true (body v)) v' <"$d/tail" >"$bad"
reject 3 'expected a statement' build "$bad" -o "$d/rejected"
check grep -Fq "$bad:30:34" "$d/err"
method_tail contract '(+ x 1)' 0
"$cc" audit --strict "$d/contract.blade" >"$d/explicit-audit"
"$cc" audit --strict "$d/tail" >"$d/tail-audit"
check cmp "$d/explicit-audit" "$d/tail-audit"
change '(+ x 1)' '(+ x 2)' <"$d/tail" >"$bad"
reject_vc 'ensures advance' build "$bad" -o "$d/rejected"
check positive 17 "$fast"
check positive 0 "$ct"
check positive 0 "$svc" "$io" "$probe"
check "$cc" check "$probe" "$io" "$svc"
"$cc" audit "$svc" "$app" >"$d/view"
check grep -Fxq 'open App.app' "$d/view"
check grep -Fq '(uses Console Clock Log)' "$d/view"
check grep -Fxq '(effect Clock (op tick (params) u32))' "$d/view"
"$cc" audit "$svc" "$io" "$probe" >"$d/view"
check grep -Fxq 'pure Services' "$d/view"
check grep -Fxq 'pure IoBoundary IoBoundary.request IoBoundary.closed IoBoundary.send' "$d/view"
check grep -Fxq 'trust IoBoundary' "$d/view"
for event in miss hit; do
    "$cc" build --cache "$svc" "$io" "$probe" -o "$d/image" 2>"$d/log"
    check expect_output 3 grep -c "^cache $event:" "$d/log"
    execute 0
done
cp "$io" "$d/good"
change '(^ x 1)' '(^ x (u32 1))' <"$d/good" >"$io"
"$cc" build --cache "$svc" "$io" "$probe" -o "$d/image" 2>"$d/log"
check expect_output 3 grep -c '^cache miss:' "$d/log"
execute 0
cp "$d/good" "$io"
change '(export closed)' '(export closed request)' <"$io" >"$bad"
reject 56 'pure: IoBoundary.request: open effect' check "$svc" "$bad"
change '(uses Console)' '' <"$app" >"$bad"
reject 4 "unhandled effect 'Console'" check "$svc" "$bad"
change '(uses Console Clock Log)' '(uses Clock Log)' <"$app" >"$bad"
reject 4 "unhandled effect 'Console'" audit "$svc" "$bad"
change '(uses Read)' '(uses Other)' <"$fast" >"$bad"
reject 4 'unknown effect' build "$bad" -o "$d/rejected"
change '(uses Read)' '(uses Read Read)' <"$fast" >"$bad"
reject 4 'duplicate effect' check "$bad"
change '(with Read' '(with Read (op readone (params (v u64)) u64 (body (return v)))' <"$fast" >"$bad"
reject 4 'duplicate operation' check "$bad"
change '(effect Read' '(effect Read (op flush (params) unit)' <"$fast" >"$bad"
reject 4 'missing operation' check "$bad"
change '(op readone (params (v u64)) u64))' '(op readone (params (x u64)) u64))' <"$fast" >"$bad"
reject 4 'operation signature mismatch' build "$bad" -o "$d/rejected"
# An enum is not its scalar representation, even when the ABI matches.
cat >"$bad" <<'BLADE'
(module Tag (export main) (import)
  (enum TagId u32 (T 1))
  (effect Pick (op tag-id (params) TagId))
  (fn main (params) u64 (bounds (stack 512) (steps 1024))
    (body (return (u64 (handle (Pick.tag-id) (with Pick
      (op tag-id (params) u32 (body (return 1))))))))))
BLADE
reject 4 'operation signature mismatch' check "$bad"
# Do not satisfy an imported requirement with a same-spelled local declaration.
cat >"$bad" <<'BLADE'
(module Local (export) (import App Services)
  (effect Console (op send (params (x u32)) u32))
  (fn wrap (params) u32 (uses Console Clock Log) (bounds (stack 256) (steps 1024))
    (body (return (app)))))
BLADE
reject 4 "unhandled effect 'Console'" check "$svc" "$app" "$bad"
change '(return (id v))' '(escape v)' <"$fast" >"$bad"
check positive 17 "$bad"
change '(return (id v))' '(escape true)' <"$fast" >"$bad"
reject 4 'escape type differs' check "$bad"
change '(return (mix x))' '(escape x)' <"$ct" >"$bad"
reject 4 'escape in constant-time' build "$bad" -o "$d/rejected"
# Abort past ignored calls and partially evaluated arguments. The state
# loan ends on both paths, but mutations before the exit persist.
check positive 0 "$d/abort.blade"
check positive 0 "$d/nested.blade"
change '(set! s.ticks count)' '(set! s.ticks 5)' <"$d/abort.blade" >"$bad"
reject_vc 'struct invariant' build "$bad" -o "$d/rejected"
change '(escape 40)' '(escape s)' <"$d/abort.blade" >"$bad"
reject 4 'escape type differs' check "$bad"
# Even an uncalled arm must type-check.
change '(return (id v))' '(when false (body (escape unit))) (return v)' <"$fast" >"$bad"
reject 4 'escape type differs' check "$bad"
for fn in add inner middle drive main; do
    lower_bound "$fn" steps <"$d/abort.blade" >"$d/steps"
    lower_bound "$fn" stack <"$d/abort.blade" >"$d/stack"
    for tier in --mode=dev --mode=release; do
        reject 53 "steps budget: $fn" "$tier" --nonfunc "$d/steps" -o "$d/rejected"
        "$cc" "$tier" --nonfunc "$d/stack" -o "$d/short"
        verify_both 8 "$d/short" 2>"$d/log"
    done
    reject 8 'declared stack bound exceeded' build --nonfunc "$d/stack" -o "$d/rejected"
done
change '(op readone (params (v u64)) u64))' '(op readone (params (v u64)) u64 (spec (ensures (== result v)))))' <"$fast" >"$bad"
# A forwarder with an obligation still needs a checked method.
check positive 17 "$bad"
contract=$d/contract.blade
check positive 0 "$contract"
check positive 0 "$d/lengths.blade"
for pair in 'contract Proof.Step.advance' 'lengths ProofLen.Inspect.measure'; do
    set -- "${pair% *}" "${pair#* }"
    "$cc" audit --strict "$d/$1.blade" >"$d/status"
    check grep -Fxq "export op $2 handlers=1 calls=1 normal_exits=1" "$d/status"
    check grep -Fq 'requires [proved]' "$d/status"
    check grep -Fq 'ensures [proved]' "$d/status"
    check grep -Fq 'unproved_clauses=0' "$d/status"
done
change '(Step.advance v)' '(Step.advance 11)' <"$contract" >"$bad"
reject_vc 'requires task' check "$bad"
change '(task 10)' '(task 11)' <"$contract" >"$bad"
reject_vc 'requires main' build "$bad" -o "$d/rejected"
change '(+ x 1)' '(+ x 2)' <"$contract" >"$bad"
reject_vc 'ensures advance' build "$bad" -o "$d/rejected"
change '(<= x 10)' '(<= x 10) (> x 10)' <"$contract" >"$bad"
reject_vc 'requires advance' check "$bad"
change '(<= x 10)' '(<= missing 10)' <"$contract" >"$bad"
reject 4 'unknown operation contract operand' check "$bad"
change '(<= x 10)' '(<= result 10)' <"$contract" >"$bad"
reject 4 'precondition cannot mention result' check "$bad"
change '(<= x 10)' '(trusted x)' <"$contract" >"$bad"
reject 4 'unsupported operation contract' check "$bad"
change '(== result (len s))' '(== result result)' <"$d/lengths.blade" >"$bad"
reject 4 'vacuous operation contract' check "$bad"
change '"abcd"' '"abcde"' <"$d/lengths.blade" >"$bad"
reject_vc 'requires main' check "$bad"
change '(return (len s))' '' <"$d/lengths.blade" >"$bad"
reject_vc 'ensures measure' check "$bad"
# Neither a declaration alone nor an abort-only implementation establishes
# an operation's successful return contract. Escapes do not inherit it.
cat >"$d/only" <<'BLADE'
(module Stop (export Fail main) (import)
  (effect Fail (op stop (params (n u32)) u32
    (spec (requires (< n 2)) (ensures (== result 0)))))
  (fn main (params) u64 (bounds (stack 512) (steps 1024))
    (spec (ensures (== result 0)))
    (body (let r (handle (Fail.stop 1) (with Fail (op stop (params (n u32)) u32
      (body (escape 9)))))) (assert (== r 9)) (return 0))))
BLADE
check positive 0 "$d/only"
"$cc" audit --status "$d/only" >"$d/status"
check grep -Fq 'calls=1 normal_exits=0' "$d/status"
check grep -Fq 'ensures [unproved] (== result 0)' "$d/status"
rc=0; "$cc" audit --strict "$d/only" >"$d/status" || rc=$?
check test "$rc" = 6
change '(Fail.stop 1)' '(u32 9)' <"$d/only" >"$bad"
"$cc" audit --status "$bad" >"$d/status"
check grep -Fq 'requires [unproved]' "$d/status"
change '(assert (== r 9)) (return 0)' '(return r)' <"$d/only" >"$bad"
reject_vc 'ensures main' check "$bad"
# An open export still has a contract even when there is no concrete
# handler to verify. An intentionally false postcondition must not vanish
# from strict audits just because every private clause is proved.
change '(ensures (<= result 1))' '(ensures (== result 5))' <examples/wc.blade >"$d/open"
cat >"$d/gaps" <<'BLADE'
(module Gap (export first second) (import Host)
  (fn first (params (v u64)) u64 (uses Console) (bounds (stack 32) (steps 64))
    (spec (requires (< v 100)) (ensures (== result 4) (< result 10))) (body (return 5)))
  (fn second (params) u64 (uses Console) (bounds (stack 32) (steps 64))
    (spec (ensures (== result 8))) (body (return 9)))
  (fn hidden (params) u64 (uses Console) (bounds (stack 32) (steps 64))
    (spec (ensures (== result 8))) (body (return 9))))
BLADE
for compiler in "$bin/blade1" "$cc"; do
    "$compiler" audit "$d/open" src/std/host.blade >"$d/interface"
    check grep -Fxq 'open App.app' "$d/interface"
    "$compiler" audit --status "$d/open" src/std/host.blade >"$d/status"
    check grep -Fxq 'open App.app (not verified)' "$d/status"
    check grep -Fxq '  ensures [unproved] (== result 5)' "$d/status"
    check grep -Fq ' unproved_clauses=1 unproved_export_clauses=1 ' "$d/status"
    rc=0
    "$compiler" audit --strict --std "$d/open" >"$d/strict" || rc=$?
    check test "$rc" = 6
    check cmp "$d/status" "$d/strict"
    "$compiler" audit --status "$d/gaps" src/std/host.blade >"$d/gaps-status"
    check grep -Fxq 'open Gap.first (not verified)' "$d/gaps-status"
    check grep -Fxq 'open Gap.second (not verified)' "$d/gaps-status"
    check grep -Fxq '  requires [unproved] (< v 100)' "$d/gaps-status"
    check grep -Fq ' unproved_clauses=4 unproved_export_clauses=4 ' "$d/gaps-status"
    "$compiler" audit --strict --std=LinuxHost examples/wc.blade >"$d/concrete"
    check grep -Fxq 'export fn App.app' "$d/concrete"
    check grep -Fq ' unproved_export_clauses=0 ' "$d/concrete"
done
reject_vc 'ensures app' audit --strict --std=LinuxHost "$d/open"
# Ghost contracts are part of the cache key, even on a private method.
"$cc" build --cache "$contract" -o "$d/image" 2>"$d/log"
check grep -Fq 'cache miss:' "$d/log"
"$cc" build --cache "$contract" -o "$d/image" 2>"$d/log"
check grep -Fq 'cache hit:' "$d/log"
cp "$contract.bproof" "$d/prior-proof"
change '(<= x 10)' '(<= x 9)' <test/effects/contract.blade >"$contract"
reject_vc 'requires task' build --cache "$contract" -o "$d/rejected"
check cmp "$contract.bproof" "$d/prior-proof"
change '(return (id v))' '(return (Read.readone v))' <"$fast" >"$bad"
reject 4 "unhandled effect 'Read'" check "$bad"
change '(return (id v))' '(return (main))' <"$fast" >"$bad"
reject 4 'effect specialization cycle' build "$bad" -o "$d/rejected"
change '(return (id v))' '(return (argc))' <"$fast" >"$bad"
reject 4 'explicit linux' check "$bad"
change '(return (mix x))' '(return (closed x))' <"$ct" >"$bad"
reject 4 'effect specialization cycle' build "$bad" -o "$d/rejected"
change '(return (^ x 90))' '(when (== x 90) (body (return 0))) (return (^ x 90))' <"$ct" >"$bad"
reject 8 'constant-time' build "$bad" -o "$d/rejected"
for flag in dev release; do
    reject 4 'effects require' "$flag" "$fast" "$d/rejected" "$d/cert"
done
for target in arm64 wasm32; do
    reject 4 'effects require' build "--target=$target" "$fast" -o "$d/rejected"
done
for f in "$fast" "$svc" "$d/tail"; do
    if "$bin/lisp0" boot/boot.lisp "$f" -o "$d/rejected" >"$d/log" 2>&1; then exit 1; fi
    check grep -Fq 'effects require Direct' "$d/log"
    check test ! -e "$d/rejected"
done
# Check both lexical shadowing and forwarding into the surrounding group.
wire=$d/wire.blade state=$d/loanentry.blade alias=$d/alias.blade charge=$d/charge.blade
for order in 'services app wire' 'services wire app' 'app services wire' \
             'app wire services' 'wire services app' 'wire app services'; do
    read -r a b c <<EOF
$order
EOF
    check positive 0 "$d/$a.blade" "$d/$b.blade" "$d/$c.blade"
done
check positive 0 "$state"
check positive 0 "$alias"
check positive 0 "$charge"
"$cc" --mode=trace "$svc" "$app" "$wire" -o "$d/trace"
"$d/trace" 2>"$d/events"
check test ! -s "$d/events"
"$cc" --mode=trace "$ct" -o "$d/trace"
"$d/trace" 2>"$d/events"
check test -s "$d/events"
change '(use (ref t))' '(use (ref s))' <"$alias" >"$bad"
reject 4 'exclusively borrowed' build "$bad" -o "$d/rejected"
change '(state b)' '(state a)' <"$wire" >"$bad"
reject 4 'duplicate handler state' check "$app" "$svc" "$bad"
change '(write s)' '(read s)' <"$state" >"$bad"
reject 4 'writable reference' check "$bad"
change '(state s)' '(state missing)' <"$state" >"$bad"
reject 4 'unknown handler state' check "$bad"
change '(set! s.x v)' '(let leak s) (set! s.x v)' <"$alias" >"$bad"
reject 4 'cannot store' check "$bad"
change '(set! s.x v)' '(set! s.x t.x)' <"$alias" >"$bad"
reject 4 'lexical capture' build "$bad" -o "$d/rejected"
# Invariant failures are VC errors. They preserve a previously published pair.
"$cc" build --invariants --cache "$state" -o "$d/image" 2>"$d/log"
for ext in bproof biface; do cp "$state.$ext" "$d/$ext"; done
cp "$d/image" "$d/prior"
for key in '(set! s.flag 1)' '(State 0)'; do
    case $key in '(State 0)') value='(State 2)' ;; *) value='(set! s.flag 2)' ;; esac
    change "$key" "$value" <test/effects/loanentry.blade >"$state"
    for option in --invariants --nonfunc; do
        rc=0
        "$cc" build --cache "$option" "$state" -o "$d/image" 2>"$d/log" || rc=$?
        check test "$rc" = 6
        check grep -Fq 'Unproved VC: struct invariant' "$d/log"
        check cmp "$d/image" "$d/prior"
        for ext in bproof biface; do check cmp "$state.$ext" "$d/$ext"; done
    done
done
cp test/effects/loanentry.blade "$state"
# Two Tick.add sites, one inside a three-iteration loop. Minima in both
# tiers: run 67 steps, 56 bytes. main 84 steps, 96 bytes including run.
for fn in run main; do
    lower_bound "$fn" steps <"$charge" >"$d/steps"
    lower_bound "$fn" stack <"$charge" >"$d/stack"
    for tier in --mode=dev --mode=release; do
        reject 53 "steps budget: $fn" "$tier" --nonfunc "$d/steps" -o "$d/rejected"
        "$cc" "$tier" --nonfunc "$d/stack" -o "$d/short"
        verify_both 8 "$d/short" 2>"$d/log"
        check grep -Fq 'declared stack bound exceeded' "$d/log"
    done
    reject 8 'declared stack bound exceeded' build --nonfunc "$d/stack" -o "$d/rejected"
done
# An exact tail forward and the sole entry alias must have no machine cost.
cat >"$d/direct" <<'BLADE'
(module Fast (export main) (import)
  (fn id (params (p u64)) u64 (bounds (stack 128) (steps 64)) (body (return p)))
  (fn main (params) u64 (bounds (stack 512) (steps 1024)) (body (return (id 17)))))
BLADE
for mode in build --mode=dev --mode=release; do
    "$cc" "$mode" --nonfunc "$fast" -o "$d/image"
    "$cc" "$mode" --nonfunc "$d/direct" -o "$d/manual"
    check cmp "$d/manual" "$d/image"
    execute 17
done
change '(return (id v))' '(return (id (^ v 1)))' <"$fast" >"$d/nonforward"
check positive 16 "$d/nonforward"
cat >"$d/outbound" <<'BLADE'
(module Out (export main) (import)
  (effect Console (op out (params (s (slice u8))) i64 (uses (read s))))
  (fn run (params) u64 (uses Console) (bounds (stack 512) (steps 1024))
    (body (call Console.out "ok") (return 0)))
  (fn main (params) u64 (uses linux) (bounds (stack 2048) (steps 2048))
    (body (return (handle (run) (with Console (op out (params (s (slice u8))) i64
      (body (return (write 1 s))))))))))
BLADE
cat >"$d/manual-out" <<'BLADE'
(module Out (export main) (import)
  (fn main (params) u64 (uses linux) (bounds (stack 512) (steps 1024))
    (body (call write 1 "ok") (return 0))))
BLADE
"$cc" build --nonfunc "$d/outbound" -o "$d/image"
"$cc" build --nonfunc "$d/manual-out" -o "$d/manual"
check cmp "$d/manual" "$d/image"
verify_both 0 "$d/image"
check expect_output ok "$d/image"
change '(uses linux)' '' <"$d/outbound" >"$bad"
reject 4 'explicit linux' check "$bad"
change '(read s)' '(read missing)' <"$d/outbound" >"$bad"
reject 4 'unknown operation parameter' check "$bad"
change '(read s)' '(read s) (write s)' <"$d/outbound" >"$bad"
reject 4 'duplicate operation access' check "$bad"
cat >"$d/inbound" <<'BLADE'
(module In (export main) (import)
  (effect Console (op in (params (s (mut-slice u8))) i64 (uses (write s))))
  (fn run (params) u64 (uses Console) (bounds (stack 512) (steps 1024))
    (body (var xs (array u8 1)) (let n (Console.in xs)) (return (u64 n))))
  (fn main (params) u64 (uses linux) (bounds (stack 2048) (steps 2048))
    (body (return (handle (run) (with Console (op in (params (s (mut-slice u8))) i64
      (body (return (read 0 s))))))))))
BLADE
cat >"$d/manual-in" <<'BLADE'
(module In (export main) (import)
  (fn main (params) u64 (uses linux) (bounds (stack 512) (steps 1024))
    (body (var xs (array u8 1)) (let n (read 0 xs)) (return (u64 n)))))
BLADE
"$cc" build --nonfunc "$d/inbound" -o "$d/image"
"$cc" build --nonfunc "$d/manual-in" -o "$d/manual"
check cmp "$d/manual" "$d/image"
verify_both 0 "$d/image"
execute 1 <"$d/inbound"
execute 0 </dev/null
# Compatibility includes the public operation; private implementations may differ.
cat >"$d/providers" <<'BLADE'
(module Providers (export) (import)
  (meta rows (row red x86_64-linux dev) (row blue x86_64-linux release))
  (meta source Services "services.blade" true)
  (meta source IoBoundary "io.blade" (mode dev))
  (meta source IoBoundary "other.blade" (mode release))
  (meta source Probe "probe.blade" true))
BLADE
change '(^ x 1)' '(^ x (u32 1))' <"$io" >"$d/other.blade"
check "$cc" check --manifest "$d/providers" --all-rows
"$cc" audit --manifest "$d/providers" --all-rows >"$d/views"
check expect_output 2 grep -c '^pure IoBoundary ' "$d/views"
for row in red blue; do
    mode=build
    if [ "$row" = red ]; then mode=--mode=dev; fi
    "$cc" "$mode" --cache --manifest "$d/providers" --row "$row" -o "$d/image" 2>"$d/log"
    execute 0
done
# The export digest is about the operation type, not private code or costs.
cat >"$d/interfaces" <<'BLADE'
(module Interfaces (export) (import)
  (meta rows (row a x86_64-linux dev) (row b x86_64-linux release))
  (meta source Services "services.blade" (mode dev))
  (meta source Services "second.blade" (mode release)))
BLADE
change '(op send (params (x u32))' '(op send (params (x u64))' <"$svc" >"$d/second.blade"
reject 4 'Incompatible provider exports' check --manifest "$d/interfaces" --all-rows
check "$cc" check --manifest "$d/interfaces" --row a
change '(with Read' '(with Read (op other (params) unit (body (return unit)))' <"$fast" >"$bad"
reject 4 'unknown operation' check "$bad"
change '(with Read' '(with Read (op readone (params (v u64)) u64 (body (return v)))) (with Read' <"$fast" >"$bad"
reject 4 'duplicate handler' check "$bad"
change '(Read.readone 17)' '(Read.readone 1 2)' <"$fast" >"$bad"
reject 4 'operation argument count mismatch' check "$bad"
change '(effect Read' '(effect linux' <"$fast" >"$bad"
reject 4 'built-in capability' check "$bad"
change '(return (id v))' '(return (id v)) (return (argc))' <"$fast" >"$bad"
reject 4 'explicit linux' build "$bad" -o "$d/rejected"
change '(module Out' '(module Out (pure)' <"$d/outbound" >"$d/pure"
reject 56 'pure: Out.' build "$d/pure" -o "$d/rejected"
# CT follows the actual static target, including a materialized method.
change '(return (mix x))' '(let v (mix x)) (return (^ v 0))' <"$ct" >"$d/wrapped"
check positive 0 "$d/wrapped"
first=yes
while IFS= read -r line; do
    case $first:$line in 'yes:    (meta ct true)') first=no; continue ;; esac
    printf '%s\n' "$line"
done <"$ct" >"$bad"
check test "$first" = no
reject 4 'constant-time' build "$bad" -o "$d/rejected"
# Every call to a method pays for its allocation, not merely its declaration.
cat >"$d/heap" <<'BLADE'
(module Alloc (export main) (import)
 (effect Tick (op step (params) unit))
 (fn run (params) u64 (uses Tick) (bounds (stack 2048) (heap 3) (steps 1024))
   (body (for i 0 3 (body (call Tick.step))) (return 0)))
 (fn main (params) u64 (uses linux) (bounds (stack 4096) (heap 3) (steps 2048))
   (body (return (handle (run) (with Tick
     (op step (params) unit (body (let page (mmap 1)) (return unit)))))))))
BLADE
check positive 0 "$d/heap"
change '(stack 2048) (heap 3)' '(stack 2048) (heap 2)' <"$d/heap" >"$bad"
reject 52 'heap budget: run' build --nonfunc "$bad" -o "$d/rejected"
check grep -Fq 'requires at least 3 bytes' "$d/err"
# Closed target modules share the checked concrete graph. No legacy retry.
"$cc" --mode=dev test/arm64/sim.blade -o "$d/sim"
for module in stateless console portable transport; do
    input=$d/$module.blade
    for target in wasm32 arm64; do
        image=$d/$module.$target
        for compiler in "$bin/blade0" "$bin/blade1" "$cc"; do
            "$compiler" build "--target=$target" "$input" -o "$image.test"
            if [ "$compiler" = "$bin/blade0" ]; then cp "$image.test" "$image"; fi
            check cmp "$image" "$image.test"
        done
    done
    "$d/sim" "$d/$module.arm64" "$d/$module.host" >/dev/null
done
# Per definition: abstract live Wasm bytes, real AArch64 frame-chain bytes.
# Every step limit is exact on both targets. Lower a single cap at a time.
for row in 'stateless apply 16 16' 'stateless run 32 48' \
           'console render 40 48' 'console run 52 80' \
           'portable scan 52 80' 'portable parse-digits 76 128' 'portable run 100 192' \
           'transport step 36 64' 'transport wrap 60 144' 'transport run 84 192'; do
    read -r module fn web arm <<EOF
$row
EOF
    input=$d/$module.blade
    lower_bound "$fn" steps <"$input" >"$d/steps"
    for target in wasm32 arm64; do
        peak=$arm
        if [ "$target" = wasm32 ]; then peak=$web; fi
        change "(stack $arm)" "(stack $peak)" <"$input" >"$d/exact"
        "$cc" build "--target=$target" "$d/exact" -o "$d/at-limit"
        check cmp "$d/$module.$target" "$d/at-limit"
        lower_bound "$fn" stack <"$d/exact" >"$d/short"
        reject 8 "target stack peak requires $peak bytes" build "--target=$target" "$d/short" -o "$d/rejected"
        reject 53 "steps budget: $fn" build "--target=$target" "$d/steps" -o "$d/rejected"
    done
done
for target in wasm32 arm64; do
    change '(apply 10)' '(apply 11)' <"$d/stateless.blade" >"$bad"
    reject_vc 'requires run' build "--target=$target" "$bad" -o "$d/rejected"
    change '(+ x 1)' '(+ x 2)' <"$d/stateless.blade" >"$bad"
    reject_vc 'ensures advance' build "--target=$target" "$bad" -o "$d/rejected"
    change '(uses Step)' '(uses Step linux)' <"$d/stateless.blade" >"$bad"
    reject 4 'host capabilities' build "--target=$target" "$bad" -o "$d/rejected"
    change '(meta checked-slices true)' '(meta linear-memory true)' <"$d/console.blade" >"$bad"
    reject 4 'unsupported target metadata' build "--target=$target" "$bad" -o "$d/rejected"
    change '(meta checked-slices true)' '' <"$d/console.blade" >"$bad"
    if [ "$target" = arm64 ]; then
        reject 7 'unsupported ARM64 run signature' build --target=arm64 "$bad" -o "$d/rejected"
    else
        reject 4 'unsupported or invalid wasm32' build --target=wasm32 "$bad" -o "$d/rejected"
    fi
    change '(set! s.seen n)' '(set! s.seen 6)' <"$d/portable.blade" >"$bad"
    reject_vc 'struct invariant digit' build "--target=$target" "$bad" -o "$d/rejected"
    change '(escape 4294967295)' '(escape true)' <"$d/portable.blade" >"$bad"
    reject 4 'escape type differs' build "--target=$target" "$bad" -o "$d/rejected"
done
# Simulator callable mode: six little-endian words followed by the input.
case64() {
    module=$1 text=$2; shift 2
    size=${#text}
    { write_words 32768 "$size" 65536 "$size" 65536 12; printf '%s' "$text"; } >"$d/request"
    "$d/$module.host" <"$d/request" >"$d/actual"
    write_words "$@" >"$d/expected"
    check cmp "$d/expected" "$d/actual"
}
case64 stateless abc 14 0 0 0
sample=$(printf 'A\rB\nX') || exit $?
case64 console "$sample" 5 5 239 88
case64 portable '' 1 0 1 1
case64 portable 12345 12346 5 12346 1
case64 portable 12x45 4294967295 2 4294967295 1
case64 portable x 4294967295 0 4294967295 1
case64 transport '' 44 0 0 0
case64 transport x 51 0 0 0
case64 transport xx 50 0 0 0
case64 transport xxx 40 0 0 0
case64 transport xxxx 24 0 0 0
trap64() {
    rc=0; "$d/$1.host" <"$d/request" >"$d/actual" || rc=$?
    check test "$rc" = "$2"
    check test ! -s "$d/actual"
}
write_words 32768 98305 65536 0 0 0 >"$d/request"; trap64 portable 67
write_words 32768 1 131064 0 0 0 >"$d/request"; trap64 portable 67
# Change the private method's MOV W1,#1 to MOV W1,#2, an invalid tag.
dd if="$d/portable.arm64" of="$d/mov" bs=1 skip=924 count=4 2>/dev/null
write_words $((0x52800021)) >"$d/expected"
check cmp "$d/expected" "$d/mov"
cp "$d/portable.arm64" "$d/tampered"
printf '\101' >"$d/patch" || exit $?
dd if="$d/patch" of="$d/tampered" bs=1 seek=924 conv=notrunc 2>/dev/null
"$d/sim" "$d/tampered" "$d/tampered.host" >/dev/null
{ write_words 32768 1 65536 1 0 0; printf x; } >"$d/request"; trap64 tampered 65
# Optional host validator. The stripped gate has no JS runtime.
if command -v node >/dev/null 2>&1; then
    node - "$d" <<'JS'
const fs = require('fs');
const assert = require('assert').strict;
const load = name => fs.readFileSync(process.argv[2] + '/' + name + '.wasm32');
function instantiate(bytes) {
    assert(WebAssembly.validate(bytes));
    const module = new WebAssembly.Module(bytes);
    assert.deepEqual(WebAssembly.Module.imports(module), []);
    const e = new WebAssembly.Instance(module).exports;
    assert.deepEqual(Object.keys(e), ['memory', 'run']);
    assert.equal(e.memory.buffer.byteLength, 131072);
    return e;
}
const programs = ['stateless', 'console', 'portable', 'transport'].map(n => instantiate(load(n)));
let seed = 73;
const random = n => ((seed = (seed * 1664525 + 1013904223) >>> 0) % n);
const cases = ['', 'x', 'xx', 'xxx', 'xxxx', 'A\rB\nX', '12345', '12x45', '1234x'];
for (let i = 0; i < 256; i++) {
    cases.push(String.fromCharCode(...Array.from({length: random(6)}, () => random(4) ? 48 + random(10) : random(256))));
}
for (const s of cases) {
    const input = [...Buffer.from(s, 'latin1')], n = input.length;
    const out = input.map(x => x === 13 ? 10 : x);
    const prefix = s.match(/^[0-9]*/)[0];
    const result = prefix.length === n ? Number(s) + 1 : 0xffffffff;
    const expected = [[11 + n, 0, 0, 0], [n, n, out.reduce((a,b) => a+b, 0), out[n-1] || 0],
        [result, prefix.length, result, 1], [[44,51,50,40,24,24][n], 0, 0, 0]];
    programs.forEach(({run, memory}, j) => {
        new Uint8Array(memory.buffer).set(input, 32768);
        const actual = [run(32768, n, 65536) >>> 0, ...new Uint32Array(memory.buffer, 65536, 3)];
        assert.deepEqual(actual, expected[j]);
    });
}
const bytes = load('portable');
const offset = bytes.indexOf(Buffer.from([65,127,65,1,15]));
assert(offset >= 0);
bytes[offset+3] = 2;
const invalid = instantiate(bytes);
assert.throws(() => invalid.run(32768,1,65536), WebAssembly.RuntimeError);
assert.throws(() => programs[2].run(32768,98305,65536), WebAssembly.RuntimeError);
assert.throws(() => programs[2].run(32768,1,131064), WebAssembly.RuntimeError);
console.log('effects_v8_runs=' + programs.length * cases.length + ' effects_v8_traps=3');
JS
fi
printf 'effects_checks=%d effects_controls=%d\n' "$checks" "$controls"
