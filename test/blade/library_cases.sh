# Exercise the six standard modules from the original interpreter corpus.
expose std/system/linux decode
expose std/crypto/sha256 K
set -- src/std/core/ct.blade src/std/collections/slab.blade src/std/collections/ring.blade src/std/collections/sort.blade \
    "$d/linux.blade" "$d/sha256.blade" test/blade/library_reference.blade test/blade/support.blade
"$blade" --mode=trace "$@" test/blade/library_controls.blade -o "$d/scalars"
"$d/scalars" words 2>"$d/events"
# min/select, max/min/select and two selects: seven entry events per pair.
bytes=$(wc -c <"$d/events")
[ "$bytes" -eq "$((30*30*7*16))" ] || fail "unexpected scalar branch or index"
"$blade" --mode=release "$@" test/blade/library_controls.blade -o "$d/std"
status 42 "$d/std"
checks=$("$d/std" "$d/data" "$d/maps")
printf 'blade\000linux' >"$d/expected"
cmp "$d/data" "$d/expected"
# Invalid operands must not cross the syscall boundary. Compile a second
# copy that exits before every raw syscall, including mmap and munmap.
while IFS= read -r line; do
    case $line in *'(syscall'[0-9]*) printf '%s\n' '      (call exit-group 88)' ;; esac
    printf '%s\n' "$line"
done <"$d/linux.blade" >"$d/no-io.blade"
"$blade" --mode=dev src/std/core/ct.blade src/std/collections/slab.blade src/std/collections/ring.blade src/std/collections/sort.blade \
    "$d/no-io.blade" "$d/sha256.blade" test/blade/library_reference.blade test/blade/support.blade \
    test/blade/library_controls.blade -o "$d/no-io"
"$d/no-io" reject before syscall
printf 'library_checks=%s\n' "$checks"

"$blade" --mode=trace src/std/core/ct.blade src/std/crypto/sha256.blade test/blade/library_reference.blade \
    test/blade/support.blade test/blade/library_trace.blade -o "$d/trace"
"$d/trace" zero 2>"$d/left"
"$d/trace" noise 2>"$d/right"
[ -s "$d/left" ] && cmp "$d/left" "$d/right" || fail 'digest trace'
"$d/trace" equal 2>"$d/left"
[ -s "$d/left" ]
for variant in first middle last; do
    "$d/trace" "$variant" 2>"$d/right"
    cmp "$d/left" "$d/right"
done
printf 'digest_pairs=17 byte_comparisons=28\n'

# Check every Linux trust edge at its declaration and at its named proof.
set -- src/std/system/linux.blade src/std/core/ct.blade src/std/crypto/sha256.blade src/std/collections/ring.blade \
    src/std/collections/slab.blade src/std/collections/sort.blade
"$blade" audit "$@" >"$d/view"
matches() {
    found=$(grep -c "$2" "$3")
    [ "$found" -eq "$1" ]
}
matches 8 '^[(]axiom ' "$d/view"
if grep -Fq '(external ' "$d/view"; then
    fail 'external standard library import'
else
    [ "$?" -eq 1 ]
fi
trust=$(grep '^trust Linux ' "$d/view")
for sys in read:0 write:1 openat:257 close:3 mmap:9 munmap:11 exit_group:231; do
    ax=sys_${sys%:*}
    grep -Fq "(axiom $ax (depends linux_x86_64) (nr ${sys#*:})" "$d/view"
    grep -Fq "(by trust $ax)" src/std/system/linux.blade
    case " $trust " in *" Linux.$ax "*) ;; *) fail "missing $ax" ;; esac
done
case " $trust " in *' Linux.linux_x86_64 '*) ;; *) fail 'missing Linux ABI' ;; esac
trust_count=0
for field in $trust; do trust_count=$((trust_count+1)); done
[ "$trust_count" -eq 10 ]
matches 7 '[(]syscall[0-9]' src/std/system/linux.blade
for args in '(syscall3 0 fd (ptr dst) count)' '(syscall3 1 fd (ptr src) count)' \
    '(syscall4 257 dirfd (ptr path) flags mode)' '(syscall1 3 fd)' \
    '(syscall6 9 0 size 3 0x22 0xffffffffffffffff 0)' '(syscall2 11 base size)' '(syscall1 231 status)'; do
    grep -Fq "$args" src/std/system/linux.blade
