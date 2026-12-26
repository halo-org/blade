#!/bin/sh
# Cold by default. With --built DIR, use a previously bootstrapped pair.
# No tools beyond mkdir, rm and cmp after bootstrap.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
umask 077
d=build/dst-dag.$$
mkdir -p build
# Never clean up a pre-existing directory if mkdir fails.
interrupted=no
trap 'interrupted=yes' HUP INT TERM
mkdir "$d"
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
[ "$interrupted" = no ]
case $#:${1:-} in
    0:) bin=$d/boot; ./bootstrap.sh "$bin" ;;
    2:--built) bin=$2 ;;
    *) printf 'usage: %s [--built DIR]\n' "$0" >&2; exit 2 ;;
esac
cmp "$bin/blade1" "$bin/blade2"
cmp "$bin/blade_rel" "$bin/blade_rel2"
file=test/blade/dst_dag.blade
set -- test/blade/support.blade test/blade/dst.blade "$file"
for stage in blade1 blade_rel; do
    tool=$bin/$stage
    "$tool" check "$@"
    "$tool" core "$@"
    "$tool" fmt "$file" >"$d/fmt"
    cmp "$d/fmt" "$file"
    "$tool" audit "$file" >"$d/$stage.audit"
    "$tool" --mode=dev "$@" -o "$d/$stage.dev"
    "$tool" --mode=release "$@" -o "$d/$stage.release"
done
[ -s "$d/blade1.audit" ]
cmp "$d/blade1.audit" "$d/blade_rel.audit"
cmp "$d/blade1.dev" "$d/blade_rel.dev"
cmp "$d/blade1.release" "$d/blade_rel.release"
dev=$d/blade1.dev
rel=$d/blade_rel.release
"$dev" discover >"$d/dev"
"$rel" discover >"$d/rel"
cmp "$d/dev" "$d/rel"

# Binary traces: one Choice and one Event (ten LE words) per turn.
# Compare the first four mutant findings of each workload and clean edges.
traces=0
for workload in cache wal; do
    case $workload in
        cache) seeds='4 43 120 139' ;;
        wal) seeds='32 59 76 91' ;;
    esac
    for seed in 0 $seeds 18446744073709551615; do
        "$dev" replay "$workload" "$seed" >"$d/a"
        "$rel" replay "$workload" "$seed" >"$d/b"
        [ -s "$d/a" ]
        cmp "$d/a" "$d/b"
        traces=$((traces + 1))
    done
done
controls=0
reject() {
    rc=0
    "$rel" "$@" >"$d/rejected" || rc=$?
    if [ "$rc" -ne 2 ] || [ -s "$d/rejected" ]; then
        printf 'invalid replay accepted: %s (exit %d)\n' "$*" "$rc" >&2
        exit 1
    fi
    controls=$((controls + 1))
}
for seed in '' -1 18446744073709551616 3x; do reject replay cache "$seed"; done
reject replay unknown 4
reject replay cache
# Reject missing, duplicated or malformed counters, even when both images
# produced the same truncated transcript.
report() {
    for key do
        IFS= read -r line
        value=${line#*=}
        case $value in ''|0*|*[!0-9]*) exit 1 ;; esac
        [ "$line" = "$key=$value" ]
        printf '%s\n' "$line"
    done
    if IFS= read -r extra || [ -n "$extra" ]; then exit 1; fi
}
report wal_seed wal_turns wal_shrunk wal_findings cache_seed cache_turns cache_shrunk cache_findings \
    outcome_mask replayed dst_dag_controls dst_dag_checks <"$d/rel"
printf 'dst_dag_trace_matches=%d dst_dag_cli_controls=%d\n' "$traces" "$controls"
"$rel" bench >"$d/bench"
report rounds steps_per_round checksum median_ns sim_steps_per_sec <"$d/bench"
