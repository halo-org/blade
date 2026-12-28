bench_root() {
    case $0 in */*) . "${0%/*}/../test/blade/check_common.sh" ;; *) . ../test/blade/check_common.sh ;; esac
    check_root ..
}

workspace() {
    check_workspace "$1/$2.XXXXXXXX"
    tmp=$d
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

build_control() {
    cc=$1 dest=$2; shift 2
    "$cc" build --std test/blade/support.blade test/runner/process.blade \
        test/runner/fixtures.blade test/runner/workspace.blade test/runner/boot_files.blade \
        test/runner/tree.blade bench/control.blade "$@" -o "$dest"
}
