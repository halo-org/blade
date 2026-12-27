#!/bin/sh
# After ./bootstrap.sh. No C compiler, interpreter or build system required.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}" ;; esac
. ./test/blade/check_common.sh
bin=${1:-build/bootstrap}
test -x "$bin/blade_rel" && test -x "$bin/blade1" || {
    printf '%s\n' 'run ./bootstrap.sh first' >&2
    exit 1
}
mkdir -p build
check_workspace build/native.XXXXXXXX

run_entry native
