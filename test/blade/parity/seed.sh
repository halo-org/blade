# Verify offsets and symbolic displacements against each seed's own notes.
# Relative targets are resolved only after recording all forward labels.
annotations() (
    set -f
    # Rebuild each base-39 key from its spelling, not the annotated value.
    packed() {
        key=0 left=$1
        while [ -n "$left" ]; do
            ch=$(printf %d "'${left%"${left#?}"}")
            if [ "$ch" -lt 97 ]; then digit=$((ch-21)); else digit=$((ch-96)); fi
            key=$((key*39+digit)); left=${left#?}
        done
        n=$2 actual=
        while [ "$n" -gt 0 ]; do
            actual=$actual$(printf %02x $((key%256)))
            key=$((key/256)); n=$((n-1))
        done
        [ "$key" = 0 ] || fail "key too large: $1"
    }
    pc=0 labels= targets= found= words= count=0 key_width=1 registers=
    : >"$d/body"
    while IFS= read -r line; do
        set -- ${line%%#*}
        [ "$#" -gt 0 ] || continue
        code=; for piece do code=$code$piece; done
        set -- ${line#*#}
        [ "$((0x$1))" = "$pc" ] || fail "$line"
        shift
        case $1 in *:)
            label=${1%:}; shift
            case " $labels" in *" $label="*) fail "duplicate $label";; esac
            labels="$labels $label=$pc";;
        esac
        if [ "$pc" -ge 120 ]; then printf '%s\n' "$code" >>"$d/body"; fi
        pc=$((pc+${#code}/2))
        case $1 in
            j*|call)
                case "$1 $2" in
                    'call r8') op=41ffd0;; 'call r9') op=41ffd1;; 'call r11') op=41ffd3;;
                    'call r13') op=41ffd5;; 'call r10') op=41ffd2;; *) op=;;
                esac
                if [ -n "$op" ]; then
                    [ "$op" = "$code" ] || fail "$line"
                    found="$found $op"; continue
                fi
                dest=$2; width=4; if [ "${#code}" = 4 ]; then width=1; fi;;
            \"*)
                name=${1#\"}; name=${name%\"}
                case $name in ''|*[!a-z]*|????????*) fail "$line";; esac
                case " $words " in *" $name "*) fail "duplicate $name";; esac
                words="$words $name"; count=$((count+1))
                packed "$name" "$key_width"
                case $actual in 00*|01*) fail "reserved key prefix: $name";; esac
                suffix=$(printf %02x "$2")
                [ "$code" = "$actual$suffix" ] || fail "$line"
                continue;;
            .short)
                case " $labels" in *' registers='*) registers=$registers$code;; esac
                continue;;
            .byte)
                if [ "$count" -gt 0 ]; then
                    case "$code:$2" in
                        00:0) key_width=$((key_width+1));;
                        01:1) [ "$count" = 42 ] && [ "$key_width" = 5 ] || fail "$line";;
                        *) fail "$line";;
                    esac
                fi
                continue;;
            *) case $* in
                *'[rip+'*) dest=${*##*rip+}; dest=${dest%\]}; width=4;;
                *) continue;;
            esac;;
        esac
        rel=0; mul=1
        while [ "$width" -gt 0 ]; do
            prefix=${code%??}; byte=${code#"$prefix"}; code=$prefix
            rel=$((rel*256+0x$byte)); mul=$((mul*256)); width=$((width-1))
        done
        if [ "$rel" -ge $((mul/2)) ]; then rel=$((rel-mul)); fi
        targets="$targets $dest=$((pc+rel))"
    done <"seed/$seed.hex"
    for target in $targets; do
        case " $labels " in *" $target "*) ;; *) fail "branch to $target";; esac
    done
    { "$oracle" h "$pc"; hex <"$d/body"; } >"$d/image"
    cmp "$d/image" "$d/$seed"
    if [ "$seed" = hex0 ]; then [ "$pc" -le 380 ]; exit; fi
    [ "$count" = 42 ]
    for op in 41ffd0 41ffd1 41ffd3 41ffd5 41ffd2; do
        case $found in *" $op"*) ;; *) fail "missing indirect $op";; esac
    done
    location() { loc=${labels#*" $1="}; printf %d "${loc%% *}"; }
    instruction() {
        mnemonic=$1; shift
        opcode=$(printf "$@")
        line=$(grep -F "$mnemonic" seed/asm0.hex)
        [ "${line%% *}" = "$opcode" ] || fail "$mnemonic: expected $opcode"
    }
    token=$(location token)
    peek=$(location peek)
    number=$(location number)
    encode=$(location encode)
    reg=$(location reg)
    verbs=$(location verbs)
    table=$(location registers)
    n=$((4194304+token))
    instruction 'mov r8d, BASE+token-start' '41b8%02x%02x4000' $((n%256)) $((n/256%256))
    delta=$((peek-token))
    instruction "lea r13d, [r8+$delta]" '458d68%02x' "$delta"
    delta=$((number-peek))
    instruction "lea r11d, [r13+$delta]" '458d5d%02x' "$delta"
    delta=$((encode-token))
    instruction "lea r10d, [r8$delta]" '458d50%02x' $((256+delta))
    delta=$((reg-number))
    instruction "lea r9d, [r11+$delta]" '458d4b%02x' "$delta"
    delta=$((verbs-reg))
    instruction "lea ebx, [r9+$delta]" '418d59%02x' "$delta"
    [ $((verbs-table)) = 32 ]
    instruction "movzx edx, word ptr [r9+rcx*2+$delta]" '410fb75449%02x' "$delta"
    expected=
    for reg in rax rcx rdx rbx rsp rbp rsi rdi r8 r9 r10 r11 r12 r13 r14 r15; do
        packed "$reg" 2
        expected=$expected$actual
    done
    [ "$registers" = "$expected" ] || fail 'register keys'
    [ "$code" = 01 ] || fail 'missing dictionary terminator'
)
for seed in hex0 asm0; do annotations; checks=$((checks+1)); done

convert() {
    if [ "$1" = 0 ]; then pass 0 "$d/hex0"; else reject 1 "$d/hex0"; fi
    [ ! -s "$d/err" ] && cmp "$d/want" "$d/out" || fail "hex0: byte $i"
}
i=0
: >"$d/want"
convert 0 </dev/null
printf '?' >"$d/in"; convert 1 <"$d/in"
printf 'f?' >"$d/in"; convert 1 <"$d/in"
printf '# dead\n;beef' >"$d/in"; convert 0 <"$d/in"
bytes 15 >"$d/want"; convert 1 <<'EOF'
0f#ignored
 0
EOF
bytes 0 171 >"$d/want"; printf '00abF# no last digit' >"$d/in"; convert 1 <"$d/in"
bytes 18 52 >"$d/want"; printf '1 ;\377\000\r\n2#Z\r3\v\f4' >"$d/in"; convert 0 <"$d/in"
while [ "$i" -lt 256 ]; do
    ch=$(printf '\\0%03o' "$i")
    case $i in
        48|49|5[0-7]) digit=$((i-48));;
        6[5-9]|70) digit=$((i-55));;
        9[7-9]|10[0-2]) digit=$((i-87));;
        *) digit=-1;;
    esac
    if [ "$digit" -ge 0 ]; then
        printf '%b%b' "$ch" "$ch" >"$d/in"; bytes $((digit*17)) >"$d/want"
        convert 0 <"$d/in"
    else
        case $i in
            35|59|32|9|10|11|12|13)
                case $i in 35|59) ch="${ch}deadz\n";; esac
                printf 'f%b0' "$ch" >"$d/in"; bytes 240 >"$d/want"; convert 0 <"$d/in";;
            *)
                bytes 18 >"$d/want"
                printf '12%b34' "$ch" >"$d/in"; convert 1 <"$d/in"
                printf '12a%b4' "$ch" >"$d/in"; convert 1 <"$d/in";;
        esac
    fi
    i=$((i+1))
