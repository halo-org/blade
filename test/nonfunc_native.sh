#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/.." ;; *) cd .. ;; esac
. ./test/blade/check_common.sh
bin=${1:-build/bootstrap}
fixtures=test/blade/nonfunc
syscalls=test/blade/nonfunc_syscalls.blade
uring=src/std/system/io_uring.blade
check_workspace "${TMPDIR:-/tmp}/blade-nonfunc.XXXXXXXX"
tmp=$d

# A failure on the left of && does not trigger set -e. Test the status
# explicitly, including recompiles where an older output must survive.
expect_failure() {
    label=$1 expected=$2
    shift 2
    status=0
    "$compiler" "$@" 2>"$tmp/err" || status=$?
    IFS= read -r message <"$tmp/err" || message=missing
    if [ "$status" != "$expected" ]; then
        printf '%s %s: expected %s, got %s: %s\n' "$mode" "$label" "$expected" "$status" "$message" >&2
        exit 1
    fi
}

reject_new() {
    expect_failure "$@" -o "$tmp/rejected"
    if ! no_output "$tmp/rejected"; then
        printf '%s %s: rejected build published output\n' "$mode" "$1" >&2
        exit 1
    fi
}

reject() {
    reject_new "$1" "$2" "--mode=$mode" --nonfunc "${4:-$fixtures/$1.blade}" "$fixtures/lib.blade"
    case $message in
        "$3: "?*) ;;
        *) printf '%s: wrong diagnostic: %s\n' "$1" "$message" >&2; exit 1 ;;
    esac
    count=$((count+1))
}

# A local axiom can agree with a bogus arity. Compile these probes but
# never execute them or require host support for the syscalls.
raw_probe() {
    cat >"$tmp/probe.blade" <<END
(module Probe (export main) (import)
  (axiom raw (nr $1) (args $2))
  (fn main (params) u64 (uses linux (syscall raw))
    (bounds (stack 128) (heap $3) (steps ${5:-128}))
    (body (call $4) (return 0))))
END
}

emit() {
    dest=$1; shift
    fresh_build "$tmp/$dest" "$compiler" "--mode=$mode" "$@"
}
accept_raw() {
    emit strict --nonfunc "$1"
    emit plain "$1"
    cmp "$tmp/strict" "$tmp/plain"
    checks=$((checks+1))
}

reject_raw() {
    emit probe "$tmp/probe.blade"
    reject "$1" 52 'heap budget' "$tmp/probe.blade"
}

# The charge at a call uses the declared ceiling. The tighter inferred
# column substitutes the verified body totals through the same edges.
charge() {
    cat >"$tmp/cost" <<BLADE
(module Demo (export main) (import)
  (fn main (params) u64 (uses linux)
    (bounds (stack $1) (heap $2) (steps $3))
    (body (for i 0 2 (body (for j 0 3 (body (call take))))) (call once) (return 0)))
  (fn once (params) u64
    (bounds (stack 128) (steps 42))
    (body (return 0)))
  (fn take (params) u64 (uses linux)
    (bounds (stack 128) (heap 16) (steps 16))
    (body (return (len (mmap 12))))))
BLADE
}

cost_error() {
    rc=$1; shift
    expect_failure cost "$rc" cost "$@" >"$tmp/out"
    [ ! -s "$tmp/out" ]
    reject_new cost "$rc" build --nonfunc "$@"
    checks=$((checks+2))
}

# Keep the original bodies and guards. The only erased lines are complete
# resource clauses in these canonical fixtures.
infer() {
    while IFS= read -r line; do
        case $line in '    (bounds '*) continue ;; esac
        echo "$line"
    done <"$1" >"$tmp/auto"
}

