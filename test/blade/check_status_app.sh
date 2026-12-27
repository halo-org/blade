#!/bin/sh
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) . "${0%/*}/check_common.sh" ;; *) . ./check_common.sh ;; esac

# Each path list closes the same application over exactly one Console.
app=examples/status_app
with_row() {
    binding=$1; shift
    set -- "$@" src/std/system/host.blade src/std/encoding/utf8.blade src/std/encoding/json.blade src/std/net/http1.blade \
        src/std/encoding/html.blade "$app/page.blade" "$app/status.blade" "$app/driver.blade"
    case $binding in
        linux) "$@" "$app/app.blade" src/std/entry/host_linux.blade ;;
        replay) "$@" src/std/system/host_data.blade src/std/system/host_mem.blade "$app/replay.blade" ;;
        *) exit 1 ;;
    esac
}

# The CLI sweep wants a single module's interface, not its whole link row.
project() {
    for src do
        shift
        if [ "$src" != "$file" ]; then set -- "$@" "$src"; fi
    done
    cli_module "$file" "$@"
}
if [ "${1:-}" = --cli ]; then
    cc=$2 action=$3 file=$4 view=$5
    case $file in *replay.blade) with_row replay project ;; *) with_row linux project ;; esac
fi

case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
controls=0 budgets=0
for f in "$app"/*.blade; do
    for tool in "$bin/blade1" "$blade"; do
        "$tool" fmt "$f" >"$d/fmt" || exit $?
        cmp "$f" "$d/fmt" || exit $?
    done
    expect_miss "unexpected OS primitive in $f" grep -Eq 'linux|[(](read|write) [0-9]|[(](openat|close|argc|argv|mmap|syscall[0-9])' "$f"
    functions=$(grep -c '^  (fn ' "$f") || exit $?
    expect_output "$functions" grep -c '^    (bounds (stack [0-9]*) (heap 0) (steps [0-9]*))$' "$f"
done

# Compare byte streams, not parsed bodies. A body runs straight into the next
# status line, and the final response alone carries Connection: close.
crlf() { printf '%s\r\n' "$@"; }
post() {
    crlf 'POST /status HTTP/1.1' 'Host: demo' 'Content-Type: application/json' "Content-Length: ${#1}" ''
    printf '%s' "$1"
}
get() { crlf "GET $1 HTTP/1.1" 'Host: demo' ''; }
reply() {
    crlf "HTTP/1.1 $1" "Content-Type: $2" 'X-Content-Type-Options: nosniff' "Content-Security-Policy: default-src 'none'"
    if [ "$3" = last ]; then crlf 'Connection: close'; fi
    crlf "Content-Length: ${#4}" ''
    printf '%s' "$4"
}
json() { reply '200 OK' application/json more "{\"message\":\"$1\",\"stale\":false}"; }
page() { reply '200 OK' 'text/html; charset=utf-8' last "<div><h1>Status</h1><p title=\"$1\">$2</p><span>$3</span></div>"; }
board() {
    { post "{\"message\":\"$1\"}"; get /status; get /; } >"$d/input"
    { json "$1"; json "$1"; page "$2" "$3" "$4"; } >"$d/want"
}
standard() { board '<ops>&' '&lt;ops&gt;&amp;' '&lt;ops&gt;&amp;' "$1"; }
run() {
    rc=0; "$d/image" <"$d/input" >"$d/out" 2>"$d/err" || rc=$?
    [ "$rc" = "$1" ] || fail "expected exit $1, got $rc"
    cmp "$d/want" "$d/out" || exit $?
    [ ! -s "$d/err" ] || fail 'unexpected diagnostics'
}
exercise() {
    standard stale
    run 0
    board "<a\\\"&'>\\\\" '&lt;a&quot;&amp;&#39;&gt;\' "&lt;a\"&amp;'&gt;\\" stale
    run 0
    label=0123456789abcdef0123456789abcdef
    board "$label" "$label" "$label" stale
    run 0
    # Replace the card on the second tick. The last age is one, not two.
    label=$(printf '\342\230\203') || exit $?
    { post '{"message":"first"}'; post "{\"message\":\"$label\"}"; get /; } >"$d/input"
    { json first; json "$label"; page "$label" "$label" fresh; } >"$d/want"
    run 0
    post '{"message":"a","message":"b"}' >"$d/input"
    reply '400 Bad Request' 'text/plain; charset=utf-8' last 'Bad Request' >"$d/want"
    run 0
    get /status >"$d/input"
    reply '404 Not Found' 'text/plain; charset=utf-8' last 'Not Found' >"$d/want"
    run 0
    : >"$d/want"
    { get /; get /; get /; get /; } >"$d/input"
    run 1
    dd if=/dev/zero of="$d/input" bs=513 count=1 2>/dev/null
    run 1
    : >"$d/input"
    run 1
}

# Require the clause in the four lines following this exact export. Do not
# accept a proof for a different function or depend on grep context options.
proved() (
    while IFS= read -r line; do
        if [ "$line" != "export fn $1" ]; then continue; fi
        for i in 1 2 3 4; do
            IFS= read -r line || break
            case $line in
                "  ensures [proved] $2") exit 0 ;;
                'export '*) break ;;
            esac
        done
        break
    done
    fail "missing proof for $1: $2"
)

# Check the actual pure call graph, including specialized operations. A marker
# on the replay entry alone is insufficient if the intended calls disappear.
audit() {
    for tool in "$bin/blade1" "$blade"; do
        name=${tool##*/}
        "$tool" audit "$@" >"$d/$name.audit"
        "$tool" audit --status "$@" >"$d/$name.status"
    done
    for file in audit status; do cmp "$d/blade1.$file" "$d/blade_rel.$file" || exit $?; done
    view=$d/blade_rel.audit
    expect_output "$#" grep -Ec '^trust [A-Za-z0-9]+$' "$view"
    grep -Eq '^pure Page .*Html[.]html-text .*Page[.]status-page' "$view" || exit $?
    grep '^pure Status ' "$view" >"$d/closure" || exit $?
    if [ "$kind" = replay ]; then
        grep '^pure ReplayStatus ' "$view" >>"$d/closure" || exit $?
        expect_miss 'OS dependency in replay' grep -Eq 'linux|LinuxHost' "$view"
    fi
    while IFS= read -r line; do
        set -- Http1.http-read Http1.http-response Json.json-next Json.json-write Page.status-page \
            Html.html-text Status.session Status.monotonic-ns Status.save Status.load Status.saved-at
        case $line in 'pure ReplayStatus '*)
            set -- "$@" StatusDriver.drive MemHost.mem-in MemHost.mem-out MemHost.mem-err \
                ReplayStatus.scenario ReplayStatus.shrink ReplayStatus.counterexample ;;
        esac
        for member do
            case " $line " in *" $member "*) ;; *) fail "missing $member in pure closure" ;; esac
        done
    done <"$d/closure"
    case $kind in
        replay) set -- StatusDriver.drive ReplayStatus.main ;;
        linux) set -- StatusDriver.drive App.app LinuxHost.main ;;
    esac
    for fn do
        case $fn in ReplayStatus.main) claim='(== result 0)' ;; *) claim='(<= result 1)' ;; esac
        proved "$fn" "$claim" <"$d/blade_rel.status"
    done
}

