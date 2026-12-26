# All value, capture, tail-call, cyclic GC, byte and reader tests run
# again with a 4 KiB copying space. Require the heap control to trip.
size=$(wc -c <"$vm")
[ "$size" -le 10240 ]
expect_output 1 grep -c '16777216  # bytes per semispace' lisp/lisp0.asm
while IFS= read -r line; do
    case $line in *'16777216  # bytes per semispace'*) line="${line%16777216*}4096";; esac
    printf '%s\n' "$line"
done <lisp/lisp0.asm >"$d/tiny.asm"
pass 0 "$d/asm0" <"$d/tiny.asm"; cp "$d/out" "$d/tiny"; chmod +x "$d/tiny"
program=$d/in.lisp
lisp() {
    cat >"$program"; printf '%b' "$1" >"$d/want"
    pass 0 "$interp" "$program"; cmp "$d/want" "$d/out" || { cat "$program" >&2; fail 'lisp output'; }
}
diagnostic() {
    message=$1; shift; reject 1 "$@"
    grep -F -q "$message" "$d/err" || { cat "$d/err" >&2; fail "missing diagnostic: $message"; }
}
# Deterministic signed operands; shell division truncates toward zero.
: >"$d/math"; : >"$d/results"; i=0; rng=727774
next_number() { rng=$(((1664525*rng+1013904223)%4294967296)); }
while [ "$i" -lt 512 ]; do
    next_number; x=$((rng%200000000-100000000))
    next_number; y=$((1+rng%99999999)); if [ $((rng%4)) -lt 2 ]; then y=$((-y)); fi
    case $((i%5)) in
        0) op=+; v=$((x+y));; 1) op=-; v=$((x-y));; 2) op='*'; v=$((x*y));;
        3) op=/; v=$((x/y));; 4) op=%; v=$((x-x/y*y));;
    esac
    if [ $((i%2)) = 0 ]; then op="(if (< $x $y) $op $op)"; fi
    printf '(print (%s %s %s))\n' "$op" "$x" "$y" >>"$d/math"
    printf '%s\n' "$v" >>"$d/results"; i=$((i+1))
done
# Golden encoding for emit.lisp: 6*7 minus (256 leaves of 3 minus 768).
tree=6803000000; i=0
while [ "$i" -lt 8 ]; do tree=$tree${tree}5f5801f850; i=$((i+1)); done
"$oracle" h 2714 >"$d/elf"
hex_text "680600000068070000005f580fafc750${tree}68000300005f5829f8505f5829f8505fb83c0000000f05" >>"$d/elf"
for interp in "$vm" "$d/tiny"; do
    "$oracle" e 1 <"$interp" >"$d/want"; cmp "$d/want" "$interp"
    lisp '' </dev/null
    lisp '1\n42\n(() a -3 #f #t)\n(2 . 3)\n#t\n#t\n#t\n#f\n3\na\nb\n-4611686018427387904\n4611686018427387903\n' <<'EOF'
