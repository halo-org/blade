#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
set -f
checks=0 controls=0

native() {
    for mode in build --mode=dev --mode=release --mode=trace boot; do
        if [ "$mode" = boot ]; then
            fresh_build "$d/image" "$bin/lisp0" boot/boot.lisp "$d/source"
            chmod +x "$d/image"
        else
            fresh_build "$d/image" "$blade" "$mode" "$d/source"
            if [ "$mode" = build ]; then verify_both 0 "$d/image"; fi
        fi
        status "$1" "$d/image"
        checks=$((checks + 1))
    done
}

while read -r ty max min mask minus2 minus4; do
    cat >"$d/source" <<EOF
(module Edge (export main) (import)
  (fn main (params) u64 (bounds (stack 4096) (steps 65536))
    (body
      (let hi ($ty $max)) (let lo ($ty $min))
      (when (!= (+% hi 1) lo) (body (return 8)))
      (when (!= (-% lo 1) hi) (body (return 9)))
      (when (!= (*% hi 2) ($ty $minus2)) (body (return 10)))
      (when (!= (+% hi 1 1) (+% lo 1)) (body (return 11)))
      (when (!= (*% hi 2 2) ($ty $minus4)) (body (return 12)))
      (when (!= (-% 0 ($ty 1)) ($ty $mask)) (body (return 13)))
      (return 0))))
EOF
    native 0
done <<'CASES'
u8 255 0 255 254 252
i8 127 128 255 254 252
u16 65535 0 65535 65534 65532
i16 32767 32768 65535 65534 65532
u32 0xffffffff 0 0xffffffff 0xfffffffe 0xfffffffc
i32 0x7fffffff 0x80000000 0xffffffff 0xfffffffe 0xfffffffc
u64 0xffffffffffffffff 0 0xffffffffffffffff 0xfffffffffffffffe 0xfffffffffffffffc
i64 0x7fffffffffffffff 0x8000000000000000 0xffffffffffffffff 0xfffffffffffffffe 0xfffffffffffffffc
CASES

program() {
    cat >"$d/source" <<EOF
(module Wrap (export main) (import)
  (fn main (params) u64 (bounds (stack 1024) (steps 65536)) (body $1)))
EOF
}
program '(return (+% 0xffffffffffffffff 2 (*% (-% 0 1) 2 2)))'
"$blade" fmt "$d/source" >"$d/first"
"$blade" fmt "$d/first" >"$d/second"
cmp "$d/first" "$d/second"
grep -Fq '(+% 0xffffffffffffffff 2 (*% (-% 0 1) 2 2))' "$d/first"
"$blade" core "$d/first"
checks=$((checks + 1))
native 253
certified() {
    for mode in dev release; do
        clear_output "$d/mir"
        clear_output "$d/cert"
        "$blade" "$mode" "$1" "$d/mir" "$d/cert"
        for file in "$d/mir" "$d/cert"; do
            [ -f "$file" ] && [ -s "$file" ] && [ ! -L "$file" ] || fail "missing $file"
        done
        status "$2" "$d/mir"
        checks=$((checks + 1))
    done
}
certified "$d/first" 253
while read -r ty max; do
    cat >"$d/typed" <<EOF
(module Narrow (export main) (import)
  (fn bump (params (x $ty)) $ty (bounds (stack 256) (steps 4096))
    (body (return (+% x 1))))
  (fn main (params) u64 (bounds (stack 1024) (steps 65536))
    (body (when (== (bump $max) 0) (body (return 42))) (return 17))))
EOF
    certified "$d/typed" 42
done <<'CASES'
u8 255
u16 65535
u32 4294967295
u64 18446744073709551615
CASES

cat >"$d/generic" <<'EOF'
(module Wrap (export main) (import)
  (fn inc (generic T) (params (x T)) T (bounds (stack 256) (steps 256))
    (body (return (+% x 1 1))))
  (instance bump inc u8)
  (fn main (params) u64 (bounds (stack 1024) (steps 65536))
    (body (return (u64 (bump 255))))))
EOF
for state in miss hit; do
    fresh_build "$d/$state" "$blade" build --cache "$d/generic" 2>"$d/cache"
    grep -Fxq "cache $state: $d/generic" "$d/cache"
    status 1 "$d/$state"
    checks=$((checks + 1))
done
cmp "$d/miss" "$d/hit"
checks=$((checks + 1))

reject() {
    code=$1 reason=$2; shift 2
    clear_output "$d/rejected"
    expect_status "$code" "$@" "$d/source" -o "$d/rejected" >"$d/out" 2>"$d/log" &&
        no_output "$d/rejected" && grep -Fq "$reason" "$d/log" || {
        cat "$d/source" "$d/out" "$d/log" >&2
        exit 1
    }
    controls=$((controls + 1))
}
for op in '+%' '-%' '*%'; do
    for operands in '(u32 1) (u64 1)' '(u8 1) 256' 'true false' '(f32 1) (f32 2)' 'v v'; do
        program "(var v (vec f32 8)) (let x ($op $operands)) (return 0)"
        for mode in build --mode=dev --mode=release --mode=trace; do
            reject 28 E028 "$blade" "$mode"
        done
    done