test_binding() {
    audit "$@"
    for mode in --mode=dev build; do
        cc=$blade
        if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
        "$cc" "$mode" --nonfunc --invariants "$@" -o "$d/image"
        verify_both 0 "$d/image"
        "$cc" "$mode" "$@" -o "$d/plain"
        cmp "$d/image" "$d/plain" || exit $?
        if [ "$kind" = linux ]; then
            exercise
        else
            : >"$d/input"; : >"$d/want"
            run 0
        fi
    done
}
for kind in linux replay; do with_row "$kind" test_binding; done

# Price each function against the binding that costs most. Dev enforces stack
# bounds at verification, audited Release already at publication.
reject() {
    expected=$1 pattern=$2 rc=0
    shift 2
    "$@" -o "$d/rejected" 2>"$d/error" || rc=$?
    if [ "$rc" != "$expected" ] || [ -e "$d/rejected" ] || ! grep -Fq "$pattern" "$d/error"; then
        cat "$d/error" >&2
        fail "expected $expected ($pattern), got $rc: $*"
    fi
}
replace() {
    source=$1
    shift
    for arg do
        shift
        if [ "$arg" = "$source" ]; then arg=$d/changed.blade; fi
        set -- "$@" "$arg"
    done
    if [ "$control" = budget ]; then
        reject 53 "steps budget: $fn" "$bin/blade1" --mode=dev --nonfunc "$@"
        reject 53 "steps budget: $fn" "$blade" build --nonfunc "$@"
        lower_bound "$fn" stack <"$source" >"$d/changed.blade"
        reject 8 'declared stack bound exceeded' "$blade" build --nonfunc "$@"
        "$bin/blade1" --mode=dev --nonfunc "$@" -o "$d/short"
        verify_both 8 "$d/short" 2>"$d/error"
        grep -Fq 'declared stack bound exceeded' "$d/error" || exit $?
        budgets=$((budgets+2))
    else
        reject "$code" "$control" "$blade" build --nonfunc --invariants "$@"
        controls=$((controls+1))
    fi
}
control=budget
for f in "$app"/*.blade; do
    case $f in */app.blade) row=linux ;; *) row=replay ;; esac
    while IFS= read -r line; do
        case $line in '  (fn '*) fn=${line#*fn }; fn=${fn%% *} ;; *) continue ;; esac
        lower_bound "$fn" steps <"$f" >"$d/changed.blade"
        with_row "$row" replace "$f"
    done <"$f"
done

bad() {
    code=$1 control=$2
    change "$3" "$4" <"$app/status.blade" >"$d/changed.blade"
    with_row replay replace "$app/status.blade"
}
bad 56 'pure: Status.answer: alias' '(status-page dst msg stale)' '(status-page dst dst stale)'
bad 4 'duplicate handler state' '(state book)' '(state times)'
bad 4 'missing operation' '(effect Store' '(effect Store (op reset (params) unit)'
bad 6 'Unproved VC: struct invariant' '(set! book.size n)' '(set! book.size 33)'
code=56 control='pure: LinuxHost.main: linux'
change '(module LinuxHost' '(module LinuxHost (pure)' <src/std/entry/host_linux.blade >"$d/changed.blade"
with_row linux replace src/std/entry/host_linux.blade

# A single wrong digit in the injection oracle must trip a replay assertion.
# The same valid request must publish nothing with a short session buffer.
mutated() {
    for f do
        shift
        if [ -f "$d/${f##*/}" ]; then f=$d/${f##*/}; fi
        set -- "$@" "$f"
    done
    for mode in --mode=dev build; do
        cc=$blade
        if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
        "$cc" "$mode" --nonfunc --invariants "$@" -o "$d/image"
        verify_both 0 "$d/image"
        run "$expected"
    done
}
for mutation in oracle short; do
    if [ "$mutation" = oracle ]; then
        change '"103^' '"104^' <"$app/replay.blade" >"$d/replay.blade"
        row=replay
        : >"$d/input"
        expected=255
    else
        change '(array u8 2304)' '(array u8 2303)' <"$app/driver.blade" >"$d/driver.blade"
        row=linux
        standard stale
        expected=1
    fi
    : >"$d/want"
    with_row "$row" mutated
done
controls=$((controls+2))
rm "$d/replay.blade" "$d/driver.blade"

# The sweep starts at clock 7 and transfer 7. Preserve the failure class
# while shrinking both coordinates. The one-based replay id encodes
# 64 * profile + 8 * clock + transfer. Check the actual minimized id, not
# just the assertion trap. Each mutant must still pass machine validation.
kill_status() {
    change "$1" "$2" <"$app/status.blade" >"$d/status.blade"
    expected=255
    : >"$d/input"; : >"$d/want"
    with_row replay mutated
    # Give the probe the replay entry's budget, not a separate ceiling.
    while IFS= read -r line; do
        case $line in '  (fn main '*) IFS= read -r budget; break ;; esac
    done <"$app/replay.blade"
    cat >"$d/probe" <<BLADE
(module Witness (pure) (export main) (import ReplayStatus)
  (fn main (params) u64
$budget
    (spec (ensures (== result 0)))
    (body (assert (== (counterexample) $3)) (return 0))))
BLADE
    change '(export main counterexample)' '(export counterexample)' <"$app/replay.blade" >"$d/library"
    change '(fn main (params)' '(fn run-all (params)' <"$d/library" >"$d/replay.blade"
    expected=0
    with_row replay mutated "$d/probe"
    rm "$d/status.blade" "$d/replay.blade"
    controls=$((controls+2))
}
kill_status '(>= (- now saved) 2)' '(> (- now saved) 2)' 9
kill_status '(set! book.saved now)' '(set! book.saved 0)' 33
kill_status '(or (== q.route Route.Missing) (== n 0))' '(== q.route Route.Missing)' 513

# Invert the application exit code without perturbing the driver's output.
change '(!= (drive' '(== (drive' <"$app/app.blade" >"$d/app.blade"
standard stale
expected=1
with_row linux mutated
rm "$d/app.blade"
controls=$((controls+1))

# Reuse a cached Linux row only while the clock provider is unchanged.
# Never write cache artifacts next to repository sources.
cache_row() {
    for f do
        shift
        file=$d/${f##*/}
        cp "$f" "$file"
        set -- "$@" "$file"
    done
    for event in miss hit changed; do
        if [ "$event" = changed ]; then
            change '(drive 0 1 2)' '(drive 0 1 1)' <"$app/app.blade" >"$d/app.blade"
            standard fresh
            event=miss
        else
            standard stale
        fi
        "$blade" build --cache --nonfunc --invariants "$@" -o "$d/image" 2>"$d/log"
        expect_output "$#" grep -c "^cache $event:" "$d/log"
        verify_both 0 "$d/image"
        run 0
        controls=$((controls+1))
    done
}
with_row linux cache_row
printf 'status_schedules=1024 status_controls=%d status_budgets=%d\n' "$controls" "$budgets"
