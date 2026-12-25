#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
bin=${1:-build}
if [ ! -x "$bin/blade_rel" ]; then ./bootstrap.sh "$bin"; fi
d=$(mktemp -d "$bin/async.XXXXXXXX")
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
cc=$bin/blade_rel
frames=src/std/frames.blade
reactor=src/std/reactor.blade
corpus=test/blade/async_corpus.blade
dst=test/blade/async_dst.blade
live=test/blade/async_live.blade
./check.sh --built "$bin" "$frames" "$reactor" "$corpus" "$dst" "$live" >/dev/null
"$cc" audit "$frames" "$reactor" >"$d/audit"
grep -Fxq 'trust Frames' "$d/audit"
grep -Fxq 'trust Reactor Reactor.sys_socketpair Reactor.sys_shutdown Reactor.sys_sendto Reactor.sys_epoll_create1 Reactor.sys_epoll_ctl Reactor.sys_epoll_wait' "$d/audit"
# Check private functions too: audit prints only exported signatures.
if grep -Eq 'linux|syscall|trust|axiom|mmap' "$frames"; then exit 1; fi

# Remove each guard individually: both gates must reject the FramePlan
# constructor before publishing any code, not just trap at runtime.
controls=0
for clause in 'used 64' 'start end' 'end 64'; do
    grep -Fv "(assert (<= $clause))" "$frames" >"$d/unsafe.blade"
    for flag in --invariants --nonfunc; do
        rc=0
        "$cc" build "$flag" "$d/unsafe.blade" "$corpus" "$dst" -o "$d/bad" 2>"$d/error" || rc=$?
        [ "$rc" -eq 6 ] && [ ! -e "$d/bad" ] || exit 1
        grep -Fq 'Unproved VC: struct invariant plan:' "$d/error"
        controls=$((controls + 1))
    done
done

# Older TVal decoders reject the pop r10 emitted for syscall4. Probe the
# opcode separately, never execute this fixture. Require live verification
# as soon as the probe certifies. Other failure codes are not acceptable.
cat >"$d/probe.blade" <<'BLADE'
(module Probe
  (export main)
  (import)
  (axiom sys_epoll_wait (nr 232) (args ep event maxevents timeout))
  (fn main (params) u64
    (uses (syscall sys_epoll_wait))
    (bounds (stack 64) (steps 13))
    (spec (ensures (negative_errno result 1 4095)))
    (body
      (var event (array u8 12))
      (return (syscall4 232 0xffffffffffffffff (ptr event) 1 0)))))
BLADE
raw=0
"$cc" build --invariants "$d/probe.blade" -o "$d/probe" || raw=$?
case $raw in
    0) "$bin/blade1" verify "$d/probe" ;;
    8) [ ! -e "$d/probe" ] ;;
    *) exit "$raw" ;;
esac

verify() {
    for tool in "$bin/blade1" "$bin/blade_rel"; do
        rc=0
        "$tool" verify "$1" || rc=$?
        [ "$rc" -eq "$2" ] || exit 1
        if [ "$rc" -eq 0 ]; then audits=$((audits + 1)); fi
    done
}

replays=0 audits=0 bytes=0
for mode in --mode=dev build --mode=trace --mode=release; do
    compiler=$cc
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    "$compiler" "$mode" --nonfunc --invariants "$frames" "$corpus" "$dst" -o "$d/sim"
    # build is audited Release. Tuned Release is an extra execution oracle.
    if [ "$mode" != --mode=release ]; then verify "$d/sim" 0; fi
    for seed in 0 1 2 3 4 5 6 7 8 9 a b c d e f; do
        log=$d/trace.$seed
        if [ "$mode" = --mode=dev ]; then
            "$d/sim" "$seed" >"$log" 2>/dev/null
            [ -s "$log" ]
        fi
        "$d/sim" "$seed" >"$d/replay" 2>/dev/null
        cmp "$log" "$d/replay"
        replays=$((replays + 1))
    done

    # Raw socket and epoll syscalls are outside the --nonfunc cost model.
    rm -f "$d/epoll"
    rc=0
    "$compiler" "$mode" --invariants "$frames" "$reactor" "$corpus" "$live" -o "$d/epoll" || rc=$?
    if [ "$mode" = build ] && [ "$raw" -eq 8 ]; then
        [ "$rc" -eq 8 ] && [ ! -e "$d/epoll" ] || exit 1
        continue
    fi
    [ "$rc" -eq 0 ]
    if [ "$mode" != --mode=release ]; then verify "$d/epoll" "$raw"; fi
    "$d/epoll" 2>/dev/null
    bytes=$((bytes + 4 * 256))
done
if cmp "$d/trace.0" "$d/trace.1" >/dev/null; then exit 1; fi
controls=$((controls + 1))
printf 'async_replays=%d async_audits=%d async_controls=%d async_live_bytes=%d epoll_verify_exit=%d\n' \
    "$replays" "$audits" "$controls" "$bytes" "$raw"
