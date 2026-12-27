# Remove just the opaque alias in a disposable copy. Keep all fields,
# invariants and operations so the generated code must be identical.
open_record() (
    public=$1 private=$2 found=0
    while IFS= read -r line; do
        case $line in
            "  (type $public $private)") found=$((found + 1)); continue ;;
            "  (struct $private"|"  (struct $private "*) line="  (struct $public (open-record)${line#*"$private"}" ;;
            '  (struct Frame'|'  (struct Stream') line="$line (open-record)" ;;
            *"$private"*) line=${line%%"$private"*}$public${line#*"$private"} ;;
        esac
        printf '%s\n' "$line"
    done
    [ "$found" = 1 ]
)

# Keep the failure site in the client. Reject default initialization,
# direct construction, observation, mutation and raw storage escape.
private_record() (
    compiler=$1 source=$2 open=$3 module=$4 type=$5 init=$6 field=$7 constructor=$8
    shift 8
    "$compiler" audit "$@" "$source" >"$d/exports"
    grep -Fxq "(type $type)" "$d/exports"
    for attempt in "(var forged $type)" "(let forged $constructor)" \
        "(let leak obj.$field)" "(set! obj.$field 1)" '(let raw (view-as u8 (ref-window (ref obj))))'; do
        cat >"$d/forgery.blade" <<BLADE
(module Forgery (export main) (import $module)
  (fn main (params) u64 (bounds (stack 16384) (steps 1024))
    (body $init $attempt (return 0))))
BLADE
        # Ensure the same expression really is valid with visible fields.
        fresh_build "$d/allowed" "$compiler" build "$@" "$open" "$d/forgery.blade"
        clear_output "$d/forgery"
        expect_status 23 "$compiler" build "$@" "$source" "$d/forgery.blade" -o "$d/forgery" 2>"$d/error"
        no_output "$d/forgery"
        grep -Fq 'private record representation' "$d/error"
    done
)
