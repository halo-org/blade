; Compile (- (* 6 7) (- (+ ...256 threes...) 768)) to a static ELF.
; Expand a shared tree to make code generation visible beyond startup.
(define twice (lambda (x) (cons (quote +) (cons x (cons x (quote ()))))))
(define tree (lambda (n) (if (= n 0) 3 (twice (tree (- n 1))))))
(define expr (cons (quote -)
  (cons (quote (* 6 7)) (cons (cons (quote -)
    (cons (tree 8) (quote (768)))) (quote ())))))
(define left (lambda (x) (car (cdr x))))
(define right (lambda (x) (car (cdr (cdr x)))))
(define size (lambda (x)
  (if (pair? x)
    (+ (if (= (car x) (quote *)) 6 5) (+ (size (left x)) (size (right x))))
    5)))
(define total (+ 128 (size expr)))
(define image (make-bytes total))
(define cursor (vector 1))
(define seek (lambda (pos) (vector-set! cursor 0 pos)))
(define byte (lambda (b) (begin
  (bytes-set! image (vector-ref cursor 0) b)
  (seek (+ 1 (vector-ref cursor 0))))))
(define le (lambda (n width) (if (= width 0) 0
  (begin (byte (% n 256)) (le (/ n 256) (- width 1))))))

; ELF64, little endian, ET_EXEC, EM_X86_64, one RX PT_LOAD.
(seek 0)
(byte 127) (byte 69) (byte 76) (byte 70) (byte 2) (byte 1) (byte 1)
(seek 16) (le 2 2) (le 62 2) (le 1 4) (le 4194424 8) (le 64 8)
(seek 52) (le 64 2) (le 56 2) (le 1 2)
(seek 64) (le 1 4) (le 5 4) (le 0 8) (le 4194304 8) (le 4194304 8)
(le total 8) (le total 8) (le 4096 8)

; Stack machine: push imm32, or pop rdi/rax, op eax,edi, push rax.
(define gen (lambda (x)
  (if (pair? x)
    (begin
      (gen (left x)) (gen (right x)) (byte 95) (byte 88)
      (if (= (car x) (quote *)) (begin (byte 15) (byte 175) (byte 199))
        (begin (byte (if (= (car x) (quote +)) 1 41)) (byte 248)))
      (byte 80))
    (begin (byte 104) (le x 4)))))
(gen expr)
(byte 95) (byte 184) (le 60 4) (byte 15) (byte 5)
(write-file (argv 1) image)
