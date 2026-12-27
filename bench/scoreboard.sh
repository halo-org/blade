#!/bin/sh
# Cold seed chain, byte-checked self-compiles and optional native and V8 suites.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) . "${0%/*}/metrics.sh" ;; *) . ./metrics.sh ;; esac
bench_root

die() { printf 'scoreboard: %s\n' "$*" >&2; exit 1; }
samples=3
cache=no
native=no
native_mode=--mode=release
compare=no
wasm=no
format=table
cpu=${CPU:-auto}
while [ "$#" -gt 0 ]; do
    case $1 in
        --cpu) shift; cpu=${1:-} ;;
        --samples) shift; samples=${1:-} ;;
        --cache) cache=yes ;;
        --native) native=yes ;;
        --checked) native=yes; native_mode=build ;;
        --compare-c) native=yes; compare=yes ;;
        --wasm32) wasm=yes ;;
        --csv) format=csv ;;
        --json) format=json ;;
        -h|--help)
            printf '%s\n' \
                'Usage: bench/scoreboard.sh [--cpu ID] [--samples N] [--cache] [--native] [--checked] [--compare-c] [--wasm32] [--csv|--json]' \
                'Rebuild from seeds in a new directory. Pin to first allowed CPU if possible.' \
                'Cold bootstrap: one run (Linux uptime, 10 ms resolution), both fixed points.' \
                'Self-compile and verify: median of N runs (default 3), monotonic wall clock.' \
                'dev and release use raw modes. build includes the machine check.' \
                'Each compiler must reproduce itself. verify checks the build image separately.' \
                'app_build wc_mean_16: median of N samples, in ms per checked wc build.' \
                'Each sample averages 16 builds including process startup and output.' \
                'Byte comparisons follow each sample. Strict audit and execution are untimed.' \
                '--cache: time Release rebuilds after priming a private proof cache.' \
                '--native: raw --mode=release, no final audit (8 workloads, warmup + 5 samples; 800 MB).' \
                '--checked: run native workloads with blade build instead. No timings on audit refusal.' \
                'Native sections: native (raw), native_build (checked), native_refused.' \
                '--compare-c: include native workloads, GCC -O3 times and GCC ms / Blade ms.' \
                '--wasm32: compare 8 canonical modules with Clang -Oz in V8 (Node, Wasm linker).' \
                'LOC includes blanks. Skip build/, tmp/, symlinks and hidden paths.' \
                'Blade-only mode needs no Python, C compiler or Node.'
            exit 0 ;;
        *) die "unknown option: $1 (try --help)" ;;
    esac
    [ "$#" -gt 0 ] || die 'missing option value'
    shift
done
case $samples in ''|0*|*[!0-9]*|???*) die 'expected 1..99 samples' ;; esac
pin_cpu

require() { command -v "$1" >/dev/null 2>&1 || die "missing executable: $1"; }
if [ "$compare" = yes ]; then require gcc; fi
if [ "$wasm" = yes ]; then require node; require "${CLANG:-clang}"; fi

mkdir -p build
workspace build score

# No prior executable is required or consulted. As in test.sh, keep 08
# and 09 fractional uptime fields from being interpreted as octal.
uptime_ms() {
    IFS=' .' read -r sec frac rest </proc/uptime || return 1
    printf '%s\n' "$((sec * 1000 + (1$frac - 100) * 10))"
}
start=$(uptime_ms)
./bootstrap.sh "$tmp" >&2
end=$(uptime_ms)
[ "$end" -gt "$start" ] || die 'invalid bootstrap interval'
build_timer "$tmp/blade_rel" "$tmp/timer"

# Include process startup and output, not byte comparisons. The checked
# compiler must reproduce itself, not the raw Release image.
time_image() {
    action=$1 mode=$2 image=$3
    shift 3
    batch=1 reference=$image
    if [ "$action" = app_build ]; then batch=16; reference=$tmp/wc; fi
    times= i=0
    while [ "$i" -lt "$samples" ]; do
        output=$tmp/output-$mode-$i
        j=0
        t0=$("$tmp/timer")
        while [ "$j" -lt "$batch" ]; do
            if [ "$action" = verify ]; then
                "$image" verify "$image"
            else
                "$image" "$@" -o "$output-$j"
            fi >"$tmp/log" 2>&1 || {
                cat "$tmp/log" >&2
                die "$mode $action failed"
            }
            j=$((j+1))
        done
        t1=$("$tmp/timer")
        if [ "$action" != verify ]; then
            while [ "$j" -gt 0 ]; do
                j=$((j-1))
                cmp "$reference" "$output-$j" >&2
            done
        fi
        if [ "$mode" = release_cached ]; then cmp "$tmp/hits" "$tmp/log" >&2; fi
        uint "$t0" && uint "$t1" && [ "$t1" -gt "$t0" ] || die "invalid $action interval"
        times="$times $(((t1 - t0 + batch/2) / batch))"
        i=$((i+1))
    done
    elapsed=$(median_ns $times)
    size=$(file_bytes "$reference")
    duration=$(ms "$elapsed")
    printf '%s %s %s %s - %d\n' "$action" "$mode" "$size" "$duration" "$samples" >>"$tmp/rows"
}

