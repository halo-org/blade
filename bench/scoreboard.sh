#!/bin/sh
# Cold bootstrap is timed before the new Blade driver exists.
set -eu
case $0 in */*) . "${0%/*}/metrics.sh" ;; *) . ./metrics.sh ;; esac
bench_options scoreboard "$@"
prepare_benchmark score
uptime_ms() {
    IFS=' .' read -r sec frac rest </proc/uptime || return 1
    case $sec in ''|*[!0-9]*) return 1 ;; esac
    case $frac in [0-9][0-9]) ;; *) return 1 ;; esac
    printf '%s\n' "$((sec * 1000 + (1$frac - 100) * 10))"
}
start=$(uptime_ms) || die 'cannot read /proc/uptime'
./bootstrap.sh "$d" >&2
end=$(uptime_ms) || die 'cannot read /proc/uptime'
[ "$end" -gt "$start" ] || die 'invalid bootstrap interval'
build_control "$d/blade_rel" "$d/score" bench/blade/lib/timing.blade \
    bench/score_sources.blade bench/score_native.blade bench/scoreboard.blade
if [ "$wasm" = yes ]; then node test/wasm32_native/canonical.mjs "$d" >"$d/wasm"; fi
"$d/score" "$d" "$((end-start))" "$cpu" "$(command -v gcc || :)" "$PATH" "$@"
