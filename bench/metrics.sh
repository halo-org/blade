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
