#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
. test/blade/opaque.sh
controls=0 images=0
check_record() {
    lib=src/std/$1.blade suite=test/blade/std_$1.blade
    module=$2 name=$3 private=$4 init=$5 field=$6 constructor=$7
    shift 7
    open_record "$name" "$private" <"$lib" >"$d/open.blade"
    private_record "$blade" "$lib" "$d/open.blade" "$module" "$name" \
        "$init" "$field" "$constructor" "$@"
    controls=$((controls+5))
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

check_record collections Collections Map MapState \
    '(var keys (array u64 2)) (var values (array u64 2)) (var states (array u64 2))
     (var obj Map (map-new keys values states))' size '(Map keys values states 0)'
check_record config Config ConfigTable ConfigState \
    '(var entries (array ConfigEntry 2)) (var pool (array u8 4))
     (var obj ConfigTable (config-init entries pool))' count '(ConfigTable entries pool 0 0)' \
    src/std/io.blade src/std/utf8.blade
check_record consensus Consensus Replica ReplicaState \
    '(var log (array Entry 4)) (var matched (array u64 3))
     (var obj Replica (raft-init 1 log matched))' term '(Replica 1 0 0 0 0 0 log matched)'
check_record trace Trace TraceRing TraceState \
    '(var data (array u8 64)) (var obj TraceRing (trace-init data false))' \
    used '(TraceRing data 0 0 0 0 false)'

check_record csv Csv CsvReader CsvMachine \
    '(var obj CsvReader (csv-init))' state '(CsvReader CsvState.Start)'
check_record cbor Cbor CborState CborMachine \
    '(var obj CborState (cbor-init))' pos '(CborState 0 0 false obj.frames)' src/std/utf8.blade
check_record resp Resp RespReader RespState \
    '(var obj RespReader (resp-init))' depth \
    '(RespReader obj.left 0 0 0 0 0 0 0 obj.phase RespKind.More RespKind.More false)'
check_record websocket WebSocket Ws WsState \
    '(var obj Ws (ws-open true))' pending \
    '(Ws obj.rx obj.tx 0 0 0 0 0 0 0 true false false 0 2 obj.header obj.prefix obj.control)'

printf 'opaque_controls=%d opaque_images=%d\n' "$controls" "$images"
