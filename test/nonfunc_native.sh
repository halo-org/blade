#!/bin/sh
set -eu
case $0 in */*) cd "${0%/*}/.." ;; esac
bin=${1:-build/bootstrap}
fixtures=test/blade/nonfunc
syscalls=test/blade/nonfunc_syscalls.blade
tmp=$(mktemp -d "${TMPDIR:-/tmp}/blade-nonfunc.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT

reject() {
    status=0
    "$compiler" "--mode=$mode" --nonfunc "${4:-$fixtures/$1.blade}" "$fixtures/lib.blade" \
        -o "$tmp/rejected" 2>"$tmp/err" || status=$?
    IFS= read -r message <"$tmp/err" || message=missing
    if [ "$status" != "$2" ] || [ -f "$tmp/rejected" ]; then
        printf '%s: expected %s, got %s: %s\n' "$1" "$2" "$status" "$message" >&2
        exit 1
    fi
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

accept_raw() {
    "$compiler" "--mode=$mode" --nonfunc "$1" -o "$tmp/strict"
    "$compiler" "--mode=$mode" "$1" -o "$tmp/plain"
    cmp "$tmp/strict" "$tmp/plain"
    checks=$((checks+1))
}

reject_raw() {
    "$compiler" "--mode=$mode" "$tmp/probe.blade" -o "$tmp/probe"
    reject "$1" 52 'heap budget' "$tmp/probe.blade"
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
    "$compiler" "--mode=$mode" --nonfunc "$fixtures/good.blade" "$fixtures/lib.blade" -o "$tmp/good"
    "$tmp/good"
    "$compiler" --nonfunc "--mode=$mode" "$fixtures/good.blade" "$fixtures/lib.blade" -o "$tmp/reordered"
    cmp "$tmp/good" "$tmp/reordered"
    "$compiler" "--mode=$mode" "$fixtures/good.blade" "$fixtures/lib.blade" -o "$tmp/plain"
    cmp "$tmp/good" "$tmp/plain"
    "$compiler" "--mode=$mode" --nonfunc "$fixtures/guarded-for.blade" "$fixtures/lib.blade" -o "$tmp/guarded"
    "$tmp/guarded"
    checks=$((checks+1))
    # Direct checks every declaration, not just functions reachable from main.
    modules=0
    for module in src/arena.blade src/lex.blade src/parse.blade src/std/*.blade; do
        if [ "$module" = src/std/io_uring.blade ]; then
            code=0
            "$compiler" --nonfunc "--mode=$mode" "$module" "$fixtures/entry.blade"                 -o "$tmp/rejected" 2>"$tmp/err" || code=$?
            [ "$code" = 52 ] && [ ! -f "$tmp/rejected" ]
            checks=$((checks+1))
            continue
        fi
        entry=entry
        set -- "$module"
        case $module in
            src/parse.blade) set -- "$@" src/lex.blade ;;
            src/std/reactor.blade) set -- "$@" src/std/frames.blade ;;
            src/std/sort.blade) entry=sort ;;
            src/std/config.blade) set -- "$@" src/std/io.blade src/std/utf8.blade ;;
            src/std/hmac.blade) set -- "$@" src/std/ct.blade src/std/sha256.blade ;;
            src/std/hkdf.blade|src/std/aead_stream.blade)
                set -- "$@" src/std/ct.blade src/std/sha256.blade src/std/hmac.blade
                if [ "$module" = src/std/aead_stream.blade ]; then
                    set -- "$@" src/std/hkdf.blade src/std/chacha20.blade
                fi ;;
            src/std/ed25519.blade) set -- "$@" src/std/ct.blade src/std/sha512.blade ;;
            src/std/kdf.blade)
                set -- "$@" src/std/ct.blade src/std/sha256.blade src/std/hmac.blade src/std/sha512.blade ;;
            src/std/token.blade)
                set -- "$@" src/std/ct.blade src/std/sha512.blade src/std/ed25519.blade src/std/encoding.blade ;;
            src/std/cbor.blade|src/std/json.blade|src/std/websocket.blade)
                set -- "$@" src/std/utf8.blade ;;
            src/std/noise.blade)
                set -- "$@" src/std/ct.blade src/std/x25519.blade src/std/sha256.blade src/std/hmac.blade src/std/hkdf.blade src/std/chacha20.blade ;;
        esac
        "$compiler" --nonfunc "--mode=$mode" "$@" "$fixtures/$entry.blade" -o "$tmp/strict"
        "$compiler" "--mode=$mode" "$@" "$fixtures/$entry.blade" -o "$tmp/control"
        cmp "$tmp/strict" "$tmp/control"
        modules=$((modules+1))
        checks=$((checks+1))
        if [ "$entry" = sort ]; then
            "$tmp/strict"
            checks=$((checks+1))
        fi
    done
    set -- src/arena.blade src/lex.blade src/parse.blade
    for module in src/std/*.blade; do
        if [ "$module" != src/std/io_uring.blade ]; then
            set -- "$@" "$module"
        fi
    done
    "$compiler" "--mode=$mode" --nonfunc "$@" "$fixtures/frontend.blade" -o "$tmp/frontend"
    "$tmp/frontend"
    "$compiler" "--mode=$mode" "$@" "$fixtures/frontend.blade" -o "$tmp/control"
    cmp "$tmp/frontend" "$tmp/control"
    checks=$((checks+2))
    # Positivity is mandatory even without --nonfunc. Neither gate may
    # truncate a previously published executable on a failed recompile.
    for case in nested heap; do
        code=0
        if [ "$case" = nested ]; then
            "$compiler" "--mode=$mode" "$fixtures/$case.blade" -o "$tmp/good" 2>"$tmp/err" || code=$?
            [ "$code" = 50 ]
        else
            "$compiler" "--mode=$mode" --nonfunc "$fixtures/$case.blade" "$fixtures/lib.blade" \
                -o "$tmp/good" 2>"$tmp/err" || code=$?
            [ "$code" = 52 ]
        fi
        cmp "$tmp/good" "$tmp/plain"
    done
    "$compiler" "--mode=$mode" "$fixtures/claims.blade" src/lex.blade src/parse.blade \
        src/check.blade src/mir.blade src/vcgen.blade src/kernel.blade src/solver.blade -o "$tmp/claims"
    "$tmp/claims"
    count=0
    for case in negative nested alias inline; do reject "$case" 50 'non-positive recursive type'; done
    for case in missing growing escape shadow wrap mutate-index wrong-rank unguarded guarded-rank; do
        reject "$case" 51 'unproved decreases'
    done
    for case in heap product dynamic guarded-product; do reject "$case" 52 'heap budget'; done
    for case in steps overflow recursion-cost header-call; do reject "$case" 53 'steps budget'; done
    reject cycle 54 'recursive call cycle'
    for case in stagnant overshoot recurse; do reject "$case" 55 'decreases certificate rejected'; done
    # The ordinary verifier deliberately leaves struct clauses as metadata.
    # Require the additional proof gate to reject the intended obligation.
    for bad in "$fixtures"/inv-*.blade; do
        "$compiler" "--mode=$mode" "$bad" -o "$tmp/plain"
        name=${bad##*/}
        reject "${name%.blade}" 6 'Unproved VC'
        case $message in
            'Unproved VC: struct invariant '*) ;;
            *) printf 'wrong invariant diagnostic: %s\n' "$message" >&2; exit 1 ;;
        esac
    done
    "$compiler" "--mode=$mode" --nonfunc "$fixtures/structs.blade" -o "$tmp/structs"
    "$tmp/structs"
    "$compiler" "--mode=$mode" --invariants "$fixtures/arena.blade" src/arena.blade -o "$tmp/arena"
    "$tmp/arena"
    "$compiler" "--mode=$mode" "$fixtures/arena.blade" src/arena.blade -o "$tmp/plain"
    cmp "$tmp/arena" "$tmp/plain"
    "$compiler" --invariants "--mode=$mode" "$fixtures/arena.blade" src/arena.blade -o "$tmp/reordered"
    cmp "$tmp/reordered" "$tmp/plain"
    checks=$((checks+4))
    # Newer Direct versions resolve declared functions before builtins and
    # support raw syscalls. These examples compile when strict mode is off.
    for case in shadow-call raw-heap unknown-syscall heap-changed heap-inside \
        heap-shadowed heap-short heap-sibling; do
        "$compiler" "--mode=$mode" "$fixtures/$case.blade" -o "$tmp/plain"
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
        "$compiler" "--mode=$mode" "$@" "$tmp/app.blade" "$tmp/lib.blade" \
            -o "$tmp/replay" 2>"$tmp/cache-log"
        cmp "$tmp/good" "$tmp/replay"
        IFS= read -r message <"$tmp/cache-log"
        case $message in
            'cache hit: '*) ;;
            *) printf 'expected cache hit, got %s\n' "$message" >&2; exit 1 ;;
        esac
    }
    "$compiler" "--mode=$mode" --cache "$tmp/app.blade" "$tmp/lib.blade" \
        -o "$tmp/replay" 2>"$tmp/cache-log"
    cmp "$tmp/good" "$tmp/replay"
    cached --nonfunc --cache
    cached --cache --nonfunc
    cached --cache
    # All three optional flags can precede the command. A fourth cannot.
    "$compiler" --cache --invariants --nonfunc "--mode=$mode" "$tmp/app.blade" "$tmp/lib.blade" \
        -o "$tmp/replay" 2>"$tmp/cache-log"
    cmp "$tmp/good" "$tmp/replay"
    grep '^cache hit: ' "$tmp/cache-log" >/dev/null
    code=0
    "$compiler" --cache --invariants --nonfunc --cache "--mode=$mode" \
        "$tmp/app.blade" "$tmp/lib.blade" -o "$tmp/rejected" 2>"$tmp/err" || code=$?
    [ "$code" = 1 ] && [ ! -e "$tmp/rejected" ] || exit 1
    checks=$((checks+3))
    code=0
    "$compiler" --cache --nonfunc "--mode=$mode" --nonfunc "$tmp/app.blade" "$tmp/lib.blade" \
        -o "$tmp/rejected" 2>"$tmp/err" || code=$?
    [ "$code" = 1 ] && [ ! -e "$tmp/rejected" ] || exit 1
    # A warm proof cache is not permission to bypass the stricter profile.
    "$compiler" fmt "$fixtures/heap.blade" >"$tmp/app.blade"
    "$compiler" "--mode=$mode" --cache "$tmp/app.blade" "$tmp/lib.blade" \
        -o "$tmp/plain" 2>"$tmp/cache-log"
    code=0
    "$compiler" "--mode=$mode" --cache --nonfunc "$tmp/app.blade" "$tmp/lib.blade" \
        -o "$tmp/rejected" 2>"$tmp/err" || code=$?
    [ "$code" = 52 ] && [ ! -e "$tmp/rejected" ] || exit 1
    # An ordinary proof record never substitutes for a preservation proof.
    cp "$fixtures/inv-alias.blade" "$tmp/app.blade"
    "$compiler" "--mode=$mode" --cache "$tmp/app.blade" -o "$tmp/plain" 2>"$tmp/cache-log"
    code=0
    "$compiler" "--mode=$mode" --cache --invariants "$tmp/app.blade" \
        -o "$tmp/rejected" 2>"$tmp/err" || code=$?
    [ "$code" = 6 ] && [ ! -e "$tmp/rejected" ] || exit 1
    grep 'Unproved VC: struct invariant bad:' "$tmp/err" >/dev/null
    checks=$((checks+1))
    # Count rejections, native program exits, byte comparisons, cache hits
    # and the warm-cache rejection (not compilation or timing samples).
    checks=$((checks + count + 2 + 4 + 4 + 3 + 2))
    printf '%s: %s strict modules, 7 native programs, 4 rank claims, %s rejected modules\n' \
        "$mode" "$modules" "$count"
done

# Exercise the audited profile independently of raw Release. This checks
# command selection as well as the strict front end and sort declarations.
"$bin/blade_rel" --nonfunc build src/arena.blade src/lex.blade src/parse.blade \
    src/std/sort.blade "$fixtures/frontend.blade" -o "$tmp/audited"
"$bin/blade_rel" verify "$tmp/audited"
"$tmp/audited"
checks=$((checks+2))
printf 'nonfunc_checks=%s\n' "$checks"
