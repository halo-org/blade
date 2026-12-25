#!/bin/sh
# Cold seed chain, byte-checked self-compiles and optional native and V8 suites.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/.." ;; *) cd .. ;; esac

die() { printf 'scoreboard: %s\n' "$*" >&2; exit 1; }
samples=3
native=no
compare=no
wasm=no
format=table
cpu=${CPU:-auto}
while [ "$#" -gt 0 ]; do
    case $1 in
        --cpu) shift; cpu=${1:-} ;;
        --samples) shift; samples=${1:-} ;;
        --native) native=yes ;;
        --compare-c) native=yes; compare=yes ;;
        --wasm32) wasm=yes ;;
        --csv) format=csv ;;
        --json) format=json ;;
        -h|--help)
            printf '%s\n' \
                'Usage: bench/scoreboard.sh [--cpu ID] [--samples N] [--native] [--compare-c] [--wasm32] [--csv|--json]' \
                'Rebuild from seeds in a new directory. Pin to first allowed CPU if possible.' \
                'Cold bootstrap: one run (Linux uptime, 10 ms resolution), both fixed points.' \
                'Self-compile: median of N runs per mode (default 3), monotonic wall clock.' \
                '--native: run 8 checksum-checked workloads (warmup + 5 samples; 800 MB).' \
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
case $samples in ''|0*|*[!0-9]*|???*) die 'expected 1..99 self-compile samples' ;; esac
case $cpu in
    auto)
        cpu=unpinned
        if command -v taskset >/dev/null 2>&1; then
            first=$(awk '/^Cpus_allowed_list:/ {sub(/[-,].*/, "", $2); print $2}' /proc/self/status)
            if taskset -pc "$first" $$ >/dev/null 2>&1; then cpu=$first; fi
        fi ;;
    ''|0?*|*[!0-9]*) die 'expected a CPU number' ;;
    *) taskset -pc "$cpu" $$ >/dev/null || die "cannot pin CPU $cpu" ;;
esac

require() { command -v "$1" >/dev/null 2>&1 || die "missing executable: $1"; }
if [ "$compare" = yes ]; then require gcc; fi
if [ "$wasm" = yes ]; then require node; require "${CLANG:-clang}"; fi

mkdir -p build
tmp=$(mktemp -d build/score.XXXXXXXX)
trap 'rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM

# No prior executable is required or consulted. As in test.sh, keep 08
# and 09 fractional uptime fields from being interpreted as octal.
uptime_ms() {
    IFS=' .' read -r sec frac rest </proc/uptime
    printf '%s\n' "$((sec * 1000 + (1$frac - 100) * 10))"
}
start=$(uptime_ms)
./bootstrap.sh "$tmp" >&2
end=$(uptime_ms)
[ "$end" -gt "$start" ] || die 'invalid bootstrap interval'
"$tmp/blade_rel" --mode=release bench/blade/timer.blade bench/blade/lib/timing.blade -o "$tmp/timer"

