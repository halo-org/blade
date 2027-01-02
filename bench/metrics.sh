#!/bin/sh
case $0 in
    */metrics.sh) exec "${0%/*}/check_report.sh" "$@" ;;
    metrics.sh) exec ./check_report.sh "$@" ;;
esac
bench_root() {
    case $0 in */*) . "${0%/*}/../test/blade/check_common.sh" ;; *) . ../test/blade/check_common.sh ;; esac
    check_root ..
}

help_page() {
    while IFS= read -r line; do printf '%s\n' "$line"; done <"bench/$1.help"
    exit "${2:-0}"
}

help_only() {
    [ "$2" -eq 1 ] || help_page "$1" 1 >&2
    help_page "$1"
}

die() { printf '%s: %s\n' "$tool" "$*" >&2; exit 1; }

bench_options() {
    bench_root
    tool=$1 cpu=${CPU:-auto} wasm=no; shift
    argc=$#
    while [ "$#" -gt 0 ]; do
        case $1 in
            --cpu)
                [ "$#" -ge 2 ] || die 'missing CPU number'
                cpu=$2; shift ;;
            --wasm32) wasm=yes ;;
            -h|--help) help_only "${tool#run_}" "$argc" ;;
        esac
        shift
    done
}

# Auto pinning is optional. An explicit CPU request must succeed.
pin_cpu() {
    case $cpu in
        auto)
            cpu=unpinned
            [ -r /proc/self/status ] || return 0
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

prepare_benchmark() {
    pin_cpu
    [ -d build ] || mkdir -p build
    check_workspace "build/$1.XXXXXXXX"
}

build_control() {
    cc=$1 dest=$2; shift 2
    "$cc" --internal-release --std test/blade/support.blade test/runner/process.blade \
        test/runner/fixtures.blade test/runner/workspace.blade test/runner/boot_files.blade \
        test/runner/tree.blade bench/control.blade "$@" -o "$dest" &&
        "$cc" verify "$dest"
}
