#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
. test/blade/opaque.sh
controls=0 images=0
check_record() {
    lib=src/std/$1.blade suite=test/blade/std_${1##*/}.blade
    module=$2 name=$3 private=$4 init=$5 field=$6 constructor=$7
    shift 7
    open_record "$name" "$private" <"$lib" >"$d/open.blade"
    private_record "$blade" "$lib" "$d/open.blade" "$module" "$name" \
        "$init" "$field" "$constructor" "$@"
    controls=$((controls+5))
    # Borrowing bytes through the API must not reopen the state for writes.
    case $name in
        HtmlWriter) view='(html-stack (ref obj))' ;;
        HttpReader) view='(field (http-line (ref obj)) text)' ;;
        Ws) view='(ws-control (ref obj))' ;;
        *) view= ;;
    esac
    if [ -n "$view" ]; then
        cat >"$d/write.blade" <<BLADE
(module Client (export main) (import $module)
  (fn main (params) u64 (bounds (stack 16384) (steps 1024))
    (body $init (put $view 0 1) (return 0))))
BLADE
        clear_output "$d/write"
        expect_status 43 "$blade" build "$lib" "$d/write.blade" -o "$d/write" 2>"$d/error"
        no_output "$d/write"
        grep -Fq 'cannot write through immutable' "$d/error"
        controls=$((controls+1))
    fi
    # Compare whole client images; ordinary suites also execute these clients.
    for mode in --mode=dev build --mode=release; do
        cc=$blade
        if [ "$mode" = --mode=dev ]; then cc=$bin/blade1; fi
        fresh_build "$d/sealed" "$cc" "$mode" --nonfunc --invariants "$@" "$lib" "$suite"
        fresh_build "$d/plain" "$cc" "$mode" --nonfunc --invariants "$@" "$d/open.blade" "$suite"
        cmp "$d/sealed" "$d/plain"
        if [ "$mode" != --mode=release ]; then verify_both 0 "$d/sealed"; fi
        images=$((images+1))
    done
}

check_record collections/collections Collections Map MapState \
    '(var keys (array u64 2)) (var values (array u64 2)) (var states (array u64 2))
     (var obj Map (map-new keys values states))' size '(Map keys values states 0)'
check_record encoding/config Config ConfigTable ConfigState \
    '(var entries (array ConfigEntry 2)) (var pool (array u8 4))
     (var obj ConfigTable (config-init entries pool))' count '(ConfigTable entries pool 0 0)' \
    src/std/encoding/io.blade src/std/encoding/utf8.blade
check_record system/consensus Consensus Replica ReplicaState \
    '(var log (array Entry 4)) (var matched (array u64 3))
     (var obj Replica (raft-init 1 log matched))' term '(Replica 1 0 0 0 0 0 log matched)'
check_record system/trace Trace TraceRing TraceState \
    '(var data (array u8 64)) (var obj TraceRing (trace-init data false))' \
    used '(TraceRing data 0 0 0 0 false)'

check_record encoding/csv Csv CsvReader CsvMachine \
    '(var obj CsvReader (csv-init))' state '(CsvReader CsvState.Start)'
check_record encoding/cbor Cbor CborState CborMachine \
    '(var obj CborState (cbor-init))' pos '(CborState 0 0 false obj.frames)' src/std/encoding/utf8.blade
check_record encoding/resp Resp RespReader RespState \
    '(var obj RespReader (resp-init))' depth \
    '(RespReader obj.left 0 0 0 0 0 0 0 obj.phase RespKind.More RespKind.More false)'
check_record net/websocket WebSocket Ws WsState \
    '(var obj Ws (ws-open true))' pending \
    '(Ws obj.rx obj.tx 0 0 0 0 0 0 0 true false false 0 2 obj.header obj.prefix obj.control)'
check_record encoding/sexpr Sexpr SexprReader SexprState \
    '(var obj SexprReader (sexpr-reader 4 0))' offset \
    '(SexprReader 0 0 0 4 obj.state SexprKind.More)'
check_record encoding/json Json JsonReader JsonDecode \
    '(var obj JsonReader (json-reader))' offset \
    '(JsonReader 0 0 0 0 obj.phase obj.lex JsonKind.More JsonKind.More 0 0 obj.raw)' \
    src/std/encoding/utf8.blade src/std/encoding/io.blade
check_record encoding/json Json JsonWriter JsonEncode \
    '(var obj JsonWriter (json-writer))' depth '(JsonWriter 0 0 obj.phase)' \
    src/std/encoding/utf8.blade src/std/encoding/io.blade
check_record net/http1 Http1 HttpReader HttpState \
    '(var obj HttpReader (http-init))' used \
    '(HttpReader obj.line 0 0 0 0 0 0 0 HttpPhase.Start false false false false)'
check_record encoding/html Html HtmlWriter HtmlState \
    '(var obj HtmlWriter (html-writer false 0))' depth '(HtmlWriter 0 0 false obj.tags)'

printf 'opaque_controls=%d opaque_images=%d\n' "$controls" "$images"