# Collect first, so a bad image, nonzero benchmark exit or truncated
# native report cannot leave a plausible-looking partial CSV/JSON file.
printf 'bootstrap cold - %s - 1\n' "$((end - start))" >"$tmp/rows"
seed_bytes=0
for stage in hex0 asm0 lisp0 blade0 blade1 blade_rel; do
    size=$(file_bytes "$tmp/$stage") || die "invalid size for $stage"
    case $stage in hex0|asm0) seed_bytes=$((seed_bytes + size)) ;; esac
    printf 'stage %s %s - - -\n' "$stage" "$size" >>"$tmp/rows"
done
printf 'stage hex0+asm0 %s - - -\n' "$seed_bytes" >>"$tmp/rows"
time_image self_compile dev "$tmp/blade1" --mode=dev src/*.blade
time_image self_compile release "$tmp/blade_rel" --mode=release src/*.blade
if [ "$cache" = yes ]; then
    mkdir "$tmp/src"
    cp src/*.blade "$tmp/src/"
    set -- "$tmp"/src/*.blade
    printf 'cache miss: %s\n' "$@" >"$tmp/misses"
    printf 'cache hit: %s\n' "$@" >"$tmp/hits"
    "$tmp/blade_rel" --mode=release --cache "$@" -o "$tmp/cold" 2>"$tmp/log"
    cmp "$tmp/misses" "$tmp/log" >&2
    cmp "$tmp/blade_rel" "$tmp/cold" >&2
    time_image self_compile release_cached "$tmp/blade_rel" --mode=release --cache "$@"
fi

set -- src/*.blade
"$tmp/blade1" build "$@" -o "$tmp/checked" >&2
time_image self_compile build "$tmp/checked" build "$@"
time_image verify build "$tmp/checked"

# Amortize the timer launch over distinct processes, not in-process compilations.
set -- --std=LinuxHost examples/wc.blade
"$tmp/checked" audit --strict "$@" >"$tmp/wc-audit" || {
    cat "$tmp/wc-audit" >&2
    die 'wc strict audit failed'
}
grep -q ' unproved_export_clauses=0 ' "$tmp/wc-audit" || die 'wc public contract audit failed'
"$tmp/blade1" build "$@" -o "$tmp/wc"
"$tmp/checked" verify "$tmp/wc"
printf 'a b\n' >"$tmp/in"
printf '1 2 4\n' >"$tmp/expected"
"$tmp/wc" <"$tmp/in" >"$tmp/actual"
cmp "$tmp/expected" "$tmp/actual" >&2
time_image app_build wc_mean_16 "$tmp/checked" build "$@"
set -- src/*.blade

# Count the same two projections as the compiler contract audit. Only the
# public view compacts headers and includes the transitive trust lines.
"$tmp/blade_rel" core "$@"
"$tmp/blade_rel" audit "$@" >"$tmp/public"
"$tmp/blade_rel" --mode=release src/lex.blade src/parse.blade src/fmt.blade \
    test/blade/headers.blade -o "$tmp/headers"
for src do "$tmp/headers" <"$src"; done >"$tmp/specs"
count() { printf '%s %s - - - - %s\n' "$@" >>"$tmp/rows"; }
count_lines() {
    section=$1 key=$2 total=0
    shift 2
    if [ "$#" -gt 0 ]; then
        wc -l "$@" >"$tmp/lines"
        # The last row is the total for multiple inputs, or the sole file.
        rows=0
        while read -r n path; do
            uint "$n" || die "bad line count for $key"
            total=$n rows=$((rows+1))
        done <"$tmp/lines"
        [ "$rows" -eq "$(($# + ($# > 1)))" ] || die "incomplete line counts for $key"
    fi
    count "$section" "$key" "$total"
}
count_lines audit total_src_loc "$@"
modules=0 trusts=0 contracts=0
while read -r tag rest; do
    case $tag in
        module) modules=$((modules+1)) ;;
        trust)
            case $rest in *'(external '*|*'(ambiguous '*) die "invalid trust: $rest" ;; esac
            trusts=$((trusts+1)) ;;
        '(fn')
            case $rest in
                *'(spec '*) contracts=$((contracts+1)) ;;
                *) die "missing spec: $rest" ;;
            esac ;;
    esac
done <"$tmp/public"
[ "$modules:$trusts" = "$#:$#" ] && [ "$contracts" -gt 0 ] || die 'invalid public audit'
count audit modules "$modules"
count audit exported_contracts "$contracts"
count_lines audit public_trust_view_lines "$tmp/public"
count_lines audit spec_audit_lines "$tmp/specs"

# Group source paths for wc. Skip symlinks and hidden directories.
# Both .S and .asm count as assembly.
sources() {
    for path in "$1"/*; do
        case $path in ./build|./tmp) continue ;; esac
        [ ! -L "$path" ] || continue
        if [ -d "$path" ]; then
            sources "$path"
        elif [ -f "$path" ]; then
            case $path in
                *.S) ext=asm ;;
                *.py) ext=python ;;
                *.blade|*.lisp|*.asm|*.hex|*.ebnf|*.c|*.h) ext=${path##*.} ;;
                *) continue ;;
            esac
            case $path in *'
'*) die 'newline in source path' ;; esac
            printf '%s\n' "$path" >>"$tmp/files-$ext"
        fi
    done
}
sources .
count_lines loc boot.lisp boot/boot.lisp
for ext in blade lisp asm hex ebnf c h python; do
    set --
    if [ -f "$tmp/files-$ext" ]; then
        while IFS= read -r path; do set -- "$@" "$path"; done <"$tmp/files-$ext"
    fi
    count_lines loc "$ext" "$@"
done

native_row() {
    ratio=${6:--}
    printf '%s %s %s %s %s 5 - %s %s\n' "$native_section" "$1" "$2" "$3" "$4" "${5:--}" "${ratio%x}" >>"$tmp/rows"
}
refused_row() { printf 'native_refused %s - - - -\n' "$1" >>"$tmp/rows"; }
if [ "$native" = yes ]; then
    native_rows "$tmp/blade_rel" 1 "$native_mode" >"$tmp/native"
    [ ! -s "$tmp/native" ] || die 'unexpected output from native tools'
fi

if [ "$wasm" = yes ]; then
    # The V8 suite compares live output bytes as well as each checksum and
    # requires identical Wasm encodings from stage zero, Dev and Release.
    (cd test/wasm32_native && node canonical.mjs "../../$tmp") >"$tmp/wasm"
    node -e '
        const rows = require("fs").readFileSync(0, "utf8").trim().split("\n").map(JSON.parse);
        const summary = rows.pop();
        if (summary.v8_checksums !== 8 || !summary.stage0_dev_release_equal || rows.length !== 8)
            throw Error("incomplete Wasm suite");
        for (const r of rows)
            console.log("wasm32", r.name, r.bytes, "-", r.checksum, "- - - -", r.clang_Oz_bytes);
        console.log("wasm32 total", summary.bytes, "- - - - - -", summary.clang_Oz_bytes);
    ' <"$tmp/wasm" >>"$tmp/rows"
fi

# Keep the original seven CSV columns first. Counts represent contracts,
# modules or physical lines, not bytes or timings. Missing JSON values are null.
columns='section name bytes ms checksum samples cpu count fixed_point gcc_O3_ms speedup clang_Oz_bytes'
row='%-13s %-23s %8s %8s %13s %16s %7s'
case $format in
    json) printf '[' ;;
    csv) (set -- $columns; IFS=,; printf '%s\n' "$*") ;;
    table)
        printf 'Blade scoreboard  CPU: %s  Dev/Release fixed points: exact' "$cpu"
        if [ "$native" = yes ]; then printf '  Native: %s' "$native_label"; fi
        printf '\n'
        printf "$row" section name count bytes ms checksum samples
        if [ "$compare" = yes ]; then printf ' %13s %9s' gcc-O3-ms speedup; fi
        if [ "$wasm" = yes ]; then printf ' %14s' clang-Oz-bytes; fi
        printf '\n' ;;
esac
sep=
while read -r section name bytes elapsed hash n total gcc ratio clang; do
    if [ "$format" = table ]; then
        printf "$row" "$section" "$name" "${total:--}" "$bytes" "$elapsed" "$hash" "$n"
        if [ "$compare" = yes ]; then
            case $ratio in ''|-) ratio=- ;; *) ratio=${ratio}x ;; esac
            printf ' %13s %9s' "${gcc:--}" "$ratio"
        fi
        if [ "$wasm" = yes ]; then printf ' %14s' "${clang:--}"; fi
        printf '\n'
        continue
    fi
    fixed=-
    if [ "$section" = self_compile ]; then fixed=true; fi
    set -- "$section" "$name" "$bytes" "$elapsed" "$hash" "$n" "$cpu" "$total" \
        "$fixed" "$gcc" "$ratio" "$clang"
    if [ "$format" = json ]; then printf '%s\n  {' "$sep"; sep=,; fi
    comma=
    for key in $columns; do
        value=$1; shift
        if [ "$value" = - ]; then value=; fi
        if [ "$format" = json ]; then
            case $key in
                section|name|checksum|cpu) if [ -n "$value" ]; then value="\"$value\""; fi ;;
            esac
            printf '%s"%s":%s' "$comma" "$key" "${value:-null}"
        else
            printf '%s%s' "$comma" "$value"
        fi
        comma=,
    done
    if [ "$format" = json ]; then printf '}'; else printf '\n'; fi
done <"$tmp/rows"
if [ "$format" = json ]; then printf '\n]\n'; fi
if [ "$format" = table ]; then
    if [ "$native" = yes ]; then printf '%s\n' "$native_summary"; fi
    if [ "$wasm" = yes ]; then printf 'V8: 8/8 checksums and stage-0/Dev/Release encodings verified\n'; fi
fi