# Median wall time including process startup and output. Compare every
# image against the same-mode compiler, outside the measured interval.
self_compile() {
    i=0
    : >"$tmp/ns"
    while [ "$i" -lt "$samples" ]; do
        t0=$("$tmp/timer")
        "$tmp/$2" --mode="$1" src/*.blade -o "$tmp/output-$1-$i"
        t1=$("$tmp/timer")
        cmp "$tmp/$2" "$tmp/output-$1-$i" >&2
        [ "$t1" -gt "$t0" ] || die 'invalid self-compile interval'
        printf '%s\n' "$((t1 - t0))" >>"$tmp/ns"
        i=$((i+1))
    done
    awk -v mode="$1" -v size="$(wc -c <"$tmp/$2")" '{
        for (j=NR; j>1 && t[j-1]>$1; --j) t[j]=t[j-1]
        t[j]=$1+0
    } END {
        median=(t[int((NR+1)/2)]+t[int((NR+2)/2)])/2000000
        printf "self_compile %s %s %.6f - %d\n", mode, size, median, NR
    }' "$tmp/ns" >>"$tmp/rows"
}

# Collect first, so a bad image, nonzero benchmark exit or truncated
# native report cannot leave a plausible-looking partial CSV/JSON file.
printf 'bootstrap cold - %s - 1\n' "$((end - start))" >"$tmp/rows"
for stage in hex0 asm0 lisp0 blade0 blade1 blade_rel; do
    size=$(wc -c <"$tmp/$stage")
    [ "$size" -gt 0 ] || die "empty stage $stage"
    printf 'stage %s %s - - -\n' "$stage" "$size" >>"$tmp/rows"
done
seed_bytes=$(($(wc -c <"$tmp/hex0") + $(wc -c <"$tmp/asm0")))
printf 'stage hex0+asm0 %s - - -\n' "$seed_bytes" >>"$tmp/rows"
self_compile dev blade1
self_compile release blade_rel

# Count the same two projections as the compiler contract audit. Only the
# public view compacts headers and includes the transitive trust lines.
set -- src/*.blade
"$tmp/blade_rel" core "$@"
"$tmp/blade_rel" audit "$@" >"$tmp/public"
"$tmp/blade_rel" --mode=release src/lex.blade src/parse.blade src/fmt.blade \
    test/blade/headers.blade -o "$tmp/headers"
for src do "$tmp/headers" <"$src"; done >"$tmp/specs"
awk 'END {print "audit total_src_loc - - - -", NR}' "$@" >>"$tmp/rows"
awk -v modules="$#" '
    $1=="module" { n++ }
    $1=="trust" { trust++ }
    $1=="(fn" { if (/[(]spec /) contracts++; else bad=1 }
    $1=="trust" && /[(](external|ambiguous) / { bad=1 }
    END {
        if (bad || n!=modules || trust!=n || !contracts) exit 1
        print "audit modules - - - -", n
        print "audit exported_contracts - - - -", contracts
        print "audit public_trust_view_lines - - - -", NR
    }' "$tmp/public" >>"$tmp/rows" || die 'invalid public audit'
printf 'audit spec_audit_lines - - - - %s\n' "$(wc -l <"$tmp/specs")" >>"$tmp/rows"

# Count physical lines in the checkout without git, find or a generated
# manifest. Skip symlinks and hidden directories. Include assembly fixtures.
sources() {
    for path in "$1"/*; do
        case $path in ./build|./tmp) continue ;; esac
        [ ! -L "$path" ] || continue
        if [ -d "$path" ]; then
            sources "$path"
        elif [ -f "$path" ]; then
            case $path in
                *.blade|*.lisp|*.asm|*.S|*.hex|*.ebnf|*.c|*.h|*.py) printf '%s\n' "$path" ;;
            esac
        fi
    done
}
sources . >"$tmp/files"
awk -F '[.]' '
    {
        file=$0; ext=($NF=="S" ? "asm" : $NF); n=0
        while ((status=getline line <file)>0) n++
        if (status<0) exit 1
        close(file)
        if (file=="./boot/boot.lisp") print "loc boot.lisp - - - -", n
        lines[ext]+=n
    }
    END {
        k=split("blade lisp asm hex ebnf c h py", keys, " ")
        for (i=1; i<=k; i++) print "loc", (keys[i]=="py" ? "python" : keys[i]), "- - - -", lines[keys[i]]+0
    }' "$tmp/files" >>"$tmp/rows"

if [ "$native" = yes ]; then
    # Auto inherits our single-CPU affinity when pinned.
    set -- --trials 1
    if [ "$compare" = yes ]; then set -- "$@" --compare-c; fi
    CPU=auto BLADE_REL="$tmp/blade_rel" bench/run_native.sh "$@" >"$tmp/native"
    exec 3<"$tmp/native"
    read -r label actual rest <&3
    [ "$label $actual" = "CPU: $cpu" ] || die 'native CPU mismatch'
    read -r header <&3
    [ "$header" ] || die 'missing native column names'
    passed=0
    while read -r expected sum; do
        read -r name size ms hash ref ratio extra <&3 || die "missing $expected"
        [ "$name:$hash:$extra" = "$expected:$sum:" ] || die "invalid result for $expected"
        case $compare:$ref:$ratio in
            no::|yes:?*:?*x) ;;
            *) die "invalid reference columns for $expected" ;;
        esac
        printf 'native %s %s %s %s 5 - %s %s\n' "$name" "$size" "$ms" "$hash" \
            "${ref:--}" "${ratio%x}" >>"$tmp/rows"
        passed=$((passed+1))
    done <bench/blade/checksums.txt
    read -r summary <&3
    [ "$passed:$summary" = '8:8/8 checksums verified' ] || die 'incomplete native suite'
    exec 3<&-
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
awk -v fmt="$format" -v cpu="$cpu" -v native="$native" -v compare="$compare" -v wasm="$wasm" '
    function missing(v) { return v=="-" || v=="" }
    function json(v, key) {
        if (missing(v)) return "null"
        if (key=="section" || key=="name" || key=="checksum" || key=="cpu") return "\"" v "\""
        return v
    }
    function emit(header,    i,k,v) {
        if (fmt=="json") printf "%s\n  {", NR==1 ? "" : ","
        for (i=1; i<=n; i++) {
            k=keys[i]; v=header ? k : values[k]
            if (fmt=="json") printf "%s\"%s\":%s", i==1 ? "" : ",", k, json(v,k)
            else printf "%s%s", i==1 ? "" : ",", missing(v) ? "" : v
        }
        if (fmt=="json") printf "}"
        else print ""
    }
    BEGIN {
        n=split("section name bytes ms checksum samples cpu count fixed_point gcc_O3_ms speedup clang_Oz_bytes", keys)
        row="%-13s %-23s %8s %8s %13s %16s %7s"
        if (fmt=="json") printf "["
        else if (fmt=="csv") emit(1)
        else {
            print "Blade scoreboard  CPU: " cpu "  Dev/Release fixed points: exact"
            printf row, "section", "name", "count", "bytes", "ms", "checksum", "samples"
            if (compare=="yes") printf " %13s %9s", "gcc-O3-ms", "speedup"
            if (wasm=="yes") printf " %14s", "clang-Oz-bytes"
            print ""
        }
    }
    {
        if (fmt=="table") {
            printf row, $1,$2,(missing($7) ? "-" : $7),$3,$4,$5,$6
            if (compare=="yes") printf " %13s %9s", (missing($8) ? "-" : $8), (missing($9) ? "-" : $9 "x")
            if (wasm=="yes") printf " %14s", (missing($10) ? "-" : $10)
            print ""
        } else {
            for (i=1; i<=6; i++) values[keys[i]]=$i
            values["cpu"]=cpu; values["count"]=$7
            values["fixed_point"]=($1=="self_compile" ? "true" : "-")
            values["gcc_O3_ms"]=$8; values["speedup"]=$9; values["clang_Oz_bytes"]=$10
            emit(0)
        }
    }
    END {
        if (fmt=="json") print "\n]"
        if (fmt=="table" && native=="yes") print "8/8 checksums verified"
        if (fmt=="table" && wasm=="yes") print "V8: 8/8 checksums and stage-0/Dev/Release encodings verified"
    }' "$tmp/rows"
