#!/bin/sh
# The standalone image uses the exact slot and batch logic from IoUring.
# No kernel setup or syscall axiom is needed to exercise ownership.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
cc=$bin/blade_rel
if [ ! -x "$cc" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/uring.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
lib=src/std/io_uring.blade
suite=test/blade/std_io_uring.blade
./check.sh --built "$bin" "$lib" "$suite" >/dev/null

{
    echo '(module Ownership (export main) (import)'
    copy=no
    while IFS= read -r line; do
        case $line in
            '  (enum UringOp '*) copy=yes ;;
            '  (meta bridge') break ;;
        esac
        if [ "$copy" = yes ]; then printf '%s\n' "$line"; fi
    done <"$lib"
    cat <<'BLADE'
  (fn order (params (rank u64)) unit
    (bounds (stack 2048) (steps 524288))
    (body
      (var l Ledger)
      (var slots (array u64 8))
      (for i 0 8
        (body
          (put slots i i)
          (assert (== (phase (ref l) i) SlotState.Free))
          (call transition (ref l) i SlotState.SubmittedToKernel)))
      (var rest u64 rank)
      (for i 0 8
        (body
          (let left (- 8 i))
          (let ix (% rest left))
          (set! rest (/ rest left))
          (let k (at slots ix))
          (put slots ix (at slots (- left 1)))
          (assert (== (phase (ref l) k) SlotState.SubmittedToKernel))
          (assert (== (complete (ref l) (+ 91 k) 91 8) k))
          (assert (== (phase (ref l) k) SlotState.Completed))))
      (assert (== l.issued 8))
      (assert (== l.reaped 8))
      (for j 0 8 (body (call transition (ref l) j SlotState.Free)))
      (assert (== l.phases 0))
      (return unit)))

  (fn exercise (params) unit
    (uses linux)
    (bounds (stack 4096) (steps 34359738368))
    (body
      (var l Ledger)
      (call transition (ref l) 0 SlotState.SubmittedToKernel)
      (when (== (argc) 2) (body (call transition (ref l) 0 SlotState.SubmittedToKernel)))
      (when (== (argc) 3) (body (call transition (ref l) 0 SlotState.Free)))
      (when (== (argc) 4) (body (call complete (ref l) 9 10 1)))
      (when (== (argc) 5) (body (call complete (ref l) 11 10 1)))
      (when (== (argc) 6) (body (call complete (ref l) 11 10 2)))
      (call complete (ref l) 10 10 1)
      (when (== (argc) 7) (body (call complete (ref l) 10 10 1)))
      (when (== (argc) 8) (body (call transition (ref l) 8 SlotState.SubmittedToKernel)))
      (call transition (ref l) 0 SlotState.Free)
      (for i 0 40320 (body (call order i)))
      (return unit)))

  (fn main (params) u64
    (uses linux)
    (bounds (stack 8192) (steps 68719476736))
    (spec (ensures (== result 0)))
    (body (call exercise) (return 0))))
BLADE
} >"$d/ledger.blade"

controls=0 verified=0
for mode in --mode=dev build --mode=release; do
    "$cc" "$mode" --nonfunc --invariants "$d/ledger.blade" -o "$d/pure"
    if [ "$mode" != --mode=release ]; then
        "$bin/blade1" verify "$d/pure"
        "$cc" verify "$d/pure"
        verified=$((verified+2))
    fi
    "$d/pure"
    for args in 'duplicate' 'early release' 'old token id' 'new token too high' \
        'wrong slot in range free' 'complete the same slot twice again' \
        'slot number at or above the capacity'; do
        status=0
        "$d/pure" $args || status=$?
        [ "$status" = 255 ] || { echo "missing slot trap: $args" >&2; exit 1; }
        controls=$((controls+1))
    done
done

# Each of the three field obligations must fail closed without its guard.
for guard in '(assert (<= n 8))' '(assert (<= n l.issued))' '(assert (<= word 65535))'; do
    while IFS= read -r line; do
        case $line in *"$guard") continue ;; esac
        printf '%s\n' "$line"
    done <"$d/ledger.blade" >"$d/bad.blade"
    status=0
    "$cc" build --invariants "$d/bad.blade" -o "$d/bad" 2>"$d/error" || status=$?
    [ "$status" = 6 ] && [ ! -e "$d/bad" ] || exit 1
    grep -Fq 'Unproved VC: struct invariant transition:' "$d/error"
    controls=$((controls+1))
done

# The current verifier rejects Direct's register pops for syscall6 (8).
# Gate on that exact unsupported ABI, not an arbitrary live build failure.
# Once the isolated syscall is supported the full image must certify too.
cat >"$d/six.blade" <<'BLADE'
(module Six (export main) (import)
  (axiom enter (nr 426) (args fd submit minimum flags sigmask size))
  (fn main (params) u64 (uses (syscall enter))
    (bounds (stack 128) (steps 1024))
    (body (return (syscall6 426 0 0 0 0 0 0)))))
BLADE
expect=0
"$cc" --mode=dev "$d/six.blade" -o "$d/six"
"$cc" verify "$d/six" || expect=$?
case $expect in 0|8) ;; *) exit 1 ;; esac
live=0 host=
for mode in --mode=dev --mode=release build; do
    status=0
    "$cc" "$mode" --invariants "$lib" "$suite" -o "$d/$mode" || status=$?
    if [ "$mode" = build ] && [ "$expect" = 8 ]; then
        [ "$status" = 8 ] && [ ! -e "$d/build" ] || exit 1
        continue
    fi
    [ "$status" = 0 ] || exit 1
    if [ "$mode" != --mode=release ]; then
        for verifier in "$bin/blade1" "$cc"; do
            status=0
            "$verifier" verify "$d/$mode" || status=$?
            [ "$status" = "$expect" ] || exit 1
        done
    fi
    output=$("$d/$mode")
    printf '%s\n' "$output"
    set -- $output
    case $1 in
        setup_errno=1|setup_errno=38)
            [ "$#" = 1 ] || exit 1
            state=$1 ;;
        uring_ns=*)
            [ "$#" = 3 ] || exit 1
            for name in uring syscall epoll; do
                case $1 in "$name"_ns=*) ;; *) exit 1 ;; esac
                case ${1#*=} in ''|0*|*[!0-9]*) exit 1 ;; esac
                shift
            done
            state=live
            live=$((live+1)) ;;
        *) exit 1 ;;
    esac
    if [ -n "$host" ] && [ "$state" != "$host" ]; then exit 1; fi
    host=$state
done
printf 'uring_orders=40320 uring_controls=%d uring_verified=%d uring_live=%d syscall6_verify_exit=%d\n' \
    "$controls" "$verified" "$live" "$expect"
