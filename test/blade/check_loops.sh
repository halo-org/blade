#!/bin/sh
# Exercise the emitted code and its checked scalar versions.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
cc=${1:-build/blade_rel}
d=$(mktemp -d)
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
checks=0
controls=0

# Mutate one source occurrence. Strict audit rejects unproved public calls
# but reports unproved loop invariants without changing its exit status.
fixture=test/blade/proof_lifts.blade
mutant() {
    hits=0
    while IFS= read -r line; do
        case $line in
            *"$1"*)
                line=${line%%"$1"*}$2${line#*"$1"}
                hits=$((hits + 1)) ;;
        esac
        printf '%s\n' "$line"
    done <"$fixture" >"$d/mutant.blade"
    [ "$hits" -eq 1 ] || { echo "expected one mutation: $1" >&2; exit 1; }
    rc=0
    "$tool" audit --strict "$d/mutant.blade" >"$d/report" || rc=$?
    if [ "$rc" -ne "$3" ] || ! grep -Fxq "  $4" "$d/report"; then
        cat "$d/report" >&2
        echo "$tool: expected $3 and $4 after $1 -> $2" >&2
        exit 1
    fi
    controls=$((controls + 1))
}

# Accept a bootstrap directory or the single-compiler path used by test.sh.
if [ -d "$cc" ]; then
    set -- "$cc/blade1" "$cc/blade_rel"
    cc=$2
else
    set -- "$cc"
fi
"$cc" fmt "$fixture" >"$d/canonical"
cmp "$fixture" "$d/canonical"
for tool do
    "$tool" audit --strict "$fixture" >"$d/report"
    "$tool" audit --strict --std "$fixture" >"$d/typed"
    cmp "$d/report" "$d/typed"
    checks=$((checks + 1))
    for row in 'invariant [proved] (<= i (len a))' 'invariant [proved] (<= j (len v))' \
        'requires [proved] (<= (len a) 32)' 'requires [proved] (>= (len v) 3)' \
        'requires [proved] (<= (len v) 12)' 'requires [unproved] (and (<= (len s) 32) (visible t))'; do
        grep -Fxq "  $row" "$d/report"
        checks=$((checks + 1))
    done

    inv='(<= i (len a))'
    for changed in '(< i (len a))' '(<= i (len b))' '(> i (len a))'; do
        mutant "$inv" "$changed" 0 "invariant [unproved] $changed"
    done
    mutant '(for i 0' '(for i 1' 0 "invariant [unproved] $inv"
    mutant '(<= j (len v))' '(< j (len v))' 0 'invariant [unproved] (< j (len v))'
    for write in '(set! i 99)' '(set! a b)' '(let a b)' '(let i 99)' '(let p (ref i))' \
        '(let p (ref a))' '(call replace a b)'; do
        mutant '(when (== (at a' "$write (when (== (at a" 0 "invariant [unproved] $inv"
    done

    limit='requires [unproved] (<= (len a) 32)'
    mutant '(<= (len a) 32)' '(<= (len a) 31)' 6 'requires [unproved] (<= (len a) 31)'
    mutant '(and (<= (len s)' '(or (<= (len s)' 6 "$limit"
    mutant '(small s t)' '(small t s)' 6 "$limit"
    for prior in '(let s t)' '(set! s t)' '(let p (ref s))' '(call replace s t)' \
        '(call small t s)'; do
        mutant '(return (small' "$prior (return (small" 6 "$limit"
    done
    mutant '(return (small s t))' '(let u s) (return (small u t))' 6 "$limit"

    lower='requires [unproved] (>= (len v) 3)'
    mutant '(>= (len v) 3)' '(>= (len v) 4)' 6 'requires [unproved] (>= (len v) 4)'
    mutant '(<= (len v) 12)' '(<= (len v) 11)' 6 'requires [unproved] (<= (len v) 11)'
    mutant '(or (< (len x)' '(and (< (len x)' 6 "$lower"
    mutant '(< (len x) 3)' '(< (len y) 3)' 6 "$lower"
    mutant '(body (return 0)))' '(body (let ignored 0)))' 6 "$lower"
    mutant '(when (or' '(call ranged x) (when (or' 6 "$lower"
    mutant '(return (ranged' '(call replace x y) (return (ranged' 6 "$lower"
    mutant '(> (len x) 12)' '(or (> (len x) 12) (replace x y))' 6 "$lower"
    mutant '(return (ranged x))' '(for i 0 2 (body (call ranged x))) (return 0)' 6 "$lower"
    guard='(when (or (< (len x) 3) (> (len x) 12)) (body (return 0)))'
    mutant "$guard" "(when (> (len y) 0) (body $guard))" 6 "$lower"
done

