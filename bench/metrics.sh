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

build_timer() {
    "$1" --mode=release bench/blade/timer.blade bench/blade/lib/timing.blade -o "$2"
}

# Small samples. Find the middle ranks without an external sort. For
# even counts round the mean of the two middle samples to the nearest ns.
median_ns() {
    lower=$((($# + 1) / 2)) upper=$(($# / 2 + 1))
    for point do
        less=0 more=0
        for other do
            if [ "$other" -lt "$point" ]; then less=$((less + 1))
            elif [ "$other" -gt "$point" ]; then more=$((more + 1))
            fi
        done
        if [ "$less" -lt "$lower" ] && [ "$more" -lt "$upper" ]; then left=$point; fi
        if [ "$more" -lt "$lower" ] && [ "$less" -lt "$upper" ]; then right=$point; fi
    done
    printf '%s\n' "$(((left + right + 1) / 2))"
}

ms() { printf '%d.%06d' "$(($1 / 1000000))" "$(($1 % 1000000))"; }

# Format thousandths as decimal, including ratios rounded to three places.
decimal3() { printf '%d.%03d' "$(($1 / 1000))" "$(($1 % 1000))"; }
ratio3() { decimal3 "$((($1 * 1000 + $2 / 2) / $2))"; }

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

# Parse a complete Blade line or C CSV record. Both drivers report ms
# with six decimal places. Keep checksums as strings, even with leading zeros.
sample_ns() {
    set -f
    "$@" >"$tmp/sample" || die "$name: $1 failed on trial $((i+1))"
    {
        IFS= read -r line || die "$name: missing or truncated result"
        if IFS= read -r extra || [ -n "$extra" ]; then die "$name: extra result data"; fi
    } <"$tmp/sample" || return 1
    if [ "$#" = 1 ]; then
        set -- $line
        [ "$#" = 3 ] && [ "${2#ms=}" != "$2" ] || die "bad result: $line"
        time=${2#ms=} hash=$3
    else
        IFS=,
        set -- $line
        [ "$#" = 9 ] && [ "$2" = gcc-O3 ] || die "bad reference: $line"
        time=$6 hash=$5
    fi
    [ "$1:$hash" = "$name:$expected" ] || die "expected $name $expected, got $line"
    case $time in
        *[!0-9.]*|*.*.*|.*|0[0-9]*) die "bad time: $time" ;;
        *.??????)
            # Nine whole digits leave room for the speedup numerator.
            [ "${#time}" -le 16 ] || die "bad time: $time"
            ns=$((${time%.*} * 1000000 + 1${time#*.} - 1000000)) ;;
        *) die "bad time: $time" ;;
    esac
    [ "$ns" -gt 0 ] || die "bad time: $time"
    printf '%s\n' "$ns"
}
measure() {
    times= i=0
    while [ "$i" -lt "$trials" ]; do
        ns=$(sample_ns "$@") || return 1
        times="$times $ns"
        i=$((i+1))
    done
    median_ns $times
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
            refused_row "$name"
            refused=$((refused+1))
            continue
        }
        elapsed=$(measure "$image")
        size=$(file_bytes "$image")
        blade_ms=$(ms "$elapsed")
        set -- "$name" "$size" "$blade_ms" "$expected"
        if [ "$compare" = yes ]; then
            gcc -O3 -std=c11 bench/ref_c/main.c "bench/ref_c/$name.c" -o "$tmp/ref-$name"
            ref=$(measure "$tmp/ref-$name" "$name" gcc-O3 0 --csv)
            ref_ms=$(ms "$ref")
            speedup=$(ratio3 "$ref" "$elapsed")
            set -- "$@" "$ref_ms" "${speedup}x"
        fi
        native_row "$@"
        passed=$((passed+1))
    done <bench/blade/checksums.txt
    [ -z "$name$expected" ] || die 'truncated checksum list'
    [ "$total" -eq 8 ] || die "expected 8 workloads, got $total"
    if [ -n "$workload" ]; then total=1; fi
    [ "$((passed+refused))" -eq "$total" ] || die "unknown workload: $workload"
    native_summary="$passed/$total checksums verified"
    if [ "$refused" -gt 0 ]; then native_summary="$native_summary, $refused refused"; fi
}
