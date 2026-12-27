#!/bin/sh
# Check the real implementations first. Make one source edit without
# changing the generator, oracle or shrinker. A trap never counts as detection.
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
checks=0 replays=0 rejected=0
./check.sh --built "$bin" src/std/testing/*.blade src/std/encoding/io.blade \
    test/property/property.blade test/blade/std_property.blade >/dev/null
./check.sh --built "$bin" src/std/testing/*.blade src/std/encoding/io.blade test/property/io.blade >/dev/null

# Check native generator vectors and shrink behavior in both verified tiers.
for mode in --mode=dev build; do
    compiler=$blade
    if [ "$mode" = --mode=dev ]; then compiler=$bin/blade1; fi
    fresh_build "$d/unit" "$compiler" "$mode" --nonfunc --std \
        test/property/property.blade test/blade/std_property.blade
    verify_both 0 "$d/unit"
    "$d/unit"
    checks=$((checks+1))
done

property_image() {
    image=$1; shift
    if [ -n "$harness" ]; then set -- "$harness" "$@"; fi
    fresh_build "$image" "$blade" build --nonfunc --std "$@"
    verify_both 0 "$image"
}

positive() {
    source=test/property/$1.blade harness=
    if [ "$#" = 2 ]; then harness=$source; source=$2; fi
    property_image "$d/good" "$source"
    "$d/good" >"$d/log"
    [ ! -s "$d/log" ] || fail "$source: unexpected report"
    checks=$((checks+1))
    for seed in 0 1 A1 FFFFFFFFFFFFFFFF; do
        "$d/good" --replay "$seed" >"$d/log"
        [ ! -s "$d/log" ] || fail "$source: unexpected replay failure for $seed"
        replays=$((replays+1))
    done
}

negative() {
    change "$1" "$2" <"$source" >"$d/candidate.blade"
    property_image "$d/bad" "$d/candidate.blade"
    first=${6:-1}
    printf 'error[E-PROPERTY]: %s --replay %s expected=%s actual=%s %s\n' \
        "$label" "$first" "$3" "$4" "$5" >"$d/expected"
    status 1 "$d/bad" >"$d/log"
    if ! cmp "$d/expected" "$d/log"; then
        cat "$d/log" >&2
        fail "$source: unexpected counterexample for $2"
    fi
    rejected=$((rejected+1))
    if [ "$first" != 1 ]; then
        status 0 "$d/bad" --replay 1 >"$d/replayed"
        [ ! -s "$d/replayed" ] || fail "$source: unexpected failure before seed $first"
        replays=$((replays+1))
    fi
    padded=$first
    while [ "${#padded}" -lt 16 ]; do padded=0$padded; done
    status 1 "$d/bad" --replay "$padded" >"$d/replayed"
    cmp "$d/log" "$d/replayed"
    replays=$((replays+1))
}

positive sort
label=sort
sort_variant() {
    negative '(call quicksort-u64 (window large' "(call $1 (window large" \
        "$2" "$3" "initial=n:64 high-nibbles=$4"
}
high=1152921504606846976
sort_variant unchanged 0 "$high" 10
sort_variant all-zeros "$high" 0 1
sort_variant misses-last 0 "$high" 10
sort_variant drops-duplicates "$high" 0 11
sort_variant corrupts-multiset 0 1 0

positive bytering
label=byte-ring
initial='initial=empty,capacity:2 trace:'
negative '(ring-peek (ref ring) j)' '(missing (ref ring) j)' 0 256 "$initial push 0"
negative '(ring-push-byte (ref ring) byte)' '(acknowledge-only (ref ring) byte cap)' \
    0 256 "$initial push 0"
negative '(ring-pop-byte (ref ring))' '(double-pop (ref ring))' 49 256 "$initial write 2 pop"
negative '(ring-push-byte (ref ring) byte)' '(short-push (ref ring) byte cap)' \
    1 0 "$initial push 0 push 0"

# Replay operations against a direct-address table. The same prefix must
# give the same ordered entries and first key at or above the query key.
positive btree
label=btree
initial='initial=empty trace:'
negative '(btree-insert (ref tree)' '(first-wins (ref tree)' 0 1 "$initial put 1=1 put 1=0"
negative '(btree-remove (ref tree)' '(stale-delete (ref tree)' 0 1 "$initial put 2=0 remove 2"
negative '(let exact (btree-get tree key))' '(let exact (btree-lower-bound tree key))' \
    0 1 "$initial put 1=0 remove 0"
negative '(btree-lower-bound tree key)' '(strict-lower-bound tree key)' 1 0 "$initial put 0=0"
negative '(btree-range tree 0 key' '(exclusive-end tree 0 key' 1 0 "$initial put 0=0"

# Only the disposable copy exposes the incremental counter. Shrink against
# count, then run the same bytes through app and check its entire report.
# Nine-byte reads split words while allowing the longest report in one write.
expose ../examples/wc 'Counts count'
positive wc "$d/wc.blade"
label=wc
initial='initial=empty,chunk:9 bytes:'
negative '(== b 10)' '(== b 13)' 0 1 "$initial 13"
negative '(> b 13)' '(>= b 13)' 2 1 "$initial 0 13 0"
negative '(and inside (not c.inside))' '(and c.inside (not inside))' 1 0 "$initial 0"
negative '(+ c.bytes size)' 'size' 10 1 "$initial 0 0 0 0 0 0 0 0 0 0"

# Link one edited library explicitly. The remaining imports, seed stream,
# reference machines and deletion-minimality check are identical every time.
positive machines
harness=$source
initial='initial=empty trace:'
source=src/std/collections/ring.blade label=ring
negative '(put r.slots tail x)' '(put r.slots tail 0)' 1 0 "$initial push 1"
negative '(when (== size 64)' '(when (>= size 63)' 1 0 "$initial push-range:0..63"
negative '(return (Value x))' '(return (Empty))' 1 0 "$initial push 0 pop"
negative '(let next (& (+ head 1) 63))' '(let next (& (+ head 2) 63))' \
    1 0 "$initial push 0 push 1 pop"

source=src/std/collections/slab.blade label=slab
negative '(return (Allocated page))' '(return (Allocated mask))' 2 3 "$initial alloc:3"
negative '(set! used.mask (^ mask bit))' '(set! used.mask mask)' 0 1 "$initial alloc free 0"
negative '(when (>= page 64)' '(when (>= page 63)' 1 0 "$initial alloc:64 free 63"
# Give just this mutant one extra step for the forged page payload.
change '(steps 1938)' '(steps 1939)' <"$source" >"$d/forged.blade"
source=$d/forged.blade
negative '(return (Full))' '(return (Allocated 0))' 0 1 "$initial alloc:65"

source=src/std/collections/timer.blade label=timers
negative '(when (> (at q.deadlines slot) now)' '(when (>= (at q.deadlines slot) now)' \
    1 0 "$initial schedule 0 pop-at 0"
negative '(< (at q.handles a) (at q.handles b))' '(> (at q.handles a) (at q.handles b))' \
    1 2 "$initial schedule 1 schedule 1 pop-at 1"
negative '(let tag (at q.tags slot))' '(let tag (at q.deadlines slot))' \
    1 0 "$initial schedule 0 pop-at 0"
negative '(!= (at q.handles slot) handle)) (body (return false))' \
    '(!= (at q.handles slot) handle)) (body (return true))' 0 1 "$initial cancel-id 1"

label=clock
initial='initial=0 trace:'
negative '(return (+ c.now delay))' '(return c.now)' 1 0 "$initial advance 1" 2
negative '(when (> delay (- 0xffffffffffffffff c.now))' '(when (== delay (- 0xffffffffffffffff c.now))' \
    18446744073709551615 0 "$initial advance 18446744073709551615 advance 1"
negative '(when (> target c.now)' '(when (< target c.now)' 1 0 "$initial to 1"

source=src/std/encoding/utf8.blade label=utf8
initial='initial=offset:1 trace:'
negative '(when (< lead 0x80)' '(when (< lead 0x7f)' 1 0 "$initial scalar 127"
negative '(< lead 0xc2)' '(< lead 0xc3)' 2 0 "$initial scalar 128" 2
negative '(>= value FirstSurrogate)' '(> value FirstSurrogate)' 0 3 "$initial scalar 55296"
negative '(< value (select (== width 3) 0x800 0x10000))' '(< value (select (== width 3) 0 0x10000))' \
    0 3 "$initial scalar 128"

# Larger codec costs need shorter traces than the 64-step Property handler.
# The independent models retry every single deletion after shrinking.
positive records
harness=$source
while IFS='|' read -r module label before after expected actual trace seed; do
    source=src/std/$module.blade
    negative "$before" "$after" "$expected" "$actual" "initial=empty trace: $trace" "$seed"
done <test/property/records.cases

positive io
label=u64-to-dec
initial='initial=fill:165,capacity:0..24'
negative '(u64-to-dec (window dst' '(reversed (window dst' 49 48 "$initial value=10"
negative '(u64-to-dec (window dst' '(wrong-length (window dst' 1 2 "$initial value=0"
negative '(u64-to-dec (window dst' '(overwrite-tail (window dst' 165 0 "$initial value=0"
[ "$rejected" = 95 ]
# The seed itself, including its top bit, must survive parse and report.
status 1 "$d/bad" --replay FFFFFFFFFFFFFFFF >"$d/log"
grep -Fxq "error[E-PROPERTY]: $label --replay ffffffffffffffff expected=165 actual=0 $initial value=0" "$d/log"
replays=$((replays+1))

# A malformed flag or seed must not silently run the default corpus.
invalid() {
    status 2 "$d/good" "$@" >"$d/log"
    [ ! -s "$d/log" ] || fail "unexpected report for invalid arguments: $*"
    checks=$((checks+1))
}
invalid --replay
invalid --replay ''
invalid --replay 0x1
invalid --replay 00000000000000000
invalid --replay -1
invalid --replay 1z
invalid --replay 1 extra
invalid --replax 1
printf 'property_checks=%d property_replays=%d property_rejected=%d\n' "$checks" "$replays" "$rejected"