; comment
(print (if #f missing 1)) (print (if #t 42 (/ 1 0)))
(print '(() a -3 #f #t)) (print (cons 2 3))
(print (eq? 'thing 'thing)) (print (null? (cdr '(x))))
(print (pair? (cons 0 1))) (print (pair? '()))
(print (length "a\nb")) (print "a\nb")
(print -4611686018427387904) (print 4611686018427387903)
EOF
    lisp '3\n6\n7\n123\n42\n-1\n#t\n' <<'EOF'
(define make (lambda (a) (lambda (b) (lambda (c) (+ a (+ b c))))))
(define inc ((make 1) 0)) (gc) (print (inc 2))
(print ((lambda (+) (+ 8 2)) -))
(print (((lambda (x) (lambda (x) x)) 5) 7))
(print ((lambda () 123)))
(define f (lambda (op a b) (op a b)))
(print (f * 6 7)) (print (f (lambda (a b) (- a b)) 6 7))
(print ((if #t gc +)))
EOF
    lisp '#f\n' <<'EOF'
(define even (lambda (n) (if (= n 0) #t (odd (- n 1) 99))))
(define odd (lambda (n x) (begin x (if (= n 0) #f (even (- n 1))))))
(print (even 1000001))
EOF
    lisp '((0) 1)\n#t\nhello\n255\n#t\n#(0 0 0)\n0\n' <<'EOF'
(define root (vector 3))
(vector-set! root 0 root)
(define box (lambda (x) (lambda () x)))
(vector-set! root 1 (box (cons 'hello (make-bytes 33))))
(vector-set! root 2 (cdr ((vector-ref root 1))))
(bytes-set! (vector-ref root 2) 32 255)
(define churn (lambda (n v) (if (< n 1) v
   (begin (vector 9) (make-bytes 40) (churn (- n 1) (cons n '()))))))
(print (cons (cons 0 '()) (churn 50000 '())))
(gc) (print (= root (vector-ref root 0)))
(print (car ((vector-ref root 1))))
(print (bytes-ref (cdr ((vector-ref root 1))) 32))
(print (= (vector-ref root 2) (cdr ((vector-ref root 1)))))
(print (vector 3)) (print (length (make-bytes 0)))
EOF
    lisp '(a 123 xyz #f)\n#t\n(quote foo)\n(new-symbol)\n#t\n#t\n#t\n#t\n#t\n#f\nA\n#(#<cycle>)\n#(#<cycle>)\n' <<'EOF'
(define datum (read "(a 123 \"xyz\" #f) ; done"))
(gc) (print datum) (print (eq? (car datum) 'a))
(print (read "'foo")) (print (read "(new-symbol)"))
(print (symbol? 'a)) (print (bytes? "")) (print (number? -5))
(print (vector? (vector 0))) (print (null? nil)) (print (argv 1))
(emit-byte 65) (emit-byte 10)
(define cyc (vector 1)) (vector-set! cyc 0 cyc)
(print cyc) (gc) (print cyc)
EOF
    lisp '10\n1\n42\n42\n42\n42\n5\n#t\n#f\n#t\n#t\n#f\n#t\n255\n' <<'EOF'
(print (let ((x 10) (y 20)) (let ((x y) (y x)) (- x y))))
(define counter 0)
(define bump (lambda () (set! counter (+ counter 1))))
(print (let ((a (bump)) (b (bump))) (- b a)))
(print (let () (begin (set! counter 42) counter)))
(define box (lambda (x)
  (cons (lambda (z) (set! x (+ x z))) (lambda () x))))
(define p (box 3)) (gc) (print ((car p) 39)) (gc) (print ((cdr p)))
(print (let ((n 40)) (set! n (+ 2 n)) n))
(print (let ((x 1)) (let ((f (lambda () x))) (set! x 5) (f))))
(print (not #f)) (print (not 0)) (print (<= 1 1)) (print (>= 0 -1))
(print (> 4 4)) (print (== -0x2a -42)) (print 0XfF)
EOF
    lisp '((module foo_bar (export foo.bar) (import) (fn foo-bar (+ <= != #t #f 57005))) bye)\n#t\n#t\n()\n(true false 42 -55)\n8\n255\n#t\n#f\n#t\n\t\n\r\\"\n' <<'EOF'
(define xs (read-all-from-bytes
  "; ignored\n(module foo_bar (export foo.bar) (import) (fn foo-bar (+ <= != #t #f 0xDeAd)))\n\"bye\""))
(gc) (print xs) (print (eq? (car (car xs)) 'module))
(print (bytes-eq? (symbol->bytes 'foo.bar) "foo.bar"))
(print (read-all-from-bytes ""))
(print (read "(true false 0x2a -55)"))
(define data "\x00\xFF\t\n\r\\\"\0")
(print (bytes-len data)) (print (bytes-ref data 1))
(define copy (bytes-slice data 0 8)) (gc)
(print (bytes-eq? data copy)) (bytes-set! data 0 23)
(print (bytes-eq? data copy)) (print (bytes-eq? "" (bytes-slice data 2 2)))
(print (bytes-slice copy 2 7))
EOF
    lisp '((7) b . #<cycle>)\n((7) b . #<cycle>)\n(#<cycle> . 5)\n#t\n' <<'EOF'
(define cycle '(a b)) (set-cdr! (cdr cycle) cycle)
(set-car! cycle (cons 7 '()))
(gc) (print cycle) (gc) (print cycle)
(define self (cons 0 5)) (set-car! self self) (print self)
(set-cdr! self (vector 1)) (vector-set! (cdr self) 0 self)
(gc) (print (eq? (vector-ref (cdr self) 0) self))
EOF
    lisp '99\n' <<'EOF'
(define loop (lambda (n data)
  (if (= n 0) (bytes-ref data 2)
      (let ((get (lambda () data)))
          (loop (- n 1) (bytes-slice (get) 0 17))))))
(print (loop 5000 (read "\"abcdefghijklmnopq\"")))
EOF
    lisp '3\n15\n#t\n#f\n5\n5\n7\n1\n' <<'EOF'
(define calc (lambda (x)
  (begin (lambda () x) (set! x (+ x 2)) (gc)
    (if (< x 10) (- x 1) (+ x 1)))))
(print (calc 2)) (print (calc 12))
(print ((lambda (x) (< x 3)) 2))
(print ((lambda (x) (pair? x)) #t))
(print ((lambda (x) (begin (lambda () x) (gc)
  (if (pair? x) (+ (car x) (cdr x)) 0))) (cons 2 3)))
(print ((lambda (+ x) (+ x 2)) - 7))
(print ((lambda (op x) (op x)) car '(7)))
(print ((lambda (n) (if (< n 5) 2 1)) 6))
EOF
    lisp '2\n101\n12\n42\n2\n3\n' <<'EOF'
(define sum (lambda (x) (if (< x -1) x (+ 2 (sum (+ x -3))))))
(print (sum 5))
(define step (lambda (n) (if (< n 1) n
  (begin (set! step (lambda (x) 99)) (+ 2 (step (- n 1)))))))
(print (step 1))
(define size (lambda (n) (if (< n 1) 10 (+ 1 (size (- n 1))))))
(print (size 2))
(define choose (lambda (x y) (begin (lambda () y) (gc)
  (if (pair? x) 1 (if (null? y) 2 (if (number? y) y 3))))))
(print (choose nil 42)) (print (choose 1 nil)) (print (choose 1 #f))
EOF
    lisp '()\n(a ab abc abcd abcde abcdef abcdefg abcdefgh abcdefghi)\n#t\n' <<'EOF'
(print (read-all-from-bytes ";done"))
(print (read-all-from-bytes "a ab abc abcd abcde abcdef abcdefg abcdefgh abcdefghi;end"))
(print (eq? (read "a@~!") 'a@~!))
EOF
    lisp '9\n9\n0\n254\n254\n255\n3\n120\n52\n#t\n#t\n#t\n' <<'EOF'
(define b (make-bytes 9))
(print (store-le! b 1 -258 8))
(print (store-le! b 9 0 0))
(print (bytes-ref b 0)) (print (bytes-ref b 1))
(print (bytes-ref b 2)) (print (bytes-ref b 8))
(print (store-le! b 0 0x12345678 3))
(print (bytes-ref b 0)) (print (bytes-ref b 2))
(define key (symbol-slot 'key)) (gc)
(print (= key (symbol-slot (read "key"))))
(print (< key 1024)) (print (>= key 0))
EOF
    lisp '((const n u64 @0xffffffffffffffff) @1234567890123456)\n(const n u64 0xffffffffffffffff) 1234567890123456\n(1234567890123456)\n1234567890123456\n((a 4660 123456789012345 1234567890123456))\n(@1234567890123456)\n#t\n(a 1)\n#f\n#t\n' <<'EOF'
(define src "(const n u64 0xffffffffffffffff) 1234567890123456")
(define module (read-s1 src)) (gc)
(print module) (print src)
(print (read-all-from-bytes "1234567890123456"))
(print (read "1234567890123456"))
(print (read-s1 "(a 0x1234 123456789012345 \"1234567890123456\")"))
(print ((lambda (r) (r "1234567890123456")) read-s1))
(print (eq? (car (cdr module)) '@1234567890123456))
(define pairs '((a 1) (b 2) (a 3)))
(print (assq 'a pairs)) (print (assq 'c pairs))
(print (eq? (assq 'b pairs) (car (cdr pairs))))
EOF
    for n in 256 0; do
        "$oracle" a "$n" >"$d/original"
        cat >"$program" <<'EOF'
(print (argv 0)) (define data (read-file (argv 1)))
(print (length data)) (gc) (write-file (argv 2) data)
EOF
        rm -f "$d/copy"
        pass 0 "$interp" "$program" "$d/original" "$d/copy"
        printf '%s\n%s\n' "$program" "$n" >"$d/want"
        cmp "$d/want" "$d/out"; cmp "$d/original" "$d/copy"
    done
    pass 0 "$interp" "$d/math"; cmp "$d/results" "$d/out"
    pass 0 "$interp" test/fixtures/fib.lisp; printf '317811\n' >"$d/want"; cmp "$d/want" "$d/out"
    rm -f "$d/emitted"; quiet 0 "$interp" test/fixtures/emit.lisp "$d/emitted"
    cmp "$d/elf" "$d/emitted"; quiet 42 "$d/emitted"
    : >"$d/want"; : >"$program"
    for action in define print; do
        name=prefix; i=0
        while [ "$i" -lt 40 ]; do
            case $action in
                define) printf '(define %s (cons %s nil))' "$name" "$i" >>"$program";;
                print) printf '(print (car %s))' "$name" >>"$program"; printf '%s\n' "$i" >>"$d/want";;
            esac
            i=$((i+1)); name=${name}x
        done
        printf '(gc)(gc)' >>"$program"
    done
    pass 0 "$interp" "$program"; cmp "$d/want" "$d/out"
    while IFS='|' read -r message text; do
        printf %s "$text" >"$program"; diagnostic "$message" "$interp" "$program"
    done <<'EOF'
wrong type|(assq 'a '(1))
wrong type|(assq 'a 3)
wrong type|(read-s1 1)
wrong type|(nil 1)
wrong arity|(define f (lambda (x y) (+ x (f (- x 1))))) (f 3 0)
wrong arity|(define f (lambda (x y) (f x))) (f 1 2)
out of bounds|(store-le! "x" 1 0 1)
out of bounds|(store-le! "" -1 0 0)
out of bounds|(store-le! (make-bytes 9) 0 1 9)
wrong type|(symbol-slot 1)
wrong type|(store-le! "" 0 #f 0)
wrong type|(store-le! "" 0 0 #f)
wrong type|((lambda (x) (+ x 2)) #t)
wrong type|((lambda (x) (< x 1)) nil)
arithmetic error|((lambda (x) (- x 1)) -4611686018427387904)
arithmetic error|((lambda (x) (+ x 1)) 4611686018427387903)
wrong type|((lambda (x) (cdr x)) 1)
out of bounds|(bytes-slice "abc" 1 0)
out of bounds|(bytes-slice "abc" -1 2)
out of bounds|(bytes-slice "abc" 0 4)
wrong type|(bytes-len (vector 1))
wrong type|(bytes-eq? "" 1)
wrong type|(set-car! 7 2)
undefined symbol|(set! missing 1)
invalid syntax|(set! + 42)
invalid syntax|(let (1) 1)
invalid syntax|(let ((x 1) (x 2)) x)
invalid syntax|(read-all-from-bytes "(x))")
invalid syntax|0x
invalid syntax|0x3fffzzzz
arithmetic error|0x4000000000000000
invalid syntax|"\xZZ"
expected failure|(error "expected failure")
EOF
done
while IFS='|' read -r message text; do
    printf '%b' "$text" >"$program"; diagnostic "$message" "$d/tiny" "$program"
done <<'EOF'
invalid syntax|(
invalid syntax|)
invalid syntax|'
invalid syntax|(lambda (x x) x)
invalid syntax|(define + 1)
invalid syntax|(read "1 2")
invalid syntax|(read "(")
invalid syntax|(begin)
invalid syntax|(if 1 2)
invalid syntax|"unfinished
invalid syntax|1\0bad
wrong arity|(+ 1)
wrong arity|((lambda (n) n))
wrong arity|((if #t + -) 1 2 3)
wrong type|(1 2)
wrong type|(+ #t 0)
wrong type|(length 0)
wrong type|(car #f)
wrong type|(cdr 5000)
wrong type|(bytes-ref (vector 1) 0)
wrong type|(argv +)
undefined symbol|missing
out of bounds|(bytes-ref "" 0)
out of bounds|(vector-ref (vector 3) -1)
out of bounds|(bytes-set! "a" 0 256)
out of bounds|(emit-byte -1)
out of bounds|(vector -1)
arithmetic error|(/ 0 0)
arithmetic error|(% 1 0)
arithmetic error|4611686018427387904
arithmetic error|(+ 4611686018427387903 1)
arithmetic error|(/ -4611686018427387904 -1)
arithmetic error|(* 4000000000 4000000000)
file error|(read-file "")
file error|(read-file (make-bytes 4))
stack limit|(define f (lambda () (+ 1 (f)))) (f)
heap exhausted|(define v (vector 300)) (vector 300)
EOF
diagnostic 'need program' "$vm"
diagnostic 'file error' "$vm" "$d/absent"
"$oracle" b 4194305 32 >"$program"; diagnostic 'too large' "$vm" "$program"
cat >"$program" <<'EOF'
(define data (read-file (argv 1))) (define m (read data))
(define all (read-all-from-bytes data)) (gc)
(print (car m)) (print (car (cdr m)))
(print (eq? (car m) (car (car all)))) (print (null? (cdr all)))
EOF
for path in grammar/examples/*.blade; do
    read -r _ module <"$path"
    printf 'module\n%s\n#t\n#t\n' "$module" >"$d/want"
    pass 0 "$vm" "$program" "$path"; cmp "$d/want" "$d/out"
done
# 499 ten-line functions, 3 header lines and a 7-line main. Count each
# symbol once and add integer values, including all 499 distinct indices.
{
    printf '(module Scale\n  (export main)\n  (import)\n'
    i=0 op=+
    while [ "$i" -lt 499 ]; do
        printf '%s\n' "  (fn step$i (params (x$i u64) (y$i u64)) u64
    (uses)
    (bounds (stack 65536) (heap 0) (steps 8192))
    (body
      (let a$i ($op x$i y$i))
      (let b$i (^ a$i $i))
      (let c$i (+ b$i x$i))
      (let d$i (* c$i 9))
      (let e$i (^ d$i y$i))
      (return e$i)))"
        op=step$i; i=$((i+1))
    done
    cat <<'EOF'
  (fn main (params) u64
    (uses)
    (bounds (stack 65536) (heap 0) (steps 8192))
    (body
      (let x (step498 1 2))
      (let y (& x 255))
      (return y))))
EOF
} >"$d/scale"
expect_output 5000 wc -l <"$d/scale"
cat >"$program" <<'EOF'
(define walk (lambda (x)
  (if (pair? x) (+ (walk (car x)) (walk (cdr x)))
    (if (null? x) 0 (if (number? x) x 1)))))
(print (walk (read (read-file (argv 1)))))
EOF
pass 0 "$vm" "$program" "$d/scale"; printf '37012485\n' >"$d/want"; cmp "$d/want" "$d/out"