done
"$blade" --mode=dev src/lex.blade src/parse.blade src/fmt.blade test/blade/headers.blade -o "$d/headers"
for file in "$@"; do
    IFS=' ' read -r head module <"$file"
    case $file:$module in
        */linux.blade:Linux|*/sha256.blade:Sha256|*/ct.blade:Ct|*/slab.blade:Slab|*/sort.blade:Sort|*/ring.blade:Ring) ;;
        *) fail "module mismatch: $file" ;;
    esac
    "$blade" core "$file"
    "$blade" fmt "$file" >"$d/fmt"
    cmp "$d/fmt" "$file"
    "$d/headers" <"$file" >"$d/header-view"
    n=$(grep -c '^  (fn ' "$file")
    matches "$n" '(fn ' "$d/header-view"
    matches "$n" '(spec' "$d/header-view"
    matches "$n" '^    (spec' "$file"
    matches "$n" '^    (proof' "$file"
    case $file in *ct.blade|*sha256.blade) matches "$n" '(meta ct true)' "$file" ;; esac
done

# Check the source predicates separately from the uninstrumented trace run.
mkdir "$d/guards"
"$blade" --mode=release src/lex.blade src/parse.blade src/fmt.blade test/blade/support.blade \
    test/blade/contract_source.blade test/blade/library_monitor.blade -o "$d/monitor"
for file in core/ct collections/ring collections/slab collections/sort; do
    "$d/monitor" "src/std/$file.blade" >"$d/guards/${file##*/}.blade"
done
"$d/monitor" "$d/sha256.blade" >"$d/guards/sha256.blade"
set -- test/blade/library_reference.blade test/blade/library_predicates.blade "$d/guards"/*.blade
"$blade" --mode=dev "$@" "$d/linux.blade" test/blade/support.blade test/blade/library_controls.blade -o "$d/checked"
observed=$("$d/checked" "$d/checked-data" "$d/maps")
[ "$observed" = "$checks" ]
cmp "$d/checked-data" "$d/expected"
"$blade" --mode=dev "$@" test/blade/support.blade test/blade/library_trace.blade -o "$d/observed"
for variant in zero noise equal first middle last; do "$d/observed" "$variant"; done
printf 'library_checked_replays=%s\n' "$checks"
# Require the precise exit from the parsed requires clause, not a bounds
# trap or a plausible ordinary return. Use runtime lengths so the call
# reaches that clause instead of being rejected by static range analysis.
cat_program() {
    printf '%s\n' '(module Invalid (export main) (import Slab Ring Sort Sha256 Ct)
  (fn main (params) u64 (uses linux) (bounds (stack 262144) (heap 69632) (steps 4294967296))
    (body (var state Ring (ring_init)) (let r (ref state)) (var a (array u32 1025))
      (let data (mmap 65537)) (var out (array u8 32))' "$1" '(return 0))))'
}
# A raw slice can no longer stand in for a Slab, even in Dev mode.
cat_program '(var raw (array u64 1)) (call slab_free (window raw 0 (- (argc) 1)) 0)' >"$d/invalid.blade"
expect_status 21 "$blade" --mode=dev "$@" "$d/invalid.blade" -o "$d/invalid" 2>"$d/reason"
no_output "$d/invalid"
grep -Fq "expected '(ref Slab)'" "$d/reason"

# Only this disposable copy admits impossible queue states. The guards
# themselves still come from the actual requires clauses in Ring.
. test/blade/opaque.sh
open_record Ring RingState <src/std/collections/ring.blade >"$d/open.blade"
"$d/monitor" "$d/open.blade" >"$d/guards/ring.blade"
negative=0
for invocation in '(call ring_at r (- (argc) 1))' '(set! r.head 64) (call push r 1)' \
    '(set! r.size 65) (call pop r)' '(call ct_select_u64 (+ 1 (argc)) 10 12)' '(call ct_eq_bytes "123" (window "12" 0 (+ (argc) 1)))' \
    '(call digest (window data 0 (+ 65536 (argc))) out)' '(put a 0 2) (put a 1 1) (call binary_search (window a 0 2) 1)' \
    '(call quicksort (window a 0 (+ 1024 (argc))))'; do
    cat_program "$invocation" >"$d/invalid.blade"
    "$blade" --mode=dev "$@" "$d/invalid.blade" -o "$d/invalid"
    status 89 "$d/invalid"
    negative=$((negative+1))
done
printf 'library_precondition_rejections=%s\n' "$negative"
