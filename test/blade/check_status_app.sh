#!/bin/sh
# Each path list closes the same application over exactly one Console.
app=examples/status_app
common="src/std/host.blade src/std/utf8.blade src/std/json.blade src/std/http1.blade src/std/html.blade $app/page.blade $app/status.blade $app/driver.blade"
linux="$common $app/app.blade src/std/entry/host_linux.blade"
replay="$common src/std/host_data.blade src/std/host_mem.blade $app/replay.blade"

# The CLI sweep wants a single module's interface, not its whole link row.
if [ "${1:-}" = --cli ]; then
    cc=$2 action=$3 file=$4 view=$5
    case $file in *replay.blade) row=$replay ;; *) row=$linux ;; esac
    set -- "$file"
    for src in $row; do
        if [ "$src" != "$file" ]; then set -- "$@" "$src"; fi
    done
    if [ "$action" = check ]; then exec "$cc" check "$@"; fi
    "$cc" audit "$@" >"$view" || exit 1
    read -r head module <"$file" || exit 1
    while IFS= read -r line; do
        case $line in "pure $module"|"pure $module "*) ;; 'pure '*) continue ;; esac
        printf '%s\n' "$line"
        case $line in "trust $module") exit 0 ;; 'trust '*) exit 1 ;; esac
    done <"$view"
    exit 1
fi

. "${0%/*}/unit_common.sh"
. test/blade/check_common.sh
controls=0 budgets=0
for f in "$app"/*.blade; do
    for tool in "$bin/blade1" "$blade"; do
        "$tool" fmt "$f" >"$d/fmt"
        cmp "$f" "$d/fmt"
    done
    expect_miss "unexpected OS primitive in $f" grep -Eq 'linux|[(](read|write) [0-9]|[(](openat|close|argc|argv|mmap|syscall[0-9])' "$f"
    expect_output "$(grep -c '^  (fn ' "$f")" grep -c '^    (bounds (stack [0-9]*) (heap 0) (steps [0-9]*))$' "$f"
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
    cmp "$d/want" "$d/out"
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
    label=$(printf '\342\230\203')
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

# Check the actual pure call graph, including specialized operations. A marker
# on the replay entry alone is insufficient if the intended calls disappear.
audit() {
    for tool in "$bin/blade1" "$blade"; do
        name=${tool##*/}
        "$tool" audit "$@" >"$d/$name.audit"
        "$tool" audit --status "$@" >"$d/$name.status"
    done
    for file in audit status; do cmp "$d/blade1.$file" "$d/blade_rel.$file"; done
    view=$d/blade_rel.audit
    expect_output "$#" grep -Ec '^trust [A-Za-z0-9]+$' "$view"
    grep -Eq '^pure Page .*Html[.]html-text .*Page[.]status-page' "$view"
    grep '^pure Status ' "$view" >"$d/closure"
    members='Http1.http-read Http1.http-response Json.json-next Json.json-write Page.status-page Html.html-text Status.session Status.monotonic-ns Status.save Status.load Status.saved-at'
    proofs='StatusDriver.drive'
    if [ "$kind" = replay ]; then
        grep '^pure ReplayStatus ' "$view" >>"$d/closure"
        expect_miss 'OS dependency in replay' grep -Eq 'linux|LinuxHost' "$view"
        proofs="$proofs ReplayStatus.main"
    else
        proofs="$proofs App.app LinuxHost.main"
    fi
    while IFS= read -r line; do
        case $line in 'pure ReplayStatus '*) members="$members StatusDriver.drive MemHost.mem-in MemHost.mem-out MemHost.mem-err ReplayStatus.scenario" ;; esac
        for member in $members; do
            case " $line " in *" $member "*) ;; *) fail "missing $member in pure closure" ;; esac
        done
    done <"$d/closure"
    for fn in $proofs; do
        case $fn in ReplayStatus.main) claim='(== result 0)' ;; *) claim='(<= result 1)' ;; esac
        grep -F -A4 "export fn $fn" "$d/blade_rel.status" >"$d/function"
        grep -Fxq "  ensures [proved] $claim" "$d/function"
    done
}

for kind in linux replay; do
    if [ "$kind" = linux ]; then set -- $linux; else set -- $replay; fi
    audit "$@"
    for mode in --mode=dev build; do
        cc=$blade
        if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
        "$cc" "$mode" --nonfunc --invariants "$@" -o "$d/image"
        verify_both 0 "$d/image"
        "$cc" "$mode" "$@" -o "$d/plain"
        cmp "$d/image" "$d/plain"
        if [ "$kind" = linux ]; then
            exercise
        else
            : >"$d/input"; : >"$d/want"
            run 0
        fi
    done
done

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
        grep -Fq 'declared stack bound exceeded' "$d/error"
        budgets=$((budgets+2))
    else
        reject "$code" "$control" "$blade" build --nonfunc --invariants "$@"
        controls=$((controls+1))
    fi
}
control=budget
for f in "$app"/*.blade; do
    case $f in */app.blade) row=$linux ;; *) row=$replay ;; esac
    while IFS= read -r line; do
        case $line in '  (fn '*) fn=${line#*fn }; fn=${fn%% *} ;; *) continue ;; esac
        lower_bound "$fn" steps <"$f" >"$d/changed.blade"
        replace "$f" $row
    done <"$f"
done

change() (
    n=0
    while IFS= read -r line; do
        case $line in
            *"$1"*) line=${line%%"$1"*}$2${line#*"$1"}; n=$((n+1)) ;;
        esac
        printf '%s\n' "$line"
    done
    [ "$n" = 1 ] || fail "expected one match for $1"
)
bad() {
    code=$1 control=$2
    change "$3" "$4" <"$app/status.blade" >"$d/changed.blade"
    replace "$app/status.blade" $replay
}
bad 56 'pure: Status.answer: alias' '(status-page dst msg stale)' '(status-page dst dst stale)'
bad 4 'duplicate handler state' '(state book)' '(state times)'
bad 4 'missing operation' '(effect Store' '(effect Store (op reset (params) unit)'
bad 6 'Unproved VC: struct invariant' '(set! book.size n)' '(set! book.size 33)'
code=56 control='pure: LinuxHost.main: linux'
change '(module LinuxHost' '(module LinuxHost (pure)' <src/std/entry/host_linux.blade >"$d/changed.blade"
replace src/std/entry/host_linux.blade $linux

# A single wrong digit in the injection oracle must trip a replay assertion.
# The same valid request must publish nothing with a short session buffer.
for mutation in oracle short; do
    if [ "$mutation" = oracle ]; then
        change '"103^' '"104^' <"$app/replay.blade" >"$d/replay.blade"
        row=$replay
        : >"$d/input"
        expected=255
    else
        change '(array u8 2304)' '(array u8 2303)' <"$app/driver.blade" >"$d/driver.blade"
        row=$linux
        standard stale
        expected=1
    fi
    set --
    for f in $row; do
        if [ -f "$d/${f##*/}" ]; then f=$d/${f##*/}; fi
        set -- "$@" "$f"
    done
    "$blade" build --nonfunc --invariants "$@" -o "$d/image"
    verify_both 0 "$d/image"
    : >"$d/want"
    run "$expected"
done
controls=$((controls+2))

# Reuse a cached Linux row only while the clock provider is unchanged.
# Never write cache artifacts next to repository sources.
set --
for f in $linux; do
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
printf 'status_schedules=512 status_controls=%d status_budgets=%d\n' "$controls" "$budgets"
