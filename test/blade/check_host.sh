#!/bin/sh
# Exactly one application and one console binding per program. The CLI suite
# also uses these closed groups to inspect just the requested source.
app_sources() {
    case $1 in
        fizzbuzz|nl) echo "examples/$1.blade src/std/io.blade src/std/entry/stream.blade" ;;
        hexdump) echo 'examples/hexdump.blade src/std/entry/stream.blade' ;;
        wc) echo 'examples/wc.blade' ;;
        b2sum) echo 'examples/b2sum.blade src/std/blake2s.blade' ;;
        sha256sum) echo 'examples/sha256sum.blade src/std/sha256.blade' ;;
        adler32|utf8) echo "examples/portable/$1.blade examples/portable/host.blade" ;;
        *) return 1 ;;
    esac
}

if [ "${1:-}" = --cli ]; then
    cc=$2 action=$3 file=$4 view=$5
    case $file in
        src/std/host_linux.blade|src/std/host_mem.blade)
            set -- "$file" src/std/host.blade src/std/host_data.blade ;;
        src/std/entry/host_mem.blade)
            set -- "$file" src/std/host.blade src/std/host_data.blade src/std/host_mem.blade examples/wc.blade ;;
        src/std/entry/host_linux.blade)
            set -- "$file" src/std/host.blade examples/wc.blade ;;
        src/std/entry/stream.blade)
            set -- "$file" src/std/host.blade src/std/io.blade examples/nl.blade src/std/entry/host_linux.blade ;;
        test/blade/std_host*.blade)
            case $file in *linux*) kind=linux ;; *) kind=mem ;; esac
            set -- src/std/host.blade src/std/host_data.blade "src/std/host_$kind.blade" test/blade/std_host.blade "test/blade/std_host_$kind.blade" ;;
        examples/portable/host.blade)
            set -- "$file" examples/portable/adler32.blade src/std/host.blade src/std/entry/host_linux.blade ;;
        examples/*.blade)
            name=${file##*/}
            sources=$(app_sources "${name%.blade}") || exit 1
            set -- $sources src/std/host.blade src/std/entry/host_linux.blade ;;
        *) exit 1 ;;
    esac
    if [ "$action" = check ]; then exec "$cc" check "$@"; fi
    "$cc" audit "$@" >"$view" || exit 1
    # Project the requested module only, including its own purity closure.
    read -r head module <"$file" || exit 1
    while IFS= read -r line; do
        case $line in "pure $module"|"pure $module "*) ;; 'pure '*) continue ;; esac
        printf '%s\n' "$line"
        case $line in 'trust '*) exit 0 ;; esac
    done <"$view"
    exit 1
fi

