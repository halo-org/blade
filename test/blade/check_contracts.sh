#!/bin/sh
# No arguments: bootstrap from the seed. Pass a fresh bootstrap directory
# to share the fixed points with test.sh. --list prints every computed peak.
set -eu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}/../.." ;; esac
lisp=boot/boot.lisp
list=
if [ "${1:-}" = --list ]; then list=--list; shift; fi
if [ "${1:-}" = --boot ] && [ "$#" -ge 2 ]; then lisp=$2; shift 2; fi
if [ "$#" -gt 1 ]; then
    printf 'usage: %s [--list] [--boot FILE] [bootstrap-directory]\n' "$0" >&2
    exit 1
fi
mkdir -p build
d=build/contracts-$$
mkdir "$d"
trap 'rm -rf "$d"' 0
trap 'exit 1' HUP INT TERM
boot=${1:-$d/boot}
if [ ! -x "$boot/blade_rel" ]; then ./bootstrap.sh "$boot"; fi
compiler=$boot/blade_rel
image=$d/blade0
for module in arena lex parse fmt check mir vcgen kernel solver opt x64 elf64 tval direct wasm32 main; do
    [ -f "src/$module.blade" ]
done
"$compiler" check src/*.blade
"$compiler" core src/*.blade
"$compiler" audit src/*.blade >"$d/public"
while IFS= read -r line; do
    case $line in
        'trust '*' (external '*|'trust '*' (ambiguous '*) printf '%s\n' "$line" >&2; exit 1 ;;
    esac
done <"$d/public"
checker=test/blade/check_contracts.blade
"$compiler" fmt "$checker" >"$d/canonical"
cmp "$checker" "$d/canonical"
"$compiler" --mode=release src/lex.blade src/parse.blade src/fmt.blade \
    test/blade/support.blade "$checker" -o "$d/audit"
"$boot/lisp0" "$lisp" src/*.blade -o "$image"
"$d/audit" $list "$image" src/*.blade

# Only the expected refusal at the right stage counts. An unrelated parse
# failure, compiler failure, execution trap or missing input fails the run.
controls=0
reject() {
    expected=$1
    shift
    status=0
    "$@" >"$d/log" 2>&1 || status=$?
    if [ "$status" -ne "$expected" ]; then
        printf '%s expected exit %s, got %s\n' "$case_name" "$expected" "$status" >&2
        while IFS= read -r line; do printf '%s\n' "$line" >&2; done <"$d/log"
        exit 1
    fi
    controls=$((controls + 1))
}

# Change only arena-map. Format each variant first so noncanonical bytes
# cannot accidentally make the negative controls pass.
arena() {
    phase=before
    while IFS= read -r line; do
        case "$phase:$line" in
            'before:  (fn arena-map '*) phase=header ;;
            'header:    (bounds '*)
                case $case_name in
                    overclaim) line='    (bounds (stack 88) (heap 1073741824) (steps 64))' ;;
                    underclaim) line='    (bounds (stack 72) (heap 1073741824) (steps 64))' ;;
                esac ;;
            'header:    (spec'*)
                case $case_name in
                    missing) phase=skip; continue ;;
                    constant) phase=skip; printf '(spec (requires true) (ensures (== a a)))\n'; continue ;;
                    impossible) phase=skip; printf '(spec (requires (and false (valid a))) (ensures (valid a)))\n'; continue ;;
                    unrelated) phase=skip; printf '(spec (requires true) (ensures (ok result)))\n'; continue ;;
                esac ;;
            'skip:    (body'*|'header:    (body'*)
                phase=after
                if [ "$case_name" = frame ]; then
                    printf '%s\n' "$line" '      (var padding (array u64 16))'
                    continue
                fi ;;
            skip:*) continue ;;
        esac
        printf '%s\n' "$line"
    done <src/arena.blade
    [ "$phase" = after ]
}
set -- src/*.blade
[ "$1" = src/arena.blade ]
shift
for case_name in missing constant impossible unrelated overclaim underclaim frame; do
    arena >"$d/variant"
    "$compiler" fmt "$d/variant" >"$d/arena.blade"
    case $case_name in
        overclaim|underclaim) reject 8 "$d/audit" "$image" "$d/arena.blade" "$@" ;;
        frame)
            # Conversely hold the annotations fixed and alter the actual ELF.
            "$boot/lisp0" "$lisp" "$d/arena.blade" "$@" -o "$d/larger"
            reject 8 "$d/audit" "$d/larger" src/*.blade ;;
        *)
            reject 4 "$d/audit" "$image" "$d/arena.blade" "$@"
            if [ "$case_name" != unrelated ]; then reject 4 "$compiler" audit "$d/arena.blade"; fi ;;
    esac
done

# Perturb one exact structural ceiling at a time, keeping the compiler
# program and emitted instructions unchanged.
for case_name in heap steps; do
    active=no
    while IFS= read -r line; do
        case $line in
            '  (fn main '*) active=yes ;;
            '    (bounds '*)
                if [ "$active" = yes ]; then
                    case $case_name in
                        heap) line="${line%%(heap *}(heap 1) (steps ${line##*(steps }" ;;
                        steps) line="${line%%(steps *}(steps 9223372036854775807))" ;;
                    esac
                    active=done
                fi ;;
        esac
        printf '%s\n' "$line"
    done <src/main.blade >"$d/variant"
    [ "$active" = done ]
    "$compiler" fmt "$d/variant" >"$d/main.blade"
    set -- "$image"
    for src in src/*.blade; do
        if [ "$src" = src/main.blade ]; then src=$d/main.blade; fi
        set -- "$@" "$src"
    done
    reject 5 "$d/audit" "$@"
done
case_name=truncated
reject 6 "$d/audit" /dev/null src/*.blade
printf 'contract_controls=%d\n' "$controls"