# Convert octal opcode bytes with the shell builtin. No pattern contains
# a NUL or newline, so the whole pattern fits in one grep argument.
contains() {
    grep -aqF "$(printf '%b' "$1")" "$d/$2"
    checks=$((checks+1))
}
for mode in dev release; do
    "$cc" --mode="$mode" test/blade/scan_ops.blade -o "$d/scans"
    "$d/scans"
    checks=$((checks+1))
    if [ "$mode" = release ]; then
        contains '\0017\0266\0074\0010\0200\0277' scans
        contains '\0110\0301\0341\0004' scans
        contains '\0146\0146\0146\0017\0037\0204' scans
    fi
    for args in 'short' 'short run' 'short active scan'; do
        status=0
        "$d/scans" $args || status=$?
        [ "$status" -eq 255 ] || { echo "$mode: missing scan trap: $args" >&2; exit 1; }
        controls=$((controls+1))
    done
    "$cc" --mode="$mode" test/blade/recursive_homes.blade -o "$d/recur"
    "$d/recur"
    checks=$((checks+1))
    if [ "$mode" = release ]; then
        # The wrapper restores its three argument registers before the body.
        contains '\0101\0135\0101\0134\0133\0311\0303\0125' recur
    fi
    "$cc" --mode="$mode" test/blade/leaf_ops.blade -o "$d/leaf"
    "$d/leaf"
    set -- bench/blade/lib/bits32.blade bench/blade/lib/load8.blade bench/blade/lib/splat8.blade
    "$cc" --mode="$mode" "$@" test/blade/loop_check.blade -o "$d/test"
    if [ "$mode" = release ]; then
        # The byte map calls a local helper and the dot products import
        # load8. Both must still specialize after renaming the caller and
        # giving the local helper the name of a built-in.
        renamed=0
        while IFS= read -r line; do
            case $line in
                '(module LoopCheck') line='(module Linux'; renamed=$((renamed+1)) ;;
                *'mark '*) line="${line%%mark *}read ${line#*mark }"; renamed=$((renamed+1)) ;;
            esac
            printf '%s\n' "$line"
        done <test/blade/loop_check.blade >"$d/renamed"
        [ "$renamed" -eq 4 ] || { echo 'expected module and three uses of mark' >&2; exit 1; }
        "$cc" --mode=release "$@" "$d/renamed" -o "$d/last"
        cmp "$d/test" "$d/last"
        "$cc" --mode=release test/blade/loop_check.blade "$@" -o "$d/first"
        "$cc" --mode=release "$d/renamed" "$@" -o "$d/renamed-first"
        cmp "$d/first" "$d/renamed-first"
        checks=$((checks+2))
        contains '\0110\0215\0004\0200' leaf
        contains '\0100\0204\0306' leaf
        # Guarded quotient goes straight from SAR to LEA, without a sign fixup.
        contains '\0110\0301\0370\0040\0110\0215\0004\0100' leaf
        # Reconstruct the remainder from a checked half index in RCX.
        contains '\0110\0215\0024\0011\0110\0051\0320' test
        # SAR/JNS/ADC and its branchless CDQ counterpart in public-stride.
        contains '\0110\0321\0371\0171\0004\0110\0203\0321' test
        contains '\0231\0051\0320\0321\0370\0110\0143\0310' test
        contains '\0304\0301\0100\0130\0377' test
        contains '\0017\0115\0302' leaf
        contains '\0200\0074\0016' test
        contains '\0017\0120\0323' test
        contains '\0304\0342\0165' test
        contains '\0305\0374\0130\0304' test
        contains '\0110\0270\0377\0132\0063\0204\0007' test
        contains '\0110\0017\0243\0376' test
        contains '\0017\0224\0300\0010\0302' test
        contains '\0205\0322\0110\0017\0105\0301' test
        contains '\0017\0266\0201' test
        contains '\0201\0377\0162\0165\0156' test
        contains '\0100\0017\0224\0307\0215\0114\0071\0002' test
        contains '\0200\0074\0010\0056' test
        contains '\0153\0311\0171' test
        contains '\0017\0266\0074\0010\0201\0357\0101' test
        contains '\0200\0074\0010\0170\0017\0205' test
        # Word stores guard the descriptor at offsets 16 + width - 1.
        contains '\0110\0203\0376\0021\0017\0202' test
        contains '\0110\0203\0376\0023\0017\0202' test
        contains '\0110\0203\0376\0027\0017\0202' test
    fi
    "$d/test"
    checks=$((checks+2))
    for args in 'short' 'short float' 'bad search count' 'shadow loop index locally' \
        'write loop index past end' 'bad tag in the lookup table' \
        'bad key in the lookup table range' 'one byte short in the lookup table case' \
        'starting after end of text in lookup table case' \
        'scan past the slice before the limit in byte loop' \
        'one short float at the end of the last split group' \
        'field lower 3 4 5 6 7 8 9 10 11 12' \
        'field wide 3 4 5 6 7 8 9 10 11 12 13' \
        'field upper 3 4 5 6 7 8 9 10 11 12 13 14' \
        'lazy divisor 3 4 5 6 7 8 9 10 11 12 13 14 15' \
        'scale upper 3 4 5 6 7 8 9 10 11 12 13 14 15 16'; do
        status=0
        "$d/test" $args || status=$?
        if [ "$status" -ne 255 ]; then
            echo "$mode: expected trap (255), got $status for $args" >&2
            exit 1
        fi
        controls=$((controls+1))
    done
    # Fixed field stores use argc 18-19, prefix and cursor controls 20 onward.
    set --
    while [ "$#" -lt 17 ]; do set -- "$@" x; done
    while [ "$#" -lt 39 ]; do
        status=0
        "$d/test" "$@" || status=$?
        if [ "$status" -ne 255 ]; then
            echo "$mode: expected trap (255), got $status for argc $(($# + 1))" >&2
            exit 1
        fi
        controls=$((controls+1))
        set -- "$@" x
    done
done
printf 'loop_checks=%d loop_controls=%d\n' "$checks" "$controls"