done
bytes 218 188 1 >"$d/want"
i=-12
while [ "$i" -le 2 ]; do
    { "$oracle" b $((16384+i)) 32; printf 'd#'; "$oracle" b 32768 120; printf '\ra ;99\nB\tC01'; } >"$d/in"
    convert 0 <"$d/in"; i=$((i+1))
done
"$oracle" r 16384 A0 >"$d/in"; printf Z >>"$d/in"
"$oracle" b 16384 160 >"$d/want"; convert 1 <"$d/in"
"$oracle" r 16384 ff >"$d/in"; "$oracle" b 16384 35 >>"$d/in"
"$oracle" b 16384 255 >"$d/want"; convert 0 <"$d/in"
# SIGXFSZ ignored: first write is clipped, retry must report EFBIG.
rc=0
(trap '' 25 && ulimit -f 1 || exit 2; exec "$d/hex0" <"$d/in" >"$d/clip") || rc=$?
size=$(wc -c <"$d/clip")
[ "$rc" = 1 ] && { [ "$size" = 512 ] || [ "$size" = 1024 ]; } || fail 'short write'
"$oracle" b "$size" 255 >"$d/want"; cmp "$d/want" "$d/clip"
controls=$((controls+1))
for seed in hex0 asm0; do
    rejected 1 "$d/$seed" <&-
    case $seed in hex0) printf ff;; asm0) printf ret;; esac >"$d/in"
    rc=0; "$d/$seed" <"$d/in" >/dev/full || rc=$?
    [ "$rc" = 1 ] || fail "$seed write error"
    controls=$((controls+1))
