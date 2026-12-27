#!/bin/sh
# Cold bootstrap is timed before the new Blade driver exists.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) . "${0%/*}/metrics.sh" ;; *) . ./metrics.sh ;; esac
bench_root
die() { printf 'scoreboard: %s\n' "$*" >&2; exit 1; }
cpu=${CPU:-auto} previous= wasm=no
for option do
    if [ "$previous" = --cpu ]; then cpu=$option; fi
    case $option in --wasm32) wasm=yes ;; -h|--help) cat bench/scoreboard.help; exit 0 ;; esac
    previous=$option
done
pin_cpu
mkdir -p build
workspace build score
uptime_ms() {
    IFS=' .' read -r sec frac rest </proc/uptime || return 1
    printf '%s\n' "$((sec * 1000 + (1$frac - 100) * 10))"
}
start=$(uptime_ms)
./bootstrap.sh "$tmp" >&2
end=$(uptime_ms)
[ "$end" -gt "$start" ] || die 'invalid bootstrap interval'
build_control "$tmp/blade_rel" "$tmp/score" bench/blade/lib/timing.blade \
    bench/score_sources.blade bench/score_native.blade bench/scoreboard.blade
if [ "$wasm" = yes ]; then node test/wasm32_native/canonical.mjs "$tmp" >"$tmp/wasm"; fi
"$tmp/score" "$tmp" "$((end-start))" "$cpu" "$(command -v gcc || :)" "$PATH" "$@"
