# Shared by the two direct compiler-unit suites. Change export lists only in
# disposable copies so private helpers can be called without exposing them.
set -eu
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac
check_root
bin=${1:-build}
blade=$bin/blade_rel
[ -x "$blade" ] || ./bootstrap.sh "$bin"
check_workspace "$bin/units.XXXXXXXX"
expose() {
    while IFS= read -r line; do
        case $line in '  (export '*) line="  (export $2 ${line#*export }" ;; esac
        printf '%s\n' "$line"
    done <"src/$1.blade" >"$d/${1##*/}.blade"
}
fail() { echo "$*" >&2; exit 1; }
status() {
    want=$1; shift; got=0
    "$@" || got=$?
    [ "$got" = "$want" ] || fail "expected status $want, got $got: $*"
}