checks=0
for f in "$syscalls" "$fixtures"/*.blade; do
    "$bin/blade_rel" fmt "$f" >"$tmp/canonical"
    cmp "$f" "$tmp/canonical"
    checks=$((checks + 1))
done

for mode in dev release; do
    compiler=$bin/blade1
    if [ "$mode" = release ]; then compiler=$bin/blade_rel; fi
    charge 64 96 210
    "$compiler" cost "$tmp/cost" >"$tmp/rows.$mode"
    no_output "$tmp/cost.bproof"
    no_output "$tmp/cost.biface"
    IFS= read -r row <"$tmp/rows.$mode"
    [ "$row" = '(cost Demo.main (frame 1) (stack (bound 64) (peak 64) (spare 0) (via Demo.take (frame 3))) (heap (bound 96) (charged 96) (inferred 72) (spare 0) (via Demo.take (frame 3) (repeat 6) (at 164))) (steps (bound 210) (charged 210) (inferred 105) (spare 0) (via Demo.take (frame 3) (repeat 6) (at 164))) (loop (at 130) (trips 2) (repeat 2)) (loop (at 147) (trips 3) (repeat 6)))' ]
    fresh_build "$tmp/exact" "$compiler" build --nonfunc "$tmp/cost"
    "$compiler" verify "$tmp/exact"
    expect_failure cost 1 cost "$tmp/cost" -o "$tmp/not-an-image"
    no_output "$tmp/not-an-image"
    expect_failure cost 1 cost --cache "$tmp/cost"
    infer "$tmp/cost"
    "$compiler" cost "$tmp/auto" >"$tmp/inferred"
    grep -Fq '(stack (bound inferred) (peak 64)' "$tmp/inferred"
    grep -Fq '(heap (bound inferred) (charged 72) (inferred 72)' "$tmp/inferred"
    grep -Fq '(steps (bound inferred) (charged 105) (inferred 105)' "$tmp/inferred"
    fresh_build "$tmp/strict-auto" "$compiler" build --nonfunc "$tmp/auto"
    fresh_build "$tmp/built-auto" "$compiler" build "$tmp/auto"
    cmp "$tmp/strict-auto" "$tmp/built-auto"
    "$compiler" verify "$tmp/built-auto"
    emit raw-auto "$tmp/auto"
    "$compiler" verify "$tmp/raw-auto"
    # Three fixed-size seal rows plus trailer. Lower main's sealed peak by one.
    size=$(wc -c <"$tmp/built-auto")
    patch_bytes "$tmp/built-auto" "$((size-56))" '?'
    expect_failure stack 8 verify "$tmp/built-auto"
    grep -Fq 'declared stack bound exceeded' "$tmp/err"
    expect_failure certificate 4 "$mode" "$tmp/auto" "$tmp/unavailable" "$tmp/cert"
    no_output "$tmp/unavailable"
    no_output "$tmp/cert"
    for target in arm64 wasm32; do
        reject_new explicit 4 build "--target=$target" "$tmp/auto"
        grep -Fq 'requires explicit' "$tmp/err"
    done
    checks=$((checks+10))

    infer "$fixtures/cycle.blade"; cost_error 54 "$tmp/auto"
    infer "$fixtures/missing.blade"; cost_error 51 "$tmp/auto"
    reject_new missing 51 build "$tmp/auto"
    infer test/effects/abort.blade
    "$compiler" cost "$tmp/auto" >"$tmp/inferred"
    grep -Fq '(cost Early.check (frame ' "$tmp/inferred"
    fresh_build "$tmp/effects-auto" "$compiler" build "$tmp/auto"
    "$tmp/effects-auto"
    cat >"$tmp/auto" <<'BLADE'
(module Rec (export main) (import)
  (fn id (generic T) (params (x T)) T (body (return x)))
  (instance copy id u64)
  (fn down (params (n u8)) u64 (meta stack-fuel 3) (proof (decreases n))
    (body (when (== n 0) (body (return 0))) (return (down (- n 1)))))
  (fn main (params) u64 (body (return (copy (down 3))))))
BLADE
    "$compiler" cost "$tmp/auto" >"$tmp/inferred"
    grep -Fq '(depth 256)' "$tmp/inferred"
    grep -Fq '(cost Rec.copy ' "$tmp/inferred"
    echo '(module P (export) (import) (meta rows (row run x86_64-linux release)) (meta source Rec "auto" true))' >"$tmp/rows"
    "$compiler" cost --manifest "$tmp/rows" --row run >"$tmp/selected"
    cmp "$tmp/inferred" "$tmp/selected"
    fresh_build "$tmp/rec" "$compiler" build --cache="$tmp" "$tmp/auto" 2>"$tmp/cache-log"
    fresh_build "$tmp/warm" "$compiler" build --cache="$tmp" "$tmp/auto" 2>"$tmp/cache-log"
    cmp "$tmp/rec" "$tmp/warm"
    "$compiler" verify "$tmp/warm"
    "$tmp/warm"
    checks=$((checks+9))
    charge 63 96 210; cost_error 8 "$tmp/cost"
    charge 64 95 210; cost_error 52 "$tmp/cost"
    charge 64 96 209; cost_error 53 "$tmp/cost"
    cost_error 51 "$fixtures/missing.blade" "$fixtures/lib.blade"
    cost_error 52 "$fixtures/unknown-syscall.blade" "$fixtures/lib.blade"
    cost_error 53 "$fixtures/overflow.blade" "$fixtures/lib.blade"
    cost_error 54 "$fixtures/cycle.blade"
    cost_error 8 "$fixtures/good.blade" "$fixtures/lib.blade"
    checks=$((checks+4))

    set -- "$fixtures/good.blade" "$fixtures/lib.blade"
    emit good --nonfunc "$@"
    "$tmp/good"
    fresh_build "$tmp/reordered" "$compiler" --nonfunc "--mode=$mode" "$@"
    cmp "$tmp/good" "$tmp/reordered"
    emit plain "$@"
    cmp "$tmp/good" "$tmp/plain"
    emit guarded --nonfunc "$fixtures/guarded-for.blade" "$fixtures/lib.blade"
    "$tmp/guarded"
    checks=$((checks+1))
    # Test the named module outside the glob so a missing file cannot pass.
    # Reach io_uring_setup, not an earlier loop or a later unmap.
    reject_new "$uring" 52 --nonfunc "--mode=$mode" "$uring" "$fixtures/entry.blade"
    if [ "$message" != 'heap budget: syscall2' ] ||
        ! grep -Fq 'error[E052]:' "$tmp/err" || ! grep -Fq '(syscall2 425 ' "$tmp/err"; then
        printf '%s %s: expected heap rejection at io_uring_setup\n' "$mode" "$uring" >&2
        cat "$tmp/err" >&2
        exit 1
    fi
    checks=$((checks+1))
    # Direct checks every declaration, not just functions reachable from main.
    modules=0
    for module in src/arena.blade src/lex.blade src/parse.blade src/std/*/*.blade; do
        case $module in src/std/entry/*) continue ;; esac
        if [ "$module" = "$uring" ]; then continue; fi
        entry=entry
        set -- "$module"
        case $module in
            src/parse.blade) set -- "$@" src/lex.blade ;;
            src/std/system/reactor.blade) set -- "$@" src/std/encoding/frames.blade ;;
            src/std/collections/sort.blade) entry=sort ;;
            src/std/testing/property.blade)
                set -- "$@" src/std/testing/generators.blade test/property/property.blade
                entry=../std_property ;;
            src/std/system/fd_io.blade|src/std/testing/property_cli.blade) set -- "$@" src/std/encoding/io.blade ;;
            src/std/system/host_linux.blade|src/std/system/host_mem.blade) set -- "$@" src/std/system/host.blade src/std/system/host_data.blade ;;
            src/std/encoding/config.blade) set -- "$@" src/std/encoding/io.blade src/std/encoding/utf8.blade ;;
            src/std/crypto/hmac.blade) set -- "$@" src/std/core/ct.blade src/std/crypto/sha256.blade ;;
            src/std/crypto/hkdf.blade|src/std/crypto/aead_stream.blade)
                set -- "$@" src/std/core/ct.blade src/std/crypto/sha256.blade src/std/crypto/hmac.blade
                if [ "$module" = src/std/crypto/aead_stream.blade ]; then
                    set -- "$@" src/std/crypto/hkdf.blade src/std/crypto/chacha20.blade
                fi ;;
            src/std/crypto/ed25519.blade) set -- "$@" src/std/core/ct.blade src/std/crypto/sha512.blade ;;
            src/std/crypto/kdf.blade)
                set -- "$@" src/std/core/ct.blade src/std/crypto/sha256.blade src/std/crypto/hmac.blade src/std/crypto/sha512.blade ;;
            src/std/encoding/token.blade)
                set -- "$@" src/std/core/ct.blade src/std/crypto/sha512.blade src/std/crypto/ed25519.blade src/std/encoding/encoding.blade ;;
            src/std/encoding/cbor.blade|src/std/encoding/json.blade|src/std/net/websocket.blade)
                set -- "$@" src/std/encoding/utf8.blade ;;
            src/std/crypto/noise.blade)
                set -- "$@" src/std/core/ct.blade src/std/crypto/x25519.blade src/std/crypto/sha256.blade src/std/crypto/hmac.blade src/std/crypto/hkdf.blade src/std/crypto/chacha20.blade ;;
        esac
        fresh_build "$tmp/strict" "$compiler" --nonfunc "--mode=$mode" "$@" "$fixtures/$entry.blade"
        emit control "$@" "$fixtures/$entry.blade"
        cmp "$tmp/strict" "$tmp/control"
        modules=$((modules+1))
        checks=$((checks+1))
        if [ "$entry" = sort ]; then
            "$tmp/strict"
            checks=$((checks+1))
        fi
    done
    set -- src/arena.blade src/lex.blade src/parse.blade
    for module in src/std/*/*.blade; do
        case $module in src/std/entry/*) continue ;; esac
        if [ "$module" != "$uring" ]; then
            set -- "$@" "$module"
        fi
    done
    # Specialize the open Property effect before checking the entire group.
    set -- "$@" test/property/property.blade
    emit frontend --nonfunc "$@" "$fixtures/frontend.blade"
    "$tmp/frontend"
    emit control "$@" "$fixtures/frontend.blade"
    cmp "$tmp/frontend" "$tmp/control"
    checks=$((checks+2))
    # Positivity is mandatory even without --nonfunc. Neither gate may
    # truncate a previously published executable on a failed recompile.
    for case in nested heap; do
        if [ "$case" = nested ]; then
            expect_failure "$case" 50 "--mode=$mode" "$fixtures/$case.blade" -o "$tmp/good"
        else
            expect_failure "$case" 52 "--mode=$mode" --nonfunc "$fixtures/$case.blade" \
                "$fixtures/lib.blade" -o "$tmp/good"
        fi
        cmp "$tmp/good" "$tmp/plain"
    done
    emit claims "$fixtures/claims.blade" src/lex.blade src/parse.blade \
        src/check.blade src/mir.blade src/vcgen.blade src/kernel.blade src/solver.blade
    "$tmp/claims"
    count=0
    for case in negative nested alias inline; do reject "$case" 50 'non-positive recursive type'; done
    for case in missing growing escape shadow wrap mutate-index wrong-rank unguarded guarded-rank; do
        reject "$case" 51 'unproved decreases'
    done
    for case in heap product dynamic guarded-product; do reject "$case" 52 'heap budget'; done
    for case in steps overflow recursion-cost header-call; do reject "$case" 53 'steps budget'; done
    reject cycle 54 'recursive call cycle'
    # Between positivity and preflight c.calls holds one unresolved target
    # per call site. A ready second target can fail even if the first stalls.
    for steps in 12 13; do
        cat >"$tmp/pending.blade" <<END
(module Pending (export main) (import)
  (fn main (params) u64 (bounds (stack 65536) (steps $steps))
    (body (call peer) (call leaf) 0))
  (fn peer (params) u64 (bounds (stack 128) (steps 3)) (body (main)))
  (fn leaf (params) u64 (bounds (stack 128) (steps 6)) (body 0)))
END
        if [ "$steps" = 12 ]; then
            reject pending 53 'steps budget' "$tmp/pending.blade"
            test "$message" = 'steps budget: main'
            grep -Fq 'requires at least 13 steps' "$tmp/err"
        else
            reject pending 54 'recursive call cycle' "$tmp/pending.blade"
            test "$message" = 'recursive call cycle: peer'
        fi
    done
    for case in stagnant overshoot recurse; do reject "$case" 55 'decreases certificate rejected'; done
    # The ordinary verifier deliberately leaves struct clauses as metadata.
    # Require the additional proof gate to reject the intended obligation.
    for bad in "$fixtures"/inv-*.blade; do
        if [ "$bad" = "$fixtures/inv-descriptor.blade" ]; then
            reject_new inv-descriptor 24 "--mode=$mode" "$bad"
            grep -Fq 'error[E024]: cannot rebind a read-only slice parameter' "$tmp/err"
            checks=$((checks+1))
        else
            emit plain "$bad"
        fi
        name=${bad##*/}
        reject "${name%.blade}" 6 'Unproved VC'
        case $message in
            'Unproved VC: struct invariant '*) ;;
            *) printf 'wrong invariant diagnostic: %s\n' "$message" >&2; exit 1 ;;
        esac
        case $name in
            inv-descriptor.blade|inv-mutable-descriptor.blade)
                reject_new "$name" 6 "--mode=$mode" --invariants "$bad"
                grep -Fq 'Unproved VC: struct invariant clear: s' "$tmp/err"
                checks=$((checks+1)) ;;
        esac
    done
    emit structs --nonfunc "$fixtures/structs.blade"
    "$tmp/structs"
    emit arena --invariants "$fixtures/arena.blade" src/arena.blade
    "$tmp/arena"
    emit plain "$fixtures/arena.blade" src/arena.blade
    cmp "$tmp/arena" "$tmp/plain"
    fresh_build "$tmp/reordered" "$compiler" --invariants "--mode=$mode" "$fixtures/arena.blade" src/arena.blade
    cmp "$tmp/reordered" "$tmp/plain"
    checks=$((checks+4))
    # Newer Direct versions resolve declared functions before builtins and
    # support raw syscalls. These examples compile when strict mode is off.
    for case in shadow-call raw-heap unknown-syscall heap-changed heap-inside \
        heap-shadowed heap-short heap-sibling; do
        emit plain "$fixtures/$case.blade"
        reject "$case" 52 'heap budget'
    done
    # Only exact (number, arity) pairs are mapping-free. Try every other
    # arity with the corresponding declaration, so ABI checks alone pass.
    accept_raw "$syscalls"
    for pair in 291:1 48:2 293:2 72:3 53:4 232:4 233:4 44:6 45:6 426:6; do
        nr=${pair%:*}
        args= zeros=
        for n in 1 2 3 4 5 6; do
            args="$args a$n"
            zeros="$zeros 0"
            if [ "$n" != "${pair#*:}" ]; then
                raw_probe "$nr" "$args" 0 "syscall$n $nr$zeros"
                reject_raw "syscall$n $nr"
            fi
        done
    done
    raw_probe 425 'entries params' 0 'syscall2 425 0 0'
    reject_raw io_uring_setup
    # Nonliteral numbers also fail ordinary codegen. Check the strict
    # heap diagnostic independently, before code generation.
    raw_probe 291 flags 0 'syscall1 (argc) 0'
    reject dynamic-syscall 52 'heap budget' "$tmp/probe.blade"
    # No mapping charge does not waive steps or the cost of arguments.
    raw_probe 291 flags 0 'syscall1 291 0' 6
    reject short-steps 53 'steps budget' "$tmp/probe.blade"
    raw_probe 72 'fd cmd arg' 0 'syscall3 72 0 0 (len (mmap 1))'
    reject_raw fcntl-arg
    # The arity-six additions must not hide mmap or its length.
    args='base size prot flags fd off'
    mmap='syscall6 9 0 4096 3 0x22 0xffffffffffffffff 0'
    raw_probe 9 "$args" 4096 "$mmap"
    accept_raw "$tmp/probe.blade"
    raw_probe 9 "$args" 4095 "$mmap"
    reject_raw short-mmap
    raw_probe 9 "$args" 4096 'syscall6 9 0 (argc) 3 0x22 0xffffffffffffffff 0'
    reject_raw dynamic-size
    # Ordinary, strict and cached builds have the same proof stream. Reuse a
    # single module pair in both flag orders, including a warm ordinary build.
    "$compiler" fmt "$fixtures/good.blade" >"$tmp/app.blade"
    "$compiler" fmt "$fixtures/lib.blade" >"$tmp/lib.blade"
    cached() {
        emit replay "$@" "$tmp/app.blade" "$tmp/lib.blade" 2>"$tmp/cache-log"
        cmp "$tmp/good" "$tmp/replay"
        IFS= read -r message <"$tmp/cache-log" || message=missing
        case $message in
            'cache hit: '*) ;;
            *) printf 'expected cache hit, got %s\n' "$message" >&2; exit 1 ;;
        esac
    }
    emit replay --cache "$tmp/app.blade" "$tmp/lib.blade" 2>"$tmp/cache-log"
    cmp "$tmp/good" "$tmp/replay"
    cached --nonfunc --cache
    cached --cache --nonfunc
    cached --cache
    # All three optional flags can precede the command. A fourth cannot.
    fresh_build "$tmp/replay" "$compiler" --cache --invariants --nonfunc "--mode=$mode" "$tmp/app.blade" "$tmp/lib.blade" 2>"$tmp/cache-log"
    cmp "$tmp/good" "$tmp/replay"
    grep '^cache hit: ' "$tmp/cache-log" >/dev/null
    reject_new 'four flags' 1 --cache --invariants --nonfunc --cache "--mode=$mode" \
        "$tmp/app.blade" "$tmp/lib.blade"
    checks=$((checks+3))
    reject_new 'duplicate flag' 1 --cache --nonfunc "--mode=$mode" --nonfunc \
        "$tmp/app.blade" "$tmp/lib.blade"
    # A warm proof cache is not permission to bypass the stricter profile.
    "$compiler" fmt "$fixtures/heap.blade" >"$tmp/app.blade"
    emit plain --cache "$tmp/app.blade" "$tmp/lib.blade" 2>"$tmp/cache-log"
    reject_new 'cached heap' 52 "--mode=$mode" --cache --nonfunc "$tmp/app.blade" "$tmp/lib.blade"
    # An ordinary proof record never substitutes for a preservation proof.
    cp "$fixtures/inv-alias.blade" "$tmp/app.blade"
    emit plain --cache "$tmp/app.blade" 2>"$tmp/cache-log"
    reject_new 'cached invariant' 6 "--mode=$mode" --cache --invariants "$tmp/app.blade"
    grep 'Unproved VC: struct invariant bad:' "$tmp/err" >/dev/null
    checks=$((checks+1))
    # Count rejections, native program exits, byte comparisons, cache hits
    # and the warm-cache rejection (not compilation or timing samples).
    checks=$((checks + count + 2 + 4 + 4 + 3 + 2))
    printf '%s: %s strict modules, 7 native programs, 4 rank claims, %s rejected modules\n' \
        "$mode" "$modules" "$count"
done

cmp "$tmp/rows.dev" "$tmp/rows.release"
checks=$((checks+1))

# Exercise the audited profile independently of raw Release. This checks
# command selection as well as the strict front end and sort declarations.
fresh_build "$tmp/audited" "$bin/blade_rel" --nonfunc build src/arena.blade src/lex.blade src/parse.blade \
    src/std/collections/sort.blade "$fixtures/frontend.blade"
"$bin/blade_rel" verify "$tmp/audited"
"$tmp/audited"
checks=$((checks+2))
printf 'nonfunc_checks=%s\n' "$checks"