done
for expr in '(+% 1)' '(*% 1)' '(-% 1 2 3)' '(+ % 1 2)' '(+%% 1 2)'; do
    program "(return $expr)"
    reject 3 E003 "$blade" build
done

cat >"$d/source" <<'EOF'
(module Wrap (export run) (import) (meta linear-memory true)
  (fn run (params (p u32) (a u32) (b u32)) u32 (bounds (stack 1024) (steps 65536))
    (body (return (+% (*% (-% a b) 2 2) b 3)))))
EOF
for target in wasm32 arm64; do
    fresh_build "$d/$target" "$blade" build "--target=$target" "$d/source"
    for stage in blade0 blade1; do
        fresh_build "$d/other" "$bin/$stage" build "--target=$target" "$d/source"
        cmp "$d/$target" "$d/other"
        checks=$((checks + 1))
    done
done
fresh_build "$d/validate" "$blade" --mode=release test/wasm32_native/validate_wasm.blade
"$d/validate" "$d/wasm32"
checks=$((checks + 1))
if command -v node >/dev/null 2>&1; then
    node -e '
        const mod = new WebAssembly.Module(require("fs").readFileSync(process.argv[1]));
        const {run} = new WebAssembly.Instance(mod).exports;
        if (run(0, -1, 3) !== -10 || run(0, 0x80000000, -1) !== 6) process.exit(1);
    ' "$d/wasm32"
    checks=$((checks + 2))
fi
fresh_build "$d/sim" "$blade" --mode=dev test/arm64/sim.blade
"$d/sim" "$d/arm64" "$d/translated" >/dev/null
[ -s "$d/translated" ] || fail 'empty translated image'
chmod +x "$d/translated"
while read -r a b expected; do
    write_words 0 "$a" "$b" 0 0 0 >"$d/input"
    write_words "$expected" >"$d/want"
    "$d/translated" <"$d/input" >"$d/actual"
    cmp "$d/want" "$d/actual"
    checks=$((checks + 1))
done <<'CASES'
0xffffffff 3 0xfffffff6
0x80000000 0xffffffff 6
CASES
for expr in 'true' 'b' 'v' '(== a 1)'; do
    cat >"$d/source" <<EOF
(module Wrap (export run) (import) (meta linear-memory true)
  (fn run (params (p u32) (a u32) (b bool)) u32 (bounds (stack 1024) (steps 65536))
    (body (let v (or false b)) (return (+% a $expr)))))
EOF
    for target in wasm32 arm64; do
        reject 4 'Unsupported or invalid wasm32 Core' "$blade" build "--target=$target"
    done
done

expose tval 'index-ordinary ordinary'
cat >"$d/policy" <<'EOF'
(module Policy (export main) (import TVal)
  (fn main (params) u64 (uses linux) (bounds (stack 4096) (heap 294912) (steps 8388608))
    (body
      (let pending (view-as u64 (mmap 294912)))
      (call index-ordinary pending)
      (when (!= (ordinary pending 0xe1f748) 3) (body (return 1)))
      (when (!= (ordinary pending 0xe0f748) 0) (body (return 2)))
      (when (!= (ordinary pending 0xe2f748) 0) (body (return 3)))
      (when (!= (ordinary pending 0xe1f648) 0) (body (return 4)))
      (when (!= (ordinary pending 0xe1f749) 0) (body (return 5)))
      (when (!= (ordinary pending 0xe1f7) 0) (body (return 6)))
      (return 0))))
EOF
fresh_build "$d/units" "$blade" --mode=dev src/lex.blade src/parse.blade src/check.blade \
    src/mir.blade src/opt.blade src/x64.blade src/elf64.blade "$d/tval.blade" "$d/policy"
"$d/units"
checks=$((checks + 1))
controls=$((controls + 5))

cat >"$d/lengths" <<'EOF'
(module Lengths (export main) (import Mux)
  (fn main (params) u64 (bounds (stack 4096) (steps 524288))
    (body
      (var server Multiplexer)
      (var header (array u8 3))
      (put header 1 1)
      (for n 253 256
        (body
          (call mux-init (ref server) false)
          (put header 0 Syn)
          (put header 2 0)
          (let opened (mux-step (ref server) header))
          (when (!= opened.status MuxStatus.Accepted) (body (return 1)))
          (put header 0 Data)
          (put header 2 (u8 n))
          (let rejected (mux-step (ref server) header))
          (when (!= rejected.status MuxStatus.Failed) (body (return 2)))
          (when (!= rejected.used 3) (body (return 3)))
          (when (!= rejected.value n) (body (return 4)))
          (when (not server.failed) (body (return 5)))))
      (return 0))))
EOF
fresh_build "$d/mux" "$blade" build --nonfunc src/std/mux.blade "$d/lengths"
verify_both 0 "$d/mux"
"$d/mux"
controls=$((controls + 3))
printf 'wrapping_checks=%d wrapping_controls=%d\n' "$checks" "$controls"
