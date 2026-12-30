#!/bin/sh
set -eu
case $0 in */*) here=${0%/*} ;; *) here=. ;; esac
. "$here/../../test/blade/check_common.sh"
check_root
src=bench/ref_c
case ${SANITIZE:-both} in
    both|0|1) ;;
    *) echo 'expected SANITIZE=0 or 1' >&2; exit 2 ;;
esac
workloads='quicksort sha256 byte_scan sexpr_parse btree_ops simd_dot sat_tiny mini_compile'
if [ ! -x build/blade_rel ] || [ ! -x build/blade1 ]; then ./bootstrap.sh build; fi
check_workspace 'build/ref_c.XXXXXXXX'

native() {
    build/blade1 --internal-dev bench/blade/lib/*.blade "$@" -o "$d/dev"
    build/blade_rel build bench/blade/lib/*.blade "$@" -o "$d/release"
    for image in dev release; do
        build/blade1 verify "$d/$image"
        build/blade_rel verify "$d/$image"
    done
}

# Measure the same canonical inputs with both native profiles. Only the
# smaller fixtures need access to internal block and tree operations.
for name in $workloads; do
    kernel=bench/blade/$name.blade
    native "$kernel" "bench/blade/native/$name.blade"
    "$d/dev" --check >"$d/dev.sum"
    "$d/release" --check >"$d/release.sum"
    cmp "$d/dev.sum" "$d/release.sum"
    sum=$(cat "$d/release.sum")
    printf '%s %s\n' "$name" "$sum" >>"$d/checksums"
    printf 'ok %s\n' "$sum" >"$d/$name.expected"
    case $name in
        sha256) extra='compress initial K' ;;
        btree_ops) extra='allocate insert erase lookup' ;;
        *) extra= ;;
    esac
    if [ -n "$extra" ]; then
        sed "s/^  (export /  (export $extra /" "$kernel" >"$d/$name.blade"
        kernel=$d/$name.blade
    fi
    native "$kernel" "$src/tests/io.blade" "$src/tests/$name.blade"
    mv "$d/dev" "$d/$name.dev"
    mv "$d/release" "$d/$name.release"
done
cmp bench/blade/checksums.txt "$d/checksums"

build() {
    "$compiler" -std=c11 -pedantic -O3 -Wall -Wextra -Werror ${CFLAGS-} "$@" -o "$d/check"
}

# Malformed inputs use separate processes because the reference stops at
# its first diagnostic. Require that exact error, not just a nonzero exit.
reject() {
    malformed=$((malformed + 1))
    case $name in
        sexpr_parse) bytes=10485760; expected=0 ;; # reader must remain reset
        mini_compile) bytes=1200000; expected=255 ;; # failed IR assertion
    esac
    status=0
    "$d/check" "$d/bad" "$1" >"$d/stdout" 2>"$d/stderr" || status=$?
    test "$status" = 1 && test ! -s "$d/stdout" || {
        cat "$d/stderr" >&2
        echo "unexpected $name $1 result: $status" >&2
        exit 1
    }
    printf '%s\n' "$2" >"$d/message"
    cmp "$d/message" "$d/stderr"
    test "$(wc -c <"$d/bad")" -eq "$bytes"
    if [ -f "$d/$name.$1.in" ]; then
        cmp "$d/$name.$1.in" "$d/bad"
        return
    fi
    mv "$d/bad" "$d/$name.$1.in"
    for image in dev release; do
        status=0
        "$d/$name.$image" --reject <"$d/$name.$1.in" >"$d/stdout" 2>"$d/stderr" || status=$?
        test "$status" = "$expected" && test ! -s "$d/stdout" && test ! -s "$d/stderr" || {
            echo "unexpected $name $1 result from $image: $status" >&2
            exit 1
        }
    done
}

# Every driver must distinguish a partial first read from clean EOF. A
# trailing byte is rejected only after the complete result has been sent.
# Use regular files throughout so a pipe cannot introduce a short read.
framing() {
    dd if="$d/$name.in" of="$d/short" bs=1 count=3 2>/dev/null
    cp "$d/$name.in" "$d/long"
    printf x >>"$d/long"
    for image in dev release; do
        for kind in short long; do
            status=0
            "$d/$name.$image" <"$d/$kind" >"$d/stdout" 2>"$d/stderr" || status=$?
            test "$status" = 255 && test ! -s "$d/stderr" || {
                echo "unexpected $name $kind read from $image: $status" >&2
                exit 1
            }
            case $kind in
                short) test ! -s "$d/stdout" ;;
                long) cmp "$d/$name.out" "$d/stdout" ;;
            esac
        done
    done
}

bad_row() {
    message=$1
    shift
    status=0
    "$d/check" "$@" >"$d/stdout" 2>"$d/stderr" || status=$?
    test "$status" = 1
    test ! -s "$d/stdout"
    printf '%s\n' "$message" >"$d/message"
    cmp "$d/message" "$d/stderr"
}

matrix_row() {
    total=0 malformed=0
    printf '%s -O3 %s\n' "$compiler" "$*"
    # Some Linux distributions ship Clang without compiler-rt. Probe the
    # link first and use the system sanitizer libraries if necessary.
    if "$compiler" --version | grep -qi clang &&
       ! printf '%s\n' 'int main(void) { return 0; }' |
           build "$@" -x c - 2>/dev/null; then
        set -- "$@" -fno-sanitize-link-runtime -lasan -lubsan
    fi
    build "$@" "$src/compile.c"
    for name in $workloads; do
        printf '  %s: ' "$name"
        build "$@" "$src/tests/$name.c"
        # The binary result has no markers. Keep the complete record
        # count on stderr and fail on any other diagnostic.
        "$d/check" "$d/input" >"$d/result" 2>"$d/count" || {
            cat "$d/count" >&2
            exit 1
        }
        records=$(cat "$d/count")
        case $records in
            ''|0*|*[!0-9]*) cat "$d/count" >&2; exit 1 ;;
        esac
        # An aggregate count alone can hide a missing family of cases.
        case $name in
            quicksort)   expected=4714658 ;;
            sha256)      expected=160735 ;;
            byte_scan)   expected=2069954 ;;
            sexpr_parse) expected=615 ;;
            btree_ops)   expected=1381 ;;
            simd_dot)    expected=179 ;;
            sat_tiny)    expected=17078 ;;
            mini_compile) expected=157 ;;
        esac
        printf '%s\n' "$expected" >"$d/expected-count"
        cmp "$d/expected-count" "$d/count"
        test -s "$d/input"
        test -s "$d/result"
        # Run each native driver once. Require byte-identical fixtures from
        # every later C build before reusing its native result.
        if [ -f "$d/$name.in" ]; then
            cmp "$d/$name.in" "$d/input"
            cmp "$d/$name.count" "$d/count"
        else
            mv "$d/input" "$d/$name.in"
            mv "$d/count" "$d/$name.count"
            "$d/$name.dev" <"$d/$name.in" >"$d/dev.out" 2>"$d/stderr"
            test ! -s "$d/stderr"
            "$d/$name.release" <"$d/$name.in" >"$d/$name.out" 2>"$d/stderr"
            test ! -s "$d/stderr"
            cmp "$d/dev.out" "$d/$name.out"
            framing
        fi
        cmp "$d/$name.out" "$d/result"
        total=$((total + records))
        case $name in
            sexpr_parse)
                reject close 'unexpected close'
                reject list 'unclosed list'
                reject depth 'unclosed list'
                reject string 'unclosed string'
                reject escape 'unclosed string'
                reject quote 'unclosed string'
                reject extra 'unexpected close'
                reject hidden 'unclosed list'
                reject nested 'unclosed string'
                reject slash 'unclosed string'
                reject late 'unexpected close'
                reject no-lf 'unclosed list'
                reject siblings 'unclosed string'
                reject parens 'unclosed list'
                reject deep-quote 'unclosed string'
                reject odd 'unclosed string' ;;
            mini_compile)
                reject branch 'invalid opcode'
                reject spill 'invalid register'
                reject overflow 'immediate overflow'
                reject operand 'invalid register'
                reject newline 'expected newline'
                reject trailing 'trailing IR'
                reject crlf 'expected newline'
                reject missing 'missing immediate'
                reject negative 'missing immediate'
                reject padded 'immediate overflow'
                reject comma 'missing second operand'
                reject tab 'invalid instruction'
                reject truncated 'invalid instruction'
                reject prefix 'invalid register'
                reject ret-name 'invalid instruction'
                reject mov-name 'invalid instruction'
                reject dst 'invalid register'
                reject dst-prefix 'invalid register'
                reject separator 'missing second operand'
                reject value 'missing immediate'
                reject last-digit 'expected newline'
                reject src-prefix 'invalid register'
                reject src-digit 'expected newline'
                reject wide-reg 'invalid register'
                reject wide-digit 'missing immediate'
                reject large 'immediate overflow'
                reject hex 'expected newline'
                reject plus 'missing immediate' ;;
        esac
        build "$@" "$src/main.c" "$src/$name.c"
        "$d/check" >"$d/sum"
        cmp "$d/$name.expected" "$d/sum"
        printf '%s cases, ' "$records"
        cat "$d/sum"
        if [ "$name" = mini_compile ]; then
            # Exercise the scoreboard calling convention, including the
            # literal zero that means it did not measure compile time.
            row=$("$d/check" "$name" gcc-O3 0 --csv)
            case $row in
                "$name",gcc-O3,*,0) ;;
                *) echo "invalid scoreboard row: $row" >&2; exit 1 ;;
            esac
            row=$("$d/check" "$name" clang-O3 0.125 --json)
            case $row in
                '{"workload":"mini_compile","variant":"clang-O3",'*',"compile_ms":0.125}') ;;
                *) echo "invalid JSON row: $row" >&2; exit 1 ;;
            esac
            for bad in '' -1 00 1. 1,2 NaN; do
                bad_row 'invalid compile time' "$name" gcc-O3 "$bad" --json
            done
            bad_row 'invalid label' 'a,b' gcc-O3 0 --csv
            bad_row 'invalid label' "$name" 'a"b' 0 --json
            bad_row 'invalid format' "$name" gcc-O3 0 --unknown
        fi
    done
    printf 'differential_cases=%s malformed=%s\n' "$total" "$malformed"
    test "$total" -eq 6964757
    test "$malformed" -eq 44
}

# Default to the complete matrix. For a targeted run, for example:
# CC=clang SANITIZE=1 bench/ref_c/check.sh
matrix() {
    compiler=$1
    if [ "${SANITIZE:-both}" != 1 ]; then matrix_row; fi
    if [ "${SANITIZE:-both}" != 0 ]; then
        matrix_row -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
    fi
}
if [ -n "${CC-}" ]; then
    matrix "$CC"
else
    matrix gcc
    matrix clang
fi
