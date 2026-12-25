# Run the examples themselves, supplying only their external primitives.
# Instrument every quicksort activation, including the loop's exit edge.
for example in quicksort slab elf64; do
    while IFS= read -r line; do
        case $line in
            "  (type Page u32)") continue;;
            *") Page") line="${line%Page}u32";;
            '  (import)') line='  (import Primitives)';;
            '      (when (<= (len a) 1) (body (return unit)))')
                printf '      (let before (bag a))\n'
                line='      (when (<= (len a) 1) (body (call verify-sorted a before) (return unit)))';;
            '          (when (<= (at a j) pivot)') printf '          (call partition a split j pivot before)\n';;
            '      (call swap a last split)') printf '      (call partition a split last pivot before)\n';;
            '      (return unit))))')
                if [ "$example" = quicksort ]; then printf '      (call verify-sorted a before)\n'; fi;;
        esac
        printf '%s\n' "$line"
    done <"grammar/examples/$example.blade" >"$d/$example.blade"
done
[ "$(grep -c -F "(call partition " "$d/quicksort.blade")" = 2 ]
[ "$(grep -c -F "(call verify-sorted " "$d/quicksort.blade")" = 2 ]
quiet 0 "$blade" --mode=release "$suite/examples.blade" "$suite/primitives.blade" \
    grammar/examples/kernel.blade "$d/elf64.blade" "$d/slab.blade" "$d/quicksort.blade" -o "$d/examples"
quiet 0 "$d/examples"
# Direct implements Core, so instantiate the external std.K and expand only
# the two literal vec.add32/load4/store4 groups. Do not use std's compress.
constants() {
    printing=no
    while IFS= read -r row; do
        case $row in '  (const K') printing=yes;; esac
        if [ "$printing" = yes ]; then
            printf '%s\n' "$row"
            case $row in *'))') return;; esac
        fi
    done <src/std/sha256.blade
    fail 'missing K'
}
lanes() {
    idx=$1; shift
    for word do
        printf '      (put state %s (add32 (at state %s) %s))\n' "$idx" "$idx" "$word"
        idx=$((idx+1))
    done
}
while IFS= read -r line; do
    case $line in
        '  (import std vec)') printf '  (import)\n'; constants; continue;;
        *std.K*) line="${line%std.K*}K${line#*std.K}";;
        '      (var lo (vec u32 4) (vec.add32 (vec.load4 state 0) (vec.u32x4 a b c d)))') continue;;
        '      (var hi (vec u32 4) (vec.add32 (vec.load4 state 4) (vec.u32x4 e f g h)))') continue;;
        '      (call vec.store4 state 0 lo)') lanes 0 a b c d; continue;;
        '      (call vec.store4 state 4 hi)') lanes 4 e f g h; continue;;
        *vec.*) fail "unhandled vector operation: $line";;
    esac
    printf '%s\n' "$line"
done <grammar/examples/sha256.blade >"$d/sha256.blade"
quiet 0 "$blade" --mode=trace "$suite/digest.blade" "$d/sha256.blade" -o "$d/digest"
while read -r length blocks digest; do
    case $length in abc) printf abc >"$d/in";; *) "$oracle" a "$length" >"$d/in";; esac
    printf '%s\n' "$digest" | hex >"$d/want"
    status 0 "$d/digest" <"$d/in"; cmp "$d/want" "$d/out"
    if [ "$length" = 0 ]; then
        size=$(wc -c <"$d/err"); [ "$size" -gt 0 ] && [ $((size%16)) = 0 ] || fail 'missing trace'
        cp "$d/err" "$d/reference"
    fi
    : >"$d/trace"
    while [ "$blocks" -gt 0 ]; do cat "$d/reference" >>"$d/trace"; blocks=$((blocks-1)); done
    cmp "$d/trace" "$d/err"; checks=$((checks+1))
done <<'EOF'
0 1 e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
abc 1 ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
55 1 463eb28e72f82e0a96c0a4cc53690c571281131f672aa229e0d45ae59b598b59
56 2 da2ae4d6b36748f2a318f23e7ab1dfdf45acdc9d049bd80e59de82a60895f562
256 5 40aff2e9d2d8922e47afd4648e6967497158785fbd1da870e7110266bf944880
EOF
