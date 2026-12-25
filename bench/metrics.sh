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
