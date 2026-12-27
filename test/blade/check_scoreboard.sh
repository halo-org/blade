#!/bin/sh
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
mkdir -p build
check_workspace build/scoreboard.XXXXXXXX

# Exercise the unpinned path even on developer hosts with taskset installed.
mkdir "$d/bin"
for cmd in mkdir rm chmod cmp mktemp cp cat dd grep ln wc; do
    target=$(command -v "$cmd")
    case $target in /*) ;; *) target=$PWD/$target ;; esac
    ln -s "$target" "$d/bin/$cmd"
done
# Keep cleanup independent of the private links, even on setup failure.
stripped() { PATH="$PWD/$d/bin" CPU=auto "$@"; }
bin=${1:-$d/boot}
if [ "$#" -eq 0 ]; then stripped ./bootstrap.sh "$bin"; fi

# Build a separate checked reference. Its size need not match raw Release.
"$bin/blade_rel" build src/*.blade -o "$d/checked"
"$bin/blade1" verify "$d/checked"
checked=$(wc -c <"$d/checked")
"$d/checked" build --std=LinuxHost examples/wc.blade -o "$d/wc"
wc_bytes=$(wc -c <"$d/wc")

fail() { printf 'scoreboard %s: %s\n' "$format" "$*" >&2; exit 1; }
expect() {
    IFS= read -r actual || fail "missing row: $1"
    printf '%s\n' "$actual" >"$d/row"
    grep -Exq "$1" "$d/row" || fail "unexpected row: $actual"
}

# Match the full wire format, including the types of present fields, the
# spelling of absent fields and the comma after every non-final JSON row.
json='  [{]"section":"%s","name":"%s","bytes":%s,"ms":%s,"checksum":null,'
json=$json'"samples":%s,"cpu":"unpinned","count":%s,"fixed_point":%s,'
json=$json'"gcc_O3_ms":null,"speedup":null,"clang_Oz_bytes":null[}]%s'
positive='[1-9][0-9]*'
rows=0
row() {
    bytes= ms= samples= count= fixed=
    case $1 in
        bootstrap) ms=$positive samples=1 ;;
        stage) bytes=$3 ;;
        self_compile|verify|app_build)
            bytes=$3 ms='(0|[1-9][0-9]*)[.][0-9]{6}' samples=$runs
            if [ "$1" = self_compile ]; then fixed=true; fi ;;
        audit|loc) count=${3:-$positive} ;;
    esac
    case $format in
        json) pattern=$(printf "$json" "$1" "$2" "${bytes:-null}" "${ms:-null}" \
                  "${samples:-null}" "${count:-null}" "${fixed:-null}" "$comma")
              expect "$pattern" ;;
        csv) expect "$1,$2,$bytes,$ms,,$samples,unpinned,$count,$fixed,,," ;;
        table) expect "$1 +$2 +${count:--} +${bytes:--} +${ms:--} +- +${samples:--}" ;;
    esac
    case $actual in
        *:0.000000,*|*,0.000000,*|*' 0.000000 '*) fail "zero interval: $actual" ;;
    esac
    rows=$((rows + 1))
}

validate() {
    comma=,
    case $format in
        json) expect '\[' ;;
        csv) expect 'section,name,bytes,ms,checksum,samples,cpu,count,fixed_point,gcc_O3_ms,speedup,clang_Oz_bytes' ;;
        table)
            expect 'Blade scoreboard  CPU: unpinned  Dev/Release fixed points: exact'
            expect 'section +name +count +bytes +ms +checksum +samples' ;;
    esac
    row bootstrap cold
    seed_bytes=0
    for stage in hex0 asm0 lisp0 blade0 blade1 blade_rel; do
        [ -s "$bin/$stage" ] || fail "missing or empty reference stage: $stage"
        size=$(wc -c <"$bin/$stage")
        case $size in ''|0*|*[!0-9]*) fail "bad size for $stage" ;; esac
        row stage "$stage" "$size"
        case $stage in
            hex0|asm0) seed_bytes=$((seed_bytes + size)) ;;
            blade1) dev=$size ;;
            blade_rel) release=$size ;;
        esac
    done
    row stage 'hex0[+]asm0' "$seed_bytes"
    row self_compile dev "$dev"
    row self_compile release "$release"
    if [ "$cache" = yes ]; then row self_compile release_cached "$release"; fi
    row self_compile build "$checked"
    row verify build "$checked"
    row app_build wc_mean_16 "$wc_bytes"
    set -- src/*.blade
    row audit total_src_loc
    row audit modules "$#"
    row audit exported_contracts
    row audit public_trust_view_lines
    row audit spec_audit_lines
    lines=$(wc -l <boot/boot.lisp)
    case $lines in ''|0*|*[!0-9]*) fail 'bad boot line count' ;; esac
    row loc 'boot[.]lisp' "$lines"
    for ext in blade lisp asm hex ebnf c h; do row loc "$ext"; done
    comma=
    row loc python
    if [ "$format" = json ]; then expect '\]'; fi
    if IFS= read -r extra || [ -n "$extra" ]; then fail 'trailing data'; fi
}

runs=1
for cache in no yes; do
    set -- --samples "$runs"
    if [ "$cache" = yes ]; then set -- "$@" --cache; fi
    for format in json csv; do
        stripped ./bench/scoreboard.sh "$@" "--$format" >"$d/output"
        validate <"$d/output"
    done
done
format=table cache=yes runs=2
stripped ./bench/scoreboard.sh --samples "$runs" --cache >"$d/output"
validate <"$d/output"

# Use a private copy for the stack controls. Run only the short workload,
# so the schema test doesn't need GCC or the full suite's 800 MB input.
fixture=$d/bench/blade
mkdir -p "$fixture"
cp bench/run_native.sh bench/metrics.sh bench/metrics.blade "$d/bench/"
ln -s "$PWD/src" "$d/src"
cp bench/blade/checksums.txt bench/blade/mini_compile.blade "$fixture/"
ln -s "$PWD/bench/blade/native" "$fixture/native"
ln -s "$PWD/bench/blade/lib" "$fixture/lib"
case $bin in /*) cc=$bin/blade_rel ;; *) cc=$PWD/$bin/blade_rel ;; esac
# Exercise whole records without a C compiler, scheduler noise or a large input.
metrics=$d/metrics
"$cc" build --std bench/metrics.blade bench/blade/lib/timing.blade -o "$metrics"
verify_both 0 "$metrics"
[ "$("$metrics" median 8 4 1 4 7 5)" = 5 ]
[ "$("$metrics" batch 16 2 100 124 200 248)" = 0.000003 ]
expect_status 1 "$metrics" batch 16 1 9 8 2>"$d/log"
hash=00000000c54602aa
trial() { "$metrics" native native_build simd_dot "$hash" 123 1 "$1" >"$d/output"; }
printf 'simd_dot ms=0.000016 %s\n\0simd_dot,gcc-O3,10,items/s,%s,0.000003,1.0,456,0\n\0' \
    "$hash" "$hash" | trial yes
grep -Fxq "native_build simd_dot 123 0.000016 $hash 5 - 0.000003 0.188" "$d/output"
"$metrics" render csv unpinned yes no <"$d/output" >"$d/csv"
grep -Fxq "native_build,simd_dot,123,0.000016,$hash,5,unpinned,,,0.000003,0.188," "$d/csv"
record="simd_dot ms=0.000001 $hash"
for bad in "$record" "$record\n" "$record\n\n\0" "$record\n\0$record\n\0" \
    "other ms=0.000001 $hash\n\0" "simd_dot ms=0.000000 $hash\n\0" \
    "simd_dot ms=01.234567 $hash\n\0" "simd_dot ms=0.12345 $hash\n\0"; do
    printf '%b' "$bad" | expect_status 1 trial no 2>"$d/log"
    [ ! -s "$d/output" ]
done

native() { BLADE_REL=$cc stripped "$d/bench/run_native.sh" --trials 1 --workload "$@" >"$d/output"; }
for mode in raw checked; do
    set -- mini_compile
    if [ "$mode" = checked ]; then set -- "$@" --checked; fi
    native "$@"
    grep -Eq "Native: .*[(]$mode" "$d/output"
    grep -Exq 'mini_compile +[1-9][0-9]* +[0-9]+[.][0-9]{6} c8e78958eef6414b' "$d/output"
    grep -Fxq '1/1 checksums verified' "$d/output"
    rows=$((rows+1))
done
grep -v '^mini_compile ' bench/blade/checksums.txt >"$fixture/checksums.txt"
printf 'mini_compile 0000000000000000\n' >>"$fixture/checksums.txt"
expect_status 1 native mini_compile --checked 2>"$d/log"
grep -Fq 'expected mini_compile 0000000000000000' "$d/log"
[ ! -s "$d/output" ]
cp bench/blade/checksums.txt "$fixture/"

"$cc" build bench/blade/byte_scan.blade bench/blade/native/byte_scan.blade \
    bench/blade/lib/*.blade -o "$d/scan"
verify_both 0 "$d/scan"
for name in byte_scan mini_compile; do
    case $name in
        byte_scan) fn=classify; wide=80; compact=56 ;;
        mini_compile) fn=register_id; wide=40; compact=32 ;;
    esac
    lower_bound "$fn" stack <"bench/blade/$name.blade" >"$fixture/$name.blade"
    "$cc" --mode=dev "$fixture/$name.blade" "$fixture/native/$name.blade" "$fixture"/lib/*.blade -o "$d/short-$name"
    verify_both 8 "$d/short-$name" 2>"$d/log"
    grep -Fq "native CFG peak requires $wide bytes" "$d/log"
    change "(stack $wide)" "(stack $compact)" <"bench/blade/$name.blade" >"$d/exact"
    "$cc" build "$d/exact" "$fixture/native/$name.blade" "$fixture"/lib/*.blade -o "$d/exact-$name"
    verify_both 0 "$d/exact-$name"
    lower_bound "$fn" stack <"$d/exact" >"$fixture/$name.blade"
    native "$name" --checked --compare-c 2>"$d/log"
    grep -Fq 'native CFG peak requires' "$d/log"
    grep -Exq "$name +refused +- +- +- +-" "$d/output"
    grep -Fxq '0/1 checksums verified, 1 refused' "$d/output"
    rows=$((rows+1))
done
# A compiler error other than an audit refusal must publish no table.
: >"$fixture/mini_compile.blade"
expect_status 1 native mini_compile --checked 2>"$d/log"
[ ! -s "$d/output" ]
printf 'scoreboard_rows=%d\n' "$rows"
