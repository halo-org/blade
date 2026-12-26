# Sourced by benchmark drivers running from the repository root.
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

workspace() {
    tmp=$(mktemp -d "$1/$2.XXXXXXXX")
    trap 'rm -rf "$tmp"' 0
    trap 'exit 1' HUP INT TERM
}

# BLADETV1 has no names. Derive labels from canonical declarations, not
# the audit stream, and use them only for byte-identical self-compiles.
compiler_names() {
    for file in src/*.blade; do
        grep -e '^(module ' -e '^  (fn ' "$file" || return 1
    done >"$tmp/decls"
    while read -r tag name rest; do
        case $tag in
            '(module') module=$name ;;
            '(fn') printf '%s.%s\n' "$module" "$name" ;;
        esac
    done <"$tmp/decls"
}
label() { shift "$((id - 1))"; printf '%s\n' "$1"; }

self_profile() {
    compiler=$1 mode=$2 image=$3
    shift 3
    "$compiler" --mode="$mode" src/*.blade -o "$tmp/self"
    cmp "$image" "$tmp/self" >&2
    "$tmp/profile" "$image" "$@" >"$tmp/$mode"
}

# Parse a complete Blade line or C CSV record. Both drivers report ms
# with six decimal places. Keep checksums as strings, even with leading zeros.
sample_ns() {
    set -f
    line=$("$@") || die "$name: $1 failed on trial $((i+1))"
    case $line in *'
'*) die "$name: too many result lines" ;; esac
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
        *.??????) ns=$((${time%.*} * 1000000 + 1${time#*.} - 1000000)) ;;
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

# Both drivers consume the same checked measurements. Format each trial
# median through native_row instead of reparsing run_native's table.
native_rows() {
    compiler=$1 trials=$2
    passed=0
    seen=' '
    while read -r name expected; do
        case $name in ''|*[!a-z0-9_]*) die "invalid workload: $name" ;; esac
        case $seen in *" $name "*) die "duplicate workload: $name" ;; esac
        seen="$seen$name "
        "$compiler" --mode=release "bench/blade/$name.blade" "bench/blade/native/$name.blade" \
            bench/blade/lib/*.blade -o "$tmp/native-$name" || die "$name: compilation failed"
        elapsed=$(measure "$tmp/native-$name")
        set -- "$name" "$(wc -c <"$tmp/native-$name")" "$(ms "$elapsed")" "$expected"
        if [ "$compare" = yes ]; then
            gcc -O3 -std=c11 bench/ref_c/main.c "bench/ref_c/$name.c" -o "$tmp/ref"
            ref=$(measure "$tmp/ref" "$name" gcc-O3 0 --csv)
            set -- "$@" "$(ms "$ref")" "$(ratio3 "$ref" "$elapsed")x"
        fi
        native_row "$@"
        passed=$((passed+1))
    done <bench/blade/checksums.txt
    [ "$passed" -eq 8 ] || die "only ran $passed of 8 workloads"
}
