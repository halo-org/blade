#!/bin/sh
# Isolate the compiler's cwd-relative src/std and its adjacent cache files.
case $0 in
    */*) . "${0%/*}/unit_common.sh" ;;
    *) . ./unit_common.sh ;;
esac
case $bin in /*) ;; *) bin=$PWD/$bin ;; esac
case $d in /*) ;; *) d=$PWD/$d ;; esac
root=$PWD

# Match the catalog to the module headers, including the entry modules.
"$blade" fmt src/std/catalog >"$d/catalog"
cmp "$d/catalog" src/std/catalog
map=$(cat src/std/catalog)
for file in src/std/*.blade; do [ ! -f "$file" ] || fail "missing domain for $file"; done
set -- src/std/*/*.blade
[ "$(grep -c '(meta source ' src/std/catalog)" = "$#" ] || fail 'wrong catalog size'
for file do
    read -r kind name extra <"$file"
    [ "$kind" = '(module' ] || fail "no module header in $file"
    case $map in *"(meta source $name \"${file#src/std/}\")"*) ;; *) fail "missing $name $file" ;; esac
done

expect() {
    rc=$1; shift
    got=0
    "$cc" "$@" >log 2>&1 || got=$?
    if [ "$got" != "$rc" ]; then
        cat log >&2
        fail "$cc $*: wanted $rc, got $got"
    fi
    [ ! -e image ] || fail "unexpected output: $*"
    checks=$((checks+1))
}

parity() {
    # First file, requested root, then missing imports in source order.
    file=examples/$1.blade; shift
    set -- "$file" src/std/entry/host_linux.blade src/std/system/host.blade "$@"
    for mode in build --mode=dev --mode=release; do
        flags=
        if [ "$mode" = build ]; then flags=--nonfunc; fi
        "$cc" "$mode" $flags "$@" -o "explicit$checks"
        "$cc" "$mode" $flags --std=LinuxHost "$1" -o "auto$checks"
        cmp "explicit$checks" "auto$checks"
        checks=$((checks+1))
    done
    for cmd in check audit 'audit --status'; do
        "$cc" $cmd "$@" >explicit
        "$cc" $cmd --std=LinuxHost "$1" >auto
        cmp explicit auto
        checks=$((checks+1))
    done
}