. "${0%/*}/unit_common.sh"
. test/blade/check_common.sh
checks=0 replays=0 controls=0
for f in src/std/host*.blade src/std/entry/*.blade test/blade/std_host*.blade; do
    "$blade" fmt "$f" >"$d/fmt"
    cmp "$f" "$d/fmt"
done
for f in examples/*.blade examples/portable/host.blade; do
    if grep -Eq 'linux|[(](read|write) [0-9]|[(](openat|close|argc|argv|mmap|syscall[0-9])' "$f"; then
        fail "unexpected OS operation in $f"
    fi
    grep -Fq '(uses Console' "$f"
    checks=$((checks+1))
done

printf '%s\n' 'D 0000000000000000 !' 'I 000000000000002a tick' \
    'W 1122334455667788 test' 'E ffffffffffffffff 12345678901~' >"$d/expected"
compile() {
    "$cc" "$mode" --nonfunc "$@" -o "$d/image"
    verify_both 0 "$d/image"
    checks=$((checks+2))
}

# Generate a closed, pure replay driver for each provider. The same input is
# offered to a fresh state for every failure injection, never a shared cursor.
fixture() {
    input='"A b\n\nc"' consumed=6 chunk=65
    case $1 in
        wc) want='"2 3 6\n"' ;;
        nl) want=numbered; chunk=1 ;;
        hexdump) want='"41 20 62 0a 0a 63\n"'; chunk=1 ;;
        b2sum|sha256sum)
            input='"abc"' consumed=3
            case $1 in
                b2sum) want='"508c5e8c327c14e2e1a72ba34eeb452f37458b209ed63a294d999b4c86675982\n"' ;;
                sha256sum) want='"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\n"' ;;
            esac ;;
        adler32) input='"a"' consumed=1 want=adler ;;
        utf8) input='"hello"' consumed=5 want=valid ;;
        fizzbuzz)
            input='""' consumed=0 chunk=1 want='"' n=1
            while [ "$n" -le 100 ]; do
                case $((n%15)) in
                    0) word=FizzBuzz ;; 3|6|9|12) word=Fizz ;; 5|10) word=Buzz ;; *) word=$n ;;
                esac
                want=$want$word'\n'
                n=$((n+1))
            done
            want=$want'"' ;;
    esac
    cat <<'BLADE'
(module Trial (pure) (export main) (import MemHost Replay)
  (fn trial (params (input (slice u8)) (want (slice u8)) (read-count u64)
                    (chunk u64) (faults u64) (status u64)) unit
    (uses (read input want))
    (bounds (stack 110000) (steps 2300000000000000))
    (body
      (var out (array u8 512)) (var err (array u8 1))
      (put out (len want) 42) (put err 0 43)
      (var m Memory (Memory input out err 0 0 0 chunk faults))
      (assert (== (replay (ref m)) status))
      (assert (== m.ip read-count)) (assert (== m.opos (len want)))
      (assert (== m.ep 0)) (assert (== (at err 0) 43))
      (assert (== (at out (len want)) 42))
      (for i 0 512 (body (when (< i (len want)) (body (assert (== (at out i) (at want i)))))))
      (return unit)))
  (fn main (params) u64 (bounds (stack 120000) (steps 18000000000000000))
    (spec (ensures (== result 0)))
    (body
BLADE
    case $1 in
        nl) cat <<'BLADE'
      (var numbered (array u8 12))
      (for i 0 12 (body (put numbered i (at "1 A b\n2 \n3 c" i))))
      (put numbered 1 9) (put numbered 7 9) (put numbered 10 9)
BLADE
            ;;
        adler32) echo '      (var adler (array u8 4)) (put adler 1 98) (put adler 3 98)' ;;
        utf8) echo '      (var valid (array u8 1)) (put valid 0 1)' ;;
    esac
    printf '      (call trial %s %s %s %s 0 0)\n' "$input" "$want" "$consumed" "$chunk"
    printf '      (call trial %s "" %s 65 2 1)\n' "$input" "$consumed"
    case $1 in
        fizzbuzz) echo '      (call trial "" "" 0 0 0 1)' ;;
        *) printf '      (call trial %s "" 0 65 1 1)\n' "$input" ;;
    esac
    case $1 in
        wc|b2sum|sha256sum|adler32)
            printf '      (call trial %s (window %s 0 3) %s 3 0 1)\n' "$input" "$want" "$consumed" ;;
        utf8) echo '      (var bad (array u8 1)) (put bad 0 255) (put valid 0 0) (call trial bad valid 1 65 0 0)' ;;
        *) printf '      (call trial %s %s %s 2 0 0)\n' "$input" "$want" "$consumed" ;;
    esac
    echo '      (return 0))))'
}

# Keep the unused error operation type-checked too. Neither an open application
# nor an OS handler disguised as pure may produce an executable.
reject() {
    status "$1" "$cc" "$mode" --nonfunc examples/wc.blade src/std/host.blade "$3" \
        -o "$d/rejected" 2>"$d/error"
    grep -Fq "$2" "$d/error"
    [ ! -e "$d/rejected" ] || fail 'published invalid handler'
    controls=$((controls+1))
}
while IFS= read -r line; do
    printf '%s\n' "$line" >>"$d/impure"
    case $line in '(module LinuxHost') echo '  (pure)' >>"$d/impure" ;; esac
    case $line in *'(op write-err '*) line="${line%%write-err*}unknown${line#*write-err}" ;; esac
    printf '%s\n' "$line" >>"$d/wrong"
done <src/std/entry/host_linux.blade

for mode in --mode=dev build; do
    cc=$blade
    if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
    reject 4 'unhandled effect' test/blade/ct_verify_entry.blade
    reject 4 'unknown operation' "$d/wrong"
    reject 56 'pure: LinuxHost.main: linux' "$d/impure"
    for kind in linux mem; do
        compile src/std/host.blade src/std/host_data.blade "src/std/host_$kind.blade" \
            test/blade/std_host.blade "test/blade/std_host_$kind.blade"
        if [ "$kind" = linux ]; then
            "$d/image" test/blade/std_host.blade '' 2>"$d/log"
            cmp "$d/log" "$d/expected"
            status 1 "$d/image" test/blade/std_host.blade '' 2>&-
            controls=$((controls+1))
        else
            "$d/image"
        fi
    done
    # The portable entry has the largest native stack peak. Removing one
    # byte must fail in both verifiers or at audited publication.
    lower_bound main stack <src/std/entry/host_linux.blade >"$d/small"
    set -- examples/portable/adler32.blade examples/portable/host.blade src/std/host.blade "$d/small"
    if [ "$mode" = build ]; then
        status 8 "$cc" build --nonfunc "$@" -o "$d/rejected" 2>"$d/error"
        [ ! -e "$d/rejected" ] || fail 'published over-budget handler'
    else
        "$cc" "$mode" --nonfunc "$@" -o "$d/small-dev"
        verify_both 8 "$d/small-dev" 2>"$d/error"
    fi
    grep -Fq 'declared stack bound exceeded' "$d/error"
    controls=$((controls+1))
    for name in fizzbuzz wc nl hexdump b2sum sha256sum adler32 utf8; do
        fixture "$name" >"$d/trial.blade"
        sources=$(app_sources "$name")
        set -- $sources src/std/host.blade src/std/host_data.blade src/std/host_mem.blade \
            src/std/entry/host_mem.blade "$d/trial.blade"
        "$cc" audit "$@" >"$d/pure"
        grep -Eq '^pure Replay .*App[.]app( |$)' "$d/pure"
        case $name in adler32|utf8) grep -Eq '^pure Replay .*Filter[.]run( |$)' "$d/pure" ;; esac
        checks=$((checks+1))
        compile "$@"
        "$d/image"
        # This step cap pays for real memory transfers on the stateful path.
        if [ "$name" = hexdump ]; then
            lower_bound app steps <"$1" >"$d/short"
            shift
            status 53 "$cc" "$mode" --nonfunc "$d/short" "$@" -o "$d/rejected" 2>"$d/error"
            grep -Fq 'steps budget: app' "$d/error"
            [ ! -e "$d/rejected" ] || fail 'published underpriced replay'
            controls=$((controls+1))
        fi
        replays=$((replays+4))
    done
done
printf 'host_checks=%d host_replays=%d host_controls=%d\n' "$checks" "$replays" "$controls"