done

assemble() {
    pass 0 "$d/asm0" <"$d/in"
    cmp "$d/want" "$d/out" || fail "asm0: $*"
}
encoding() {
    printf %s "$1" >"$d/in"
    { "$oracle" h $((120+${#2}/2)); hex_text "$2"; } >"$d/want"
    assemble "$1"
}
"$oracle" p 0 >"$d/in"; "$oracle" p 1 >"$d/want"; assemble 'register pairs'
while IFS='|' read -r text digits; do encoding "$text" "$digits"; done <<'EOF'
test rax,-1 test r10,1|48a9ffffffff49f7c201000000
test r15,r9 test [r12-8],r10|4d85cf4d855424f8
imul r8,r10 cqo idiv rcx|4d0fafc2489948f7f9
inc r13 dec rbx not r9 neg rsi|49ffc548ffcb49f7d148f7de
sar r11,1 sar rdx,0 sar r8,63|49d1fb48c1fa0049c1f83f
mov r8,[r12+128]|4d8b842480000000
mov [rbp-128],r9|4c894d80
movb r15,[r13]|4d0fb67d00
movb [rsp-129],rsi|4088b4247fffffff
sub r10,[r11+127]|4d2b537f
xor [rax],r15|4c317800
shl r14,0 shr r10,63|49c1e60049c1ea3f
mov r8,0xffffffff|41b8ffffffff
mov rdi,-2147483648|48c7c700000080
mov r15,0x100000000|49bf0000000001000000
cmp rax,-128 add rbx,128|4883f8804881c380000000
:a jmp A :A lea r9,a|e9000000004c8d0df4ffffff
db 255 dd 0x1234abcd dq -9223372036854775808|ffcdab34120000000000000080
dq 18446744073709551615|ffffffffffffffff
" # " db 34 # discarded|20232022
EOF
for op in 0:jo 2:jb 3:jae 4:je 5:jne 6:jbe 7:ja 8:js 9:jns 12:jl 13:jge 14:jle 15:jg; do
    opcode=$(printf '0f%02x00000000c3' $((128+${op%:*})))
    encoding "${op#*:} .L :.L ret" "$opcode"
done
while IFS= read -r text; do
    printf %s "$text" >"$d/in"; rejected 1 "$d/asm0" <"$d/in"
done <<'EOF'

#
mov rax
mov r16,rax
push ra
push rax0
push r8z
push R8
push r08
Mov rax,1
ret0
jx 1
avh9
push avea
push rAx
rEt
syscall0
syscalL
db -1
dd -1
test rax,2147483648
test rax,-2147483649
test rbx
inc r16
dec
neg 1
not [rsp]
jo missing
js
jns
imul rax
imul rdx,4
idiv
sar rax,64
sar rcx,-1
mul
mov rax,1x
add rax,2147483648
and rax,-2147483649
shl rax,64
shr rax,-1
dq 0x
db 256
dd 4294967296
dq -9223372036854775809
dq 18446744073709551616
movb rax,1
:a ret :a
jmp missing
lea rax,undef
call
"abc
mov rax,[rax
mov rax,[rax+2147483648]
mov [rsp], [rsp]
mov rax,[rax-2147483649]
mov eax,rax
mov rax,al
EOF
printf 'ret\000ret' >"$d/in"; rejected 1 "$d/asm0" <"$d/in"
encoding ret c3
"$oracle" b 1048573 32 >>"$d/in"; assemble '1 MiB'
printf ' ' >>"$d/in"; rejected 1 "$d/asm0" <"$d/in"
"$oracle" l 65536 >"$d/in"; assemble '65536 labels'
printf ' :many' >>"$d/in"; rejected 1 "$d/asm0" <"$d/in"
count=$(((1048576-6)/5))
{ "$oracle" r "$count" 'dq-1 '; printf 'db 123'; } >"$d/in"
{ "$oracle" h $((121+8*count)); "$oracle" b $((8*count)) 255; printf '{'; } >"$d/want"
assemble 'dense qwords'
pass 0 "$d/asm0" <<'EOF'

        mov rax,-37 cqo mov r9,5 idiv r9
        cmp rax,-7 jne fail cmp rdx,-2 jne fail
        test rax,rax jns fail sar rax,1 neg rax
        imul rax,r9 jo fail cmp rax,20 jne fail
        inc rax test rax,1 je fail dec rax not rax
        test rax,rax js negative
        :fail mov rdi,1 jmp exit
        :negative not rax test rax,rax jns positive jmp fail
        :positive mov rax,0x4000000000000000 imul rax,r9 jo overflow jmp fail
        :overflow xor rdi,rdi
        :exit mov rax,60 syscall
EOF
chmod +x "$d/out"; cp "$d/out" "$d/signed"; quiet 0 "$d/signed"
expect_output 200 grep -c '^[a-z]' test/fixtures/fib.asm
pass 0 "$d/asm0" <test/fixtures/fib.asm
cp "$d/out" "$d/fib"; chmod +x "$d/fib"
n=0
while [ "$n" -le 93 ]; do
    "$oracle" f "$n" >"$d/want"
    for format in '%d' '0x%x\n' '0X%X\n'; do
        printf "$format" "$n" >"$d/in"; pass 0 "$d/fib" <"$d/in"; cmp "$d/want" "$d/out"
    done
    n=$((n+1))
done
printf 'expected 0..93\n' >"$d/want"
for arg in '' '\n' 94 -1 0x 0x5E 0x/ 0x0x1 123foo; do
    printf '%b' "$arg" >"$d/in"; reject 2 "$d/fib" <"$d/in"
    [ ! -s "$d/out" ]; cmp "$d/want" "$d/err"
done
# Benchmark-sized inputs: check all bytes once, without timing a host tool.
hexblock=$(i=0; while [ "$i" -lt 256 ]; do printf '%02x' "$i" || exit $?; i=$((i+1)); done)
"$oracle" r 512 "$hexblock" >"$d/in"; "$oracle" a 131072 >"$d/want"; convert 0 <"$d/in"
"$oracle" e 1 <"$d/fib" >"$d/want"; cmp "$d/want" "$d/fib"
# Suffix every label and reference. Each copy's relative code must match.
repeat_fib() {
    i=0
    while [ "$i" -lt 256 ]; do
        while IFS= read -r line; do
            case $line in
                :*' '*) line="${line%% *}$i ${line#* }";;
                :*|j*|call*|lea*) line=$line$i;;
            esac
            printf '%s\n' "$line"
        done <test/fixtures/fib.asm
        i=$((i+1))
    done
}
repeat_fib >"$d/in"; "$oracle" e 256 <"$d/fib" >"$d/want"; assemble '256 fib copies'