# Match each selected module in order, not just the number of cache lines.
cached() {
    action=$1; shift
    opt=$1; shift
    : >expected
    for path do
        echo "cache $action: $path" >>expected
        shift
        case $opt:$path in
            --std*:src/std/*) ;; # Let the compiler discover these.
            *) set -- "$@" "$path" ;;
        esac
    done
    if [ "$opt" != explicit ]; then set -- "$opt" "$@"; fi
    "$cc" build --cache "$@" -o "cached$checks" 2>log || {
        rc=$?
        cat log >&2
        fail "$cc build --cache $*: exit $rc"
    }
    cmp expected log
    checks=$((checks+1))
}

checks=0
for compiler in blade1 blade_rel; do
    cc=$bin/$compiler
    cd "$root"
    mkdir -p "$d/$compiler/src/std/entry" "$d/$compiler/src/std/encoding" "$d/$compiler/examples"
    cd "$d/$compiler"
    echo '(module Need (export) (import Io) (type Z u64))' >m
    echo '(module Need (export) (import Io Io) (type Z u64))' >dup
    echo '(module Io (export) (import Need) (type Z u64))' >cycle
    echo '(module Io (export) (import) (type Z u64))' >empty
    echo '(module Need (export) (import Unknown) (type Z u64))' >unknown
    echo '(module Need (export) (import Io Utf8) (type Z u64))' >two
    echo '(module Need (export) (import) (type V (vec f32 8)))' >vec
    expect 1 build --std -o image
    expect 1 check --std
    expect 1 audit --std --manifest m
    expect 1 build --std --std m -o image
    expect 1 build --std --cache m -o image
    expect 1 build --std=Unknown m -o image
    expect 1 fmt --std m
    expect 1 core --std m
    # Explicit inputs work outside the checkout, without a catalog.
    echo '(module App (export main) (import Io)
      (fn main (params) u64 (bounds (stack 64) (steps 32)) (body (return 0))))' >app
    "$cc" build app empty -o explicit
    expect 3 check --std m
    grep -Fq 'src/std/catalog' log
    echo '(module Std (export) (import) (meta source Io "entry/moved file"))' >src/std/catalog
    cp empty 'src/std/entry/moved file'
    "$cc" build --std app -o moved
    cmp explicit moved
    checks=$((checks+1))
    expect 1 build --std m -o src/std/catalog
    expect 1 build --std m -o 'src/std/entry/moved file'
    # A relocated catalog owns all relative paths. Never fall back to cwd.
    cp -R src/std 'std files'
    override="$PWD/std files"
    expect 1 check --std-dir
    expect 1 check --std-dir '' m
    expect 1 check --std-dir --std m
    expect 1 check --std-dir a --std-dir b m
    expect 1 check --std-dir a --manifest m --all-rows
    expect 1 build --std-dir "$override/" app -o "$override/catalog"
    expect 1 build --std-dir "$override" app -o "$override/entry/moved file"
    expect 3 check --std-dir missing m
    grep -Fq 'missing/catalog' log
    echo 'invalid' >src/std/catalog
    expect 0 check --std-dir 'std files' m
    expect 0 audit --std-dir "$override" --std m
    "$cc" build --std-dir "$override/" app -o relocated
    cmp explicit relocated
    checks=$((checks+1))
    expect 0 check --std-dir "$root/src/std" --std=Replay "$root/examples/fizzbuzz.blade"
    expect 0 check --std=LinuxHost --std-dir "$root/src/std" "$root/examples/wc.blade"
    for bad in '(meta source Io "a") (meta source Io "b")' \
               '(meta source Io "a") (meta source B "a")' \
               '(meta source Io "/absolute")' '(meta source Io "a" true)'; do
        echo "(module Std (export) (import) $bad)" >src/std/catalog
        expect 4 check --std m
    done
    cp "$root/src/std/catalog" src/std/catalog
    expect 1 build --std m -o src/std/encoding/io.blade
    expect 4 check --std unknown
    expect 4 check --std vec
    expect 4 check --std m cycle
    expect 3 check --std m
    expect 0 check --std m empty
    cp unknown src/std/encoding/io.blade
    expect 3 check --std m
    for dir in "$root"/src/std/*; do
        [ -d "$dir" ] || continue
        dst=${dir#"$root"/}
        mkdir -p "$dst"
        cp "$dir"/*.blade "$dst"
    done
    cp "$root"/examples/*.blade "$root"/test/integration/cli/*.blade examples
    echo 'not a module' >src/std/encoding/json.blade
    expect 4 check --std dup
    expect 0 check --std m
    expect 3 check --std=LinuxHost examples/wc.blade src/std/entry/host_linux.blade
    expect 0 check --std=Replay examples/fizzbuzz.blade
    expect 0 check --std src/std/encoding/config.blade
    echo '(module Need (export) (import Dns NetAddr Uri) (type Z u64))' >network
    expect 0 check --std network
    set --
    while [ "$#" -lt 62 ]; do
        echo "(module M$# (export) (import) (type Z u64))" >"m$#"
        set -- "$@" "m$#"
    done
    expect 0 check --std m "$@"
    expect 9 check --std two "$@"
    expect 1 check --std m "$@" empty

    # Fill all 64 cache rows with both explicit and implicit imports.
    shift 3 # 59 extra files, main and four imports leave room for the flags.
    cat >full <<'BLADE'
(module Full (export main) (import Bytes Slab Ring Csv)
  (fn main (params) u64 (bounds (stack 64) (steps 32)) (body (return 0))))
BLADE
    set -- full "$@" src/std/encoding/bytes.blade src/std/collections/slab.blade src/std/collections/ring.blade src/std/encoding/csv.blade
    [ "$#" -eq 64 ] || fail "expected 64 cached files, got $#"
    cached miss --std "$@"
    cached hit --std "$@"

    parity fizzbuzz src/std/encoding/io.blade src/std/entry/stream.blade
    parity nl src/std/encoding/io.blade src/std/entry/stream.blade
    parity hexdump src/std/entry/stream.blade
    parity b2sum src/std/crypto/blake2s.blade
    parity sha256sum src/std/crypto/sha256.blade
    parity wc

    "$cc" --help >help
    grep -Fxq '  blade build --std=LinuxHost examples/fizzbuzz.blade -o fizzbuzz' help
    grep -Fxq '  blade verify fizzbuzz' help
    "$cc" build --std=LinuxHost examples/fizzbuzz.blade -o fizzbuzz
    "$cc" verify fizzbuzz
    ./fizzbuzz >lines
    n=$(wc -l <lines)
    [ "$n" -eq 100 ] || fail 'expected 100 FizzBuzz lines'
    checks=$((checks+2))

    set -- examples/fizzbuzz.blade src/std/entry/host_linux.blade src/std/system/host.blade \
        src/std/encoding/io.blade src/std/entry/stream.blade
    cached miss --std=LinuxHost "$@"
    cached hit --std=LinuxHost "$@"
    cached hit explicit "$@"
    [ ! -e src/std/encoding/json.blade.bproof ] || fail 'unselected cache entry'
    cat >probe <<'BLADE'
(module Probe (export main) (import Config)
  (fn main (params) u64 (bounds (stack 64) (steps 32)) (body (return 0))))
BLADE
    set -- probe src/std/encoding/config.blade src/std/encoding/io.blade src/std/encoding/utf8.blade
    cached miss --std "$@"
    cached hit --std "$@"
    echo >>src/std/encoding/io.blade
    cached miss --std "$@"
    echo corrupt >src/std/encoding/io.blade.bproof
    expect 8 build --cache --std probe -o image
done
cd "$root"
echo "std_cli_checks=$checks"
