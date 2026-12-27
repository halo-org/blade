# Run the driver from the repository root. Resolve relative PATH entries
# (including empty entries) before changing directories.
bench_root() {
    pending=$PATH: absolute=
    while [ -n "$pending" ]; do
        part=${pending%%:*}; pending=${pending#*:}
        case $part in /*) ;; *) part=$PWD/$part ;; esac
        absolute=${absolute:+$absolute:}$part
    done
    export PATH="$absolute"
    case $0 in */*) cd "${0%/*}/.." ;; *) cd .. ;; esac || exit $?
}

# Defer signals until the parent knows the directory to remove. Keep
# the scratch directory private even under a permissive caller umask.
workspace() {
    interrupted=0
    trap 'interrupted=1' HUP INT TERM
    tmp=$(trap '' HUP INT TERM; umask 077; mktemp -d "$1/$2.XXXXXXXX") || exit $?
    trap 'trap "" HUP INT TERM; rm -rf "$tmp" || exit 1' 0
    trap 'exit 1' HUP INT TERM
    [ "$interrupted" -eq 0 ] || exit 1
}

# Require canonical decimals small enough for signed shell arithmetic.
uint() {
    case $1 in ''|0?*|*[!0-9]*) return 1 ;; esac
    [ "${#1}" -le 18 ]
}

file_bytes() {
    bytes=$(wc -c <"$1") || return 1
    uint "$bytes" && [ "$bytes" -gt 0 ] || return 1
    printf '%s\n' "$bytes"
}

# Auto pinning is optional. An explicit CPU request must succeed.
pin_cpu() {
    case $cpu in
        auto)
            cpu=unpinned
            command -v taskset >/dev/null 2>&1 || return 0
            while read -r key list rest; do
                [ "$key" = Cpus_allowed_list: ] || continue
                first=${list%%[,-]*}
                if taskset -pc "$first" $$ >/dev/null 2>&1; then cpu=$first; fi
                break
            done </proc/self/status ;;
        ''|0?*|*[!0-9]*) die 'expected a CPU number' ;;
        *) taskset -pc "$cpu" $$ >/dev/null || die "cannot pin CPU $cpu" ;;
    esac
}

# The same checked helper clocks the compiler and validates kernel records.
build_timer() {
    metrics=$2
    "$1" build --std bench/metrics.blade bench/blade/lib/timing.blade -o "$metrics"
}

median_ns() { "$metrics" median "$@"; }
decimal3() { "$metrics" decimal3 "$1"; }
ratio3() { "$metrics" ratio3 "$1" "$2"; }

# Private rows: section name bytes ms checksum samples [count gcc_ms speedup clang_bytes].
# Stage the complete report before publishing even its header.
render() {
    "$metrics" render "$1" "$cpu" "$compare" "$2" <"$tmp/rows" >"$tmp/report"
}

# BLADETV1 has no names. Derive labels from canonical declarations, not
# the audit stream, and use them only for byte-identical self-compiles.
compiler_names() {
    for file in src/*.blade; do
        grep -e '^(module ' -e '^  (fn ' "$file" || return 1
    done >"$tmp/decls" || return 1
    while read -r tag name rest; do
        case $tag in
            '(module') module=$name ;;
            '(fn') printf '%s.%s\n' "$module" "$name" || return 1 ;;
        esac
    done <"$tmp/decls"
}

label() {
    uint "$id" && [ "$id" -gt 0 ] && [ "$id" -le "$#" ] || return 1
    shift "$((id - 1))"
    printf '%s\n' "$1"
}

self_profile() {
    compiler=$1 mode=$2 image=$3
    shift 3
    "$compiler" --mode="$mode" src/*.blade -o "$tmp/self-$mode"
    cmp "$image" "$tmp/self-$mode" >&2
    "$tmp/profile" "$image" "$@" >"$tmp/$mode"
}

# NUL frames each trial independently. A missing line in one trial cannot
# be made up by a second line in another, even if the checksums agree.
measure() {
    i=0
    while [ "$i" -lt "$trials" ]; do
        "$@" || die "$name: $1 failed on trial $((i+1))"
        printf '\0'
        i=$((i+1))
    done
}

# Both drivers check the same samples. Never substitute a raw image for a
# refused build, or report GCC timings for a workload we could not measure.
native_rows() {
    compiler=$1 trials=$2 mode=$3 workload=${4:-}
    case $mode in
        build) native_label='build (checked)' native_section=native_build ;;
        --mode=release) native_label='--mode=release (raw, no final audit)' native_section=native ;;
    esac
    passed=0 refused=0 total=0
    seen=' '
    while read -r name expected; do
        case $name in ''|*[!a-z0-9_]*) die "invalid workload: $name" ;; esac
        case $seen in *" $name "*) die "duplicate workload: $name" ;; esac
        case $expected in ''|*[!a-f0-9]*) die "$name: invalid checksum" ;; esac
        [ "${#expected}" -eq 16 ] || die "$name: invalid checksum length"
        seen="$seen$name "
        total=$((total+1))
        [ -z "$workload" ] || [ "$workload" = "$name" ] || continue
        image=$tmp/native-$name
        "$compiler" "$mode" "bench/blade/$name.blade" "bench/blade/native/$name.blade" \
            bench/blade/lib/*.blade -o "$image" || {
            [ "$mode:$?" = build:8 ] && [ ! -e "$image" ] && [ ! -L "$image" ] ||
                die "$name: compilation failed"
            printf 'native_refused %s - - - -\n' "$name" >>"$tmp/rows"
            refused=$((refused+1))
            continue
        }
        size=$(file_bytes "$image")
        measure "$image" >"$tmp/samples"
        if [ "$compare" = yes ]; then
            gcc -O3 -std=c11 bench/ref_c/main.c "bench/ref_c/$name.c" -o "$tmp/ref-$name"
            measure "$tmp/ref-$name" "$name" gcc-O3 0 --csv >>"$tmp/samples"
        fi
        "$metrics" native "$native_section" "$name" "$expected" "$size" "$trials" "$compare" \
            <"$tmp/samples" >>"$tmp/rows" || die "expected $name $expected"
        passed=$((passed+1))
    done <bench/blade/checksums.txt
    [ -z "$name$expected" ] || die 'truncated checksum list'
    [ "$total" -eq 8 ] || die "expected 8 workloads, got $total"
    if [ -n "$workload" ]; then total=1; fi
    [ "$((passed+refused))" -eq "$total" ] || die "unknown workload: $workload"
    native_summary="$passed/$total checksums verified"
    if [ "$refused" -gt 0 ]; then native_summary="$native_summary, $refused refused"; fi
}
