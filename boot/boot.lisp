; lisp0 boot/boot.lisp module.blade ... -o program
; Unverified bootstrap only. The input is S1 Core, not arbitrary Lisp code.
(define second (lambda (x) (car (cdr x))))
(define rest2 (lambda (x) (cdr (cdr x))))
(define third (lambda (x) (car (cdr (cdr x)))))
(define rest3 (lambda (x) (cdr (cdr (cdr x)))))
(define fourth (lambda (x) (car (cdr (cdr (cdr x))))))
(define last (lambda (x) (if (null? (cdr x)) (car x) (last (cdr x)))))
(define count (lambda (x) (if (null? x) 0 (+ 1 (count (cdr x))))))
(define each (lambda (f xs) (if (null? xs) nil (begin (f (car xs)) (each f (cdr xs))))))
; Use assq with literal sets. Dynamic lists still use member.
(define member (lambda (k xs) (if (null? xs) #f (if (= k (car xs)) #t (member k (cdr xs))))))
(define fail (lambda (why x) (print x) (error why)))
(define required (lambda (k p) (if p (cdr p) (fail "unbound name" k))))
(define lookup (lambda (k xs)
  (set! xs (assq k xs)) (if xs (cdr xs) (fail "unbound name" k))))
(define bind (lambda (k v xs) (cons (cons k v) xs)))
(define pair (lambda (a b) (cons a (cons b nil))))
(define head (lambda (x) (if (pair? x) (car x) x)))
(define references '((ref) (mut-ref)))
(define qualify (lambda (mod name)
  (let ((a (symbol->bytes mod)) (b (symbol->bytes name)))
    (let ((out (make-bytes (+ 1 (+ (length a) (length b))))))
      (bytes-copy! out 0 a) (bytes-set! out (length a) 46)
      (bytes-copy! out (+ 1 (length a)) b) (read out)))))

; Long unsigned literals come from read-s1 as @<digits>.
(define digit (lambda (d) (- d (if (< d 58) 48 (if (< d 97) 55 87)))))
(define wide-words (lambda (s i base hi lo)
  (if (= i (length s)) (cons hi lo)
    (begin
      (set! lo (+ (* lo base) (digit (bytes-ref s i))))
      (set! hi (+ (* hi base) (/ lo 4294967296)))
      (if (>= hi 4294967296) (error "u64 literal overflow")
        (wide-words s (+ i 1) base hi (% lo 4294967296)))))))

; One flat RX ELF segment. Positions include the 120-byte ELF header.
(define image #f) (define pc 0) (define trap 0)
; Keep the live image small during collection. A primitive write uses at
; most eight bytes. Grow geometrically, with the same 4 MiB upper bound.
(define limit (- 1048576 8))
(define grow (lambda (n)
  (if (> (+ pc n) (length image))
    (if (= (length image) 4194304) (error "image too large")
      (let ((next (make-bytes (* 2 (length image)))))
        (bytes-copy! next 0 image) (set! image next)
        (set! limit (- (length next) 8)) (grow n))) nil)))
; Keep the fast store in tail position. A separate growth check would
; make Lisp0 load and discard a result even when the write fits.
(define slow-le (lambda (n width) (grow width) (set! pc (store-le! image pc n width))))
(define le (lambda (n width)
  (if (> pc limit) (slow-le n width) (set! pc (store-le! image pc n width)))))
(define byte (lambda (n) (if (> pc limit) (slow-le n 1) (set! pc (store-le! image pc n 1)))))
(define emit (lambda (xs) (each byte xs)))
(define dword (lambda (n) (if (> pc limit) (slow-le n 4) (set! pc (store-le! image pc n 4)))))
(define hole (lambda () (dword 0) (- pc 4)))
(define patch (lambda (pos n) (store-le! image pos n 4)))
; Open forward jumps form a stack, newest first. Each slot holds the
; position of the rel32 or, once its target is known, (target . position).
; Delay crossing jumps until the intervening branches are resolved so
; their final displacements can be shortened from the inside out.
(define pending nil) (define frozen 0) (define targets nil)
; A return can target a nearby epilogue in the same function. Zero
; returns can also share the preceding XOR. Both sites move with the
; suffix when a branch shrinks. A function cannot reach PC 0 by rel8.
(define ret-pc 0) (define zero-pc 0)
; External targets and inline data require stable positions. Commit the
; known targets now, before discarding the stack of movable jumps.
(define flush (lambda (xs)
  (if (pair? xs)
    (begin
      (if (pair? (car xs))
        (patch (cdr (car xs)) (- (car (car xs)) (+ 4 (cdr (car xs))))) nil)
      (flush (cdr xs))) nil)))
(define freeze (lambda ()
  (if (pair? targets) (begin (flush pending) (set! targets nil)) nil)
  (set! pending nil) (set! frozen pc)))
(define jump (lambda (op n)
  (le op (+ n 4)) (set! pending (cons (- pc 4) pending)) pending))
; The open jumps themselves precede the one shrinking. Their resolved
; targets and the call sites are both newest first, so only visit the
; entries inside the moved suffix. A settled target is never read again.
(define slide (lambda (xs p n)
  (if (if (pair? xs) (> (car (car xs)) p) #f)
    (begin (set-car! (car xs) (- (car (car xs)) n)) (slide (cdr xs) p n)) nil)))
(define shorten (lambda (p cc n delta)
  (store-le! image (- (+ p 2) n)
    (+ (if (= cc 0xe9) 0xeb (- cc 16)) (* 256 delta)) 2)
  (set! pc (bytes-copy! image (- (+ p 4) n) (bytes-slice image (+ p 4) pc)))
  (if (> zero-pc p) (set! zero-pc (- zero-pc n)) nil)
  (if (> ret-pc p) (set! ret-pc (- ret-pc n)) nil)
  (if (pair? targets) (slide targets p n) nil)
  (slide calls p n) (set! descriptor-end #f) (set! held #f) (set! bool-end #f)))
(define compact (lambda (p cc delta)
  (shorten p cc (if (= cc 0xe9) 3 4) delta))) ; jmp shrinks by 3, Jcc by 4
; Even a short crossing jump may precede a long suffix. Bound each
; temporary byte copy to 512 bytes independently of the target distance.
(define settle (lambda (p delta)
  (set! pending (cdr pending))
  (if (if (< delta 128) (<= (- pc (+ p 4)) 512) #f)
    (compact p (bytes-ref image (- p 1)) delta) (patch p delta))
  (if (pair? targets)
    (if (null? pending) (set! targets nil)
      (if (pair? (car pending))
        (settle (cdr (car pending)) (- (car (car pending)) (+ (cdr (car pending)) 4))) nil)) nil)))
(define fix (lambda (p site)
  (if (= site pending) (settle p (- pc (+ p 4)))
    (if (< p frozen) (begin (patch p (- pc (+ p 4))) (freeze))
      (begin (set-car! site (cons pc p)) (set! targets (cons (car site) targets)))))))
(define rel (lambda (p)
  (if (pair? (car p)) (begin (rel (cdr p)) (rel (car p))) (fix (car p) p))))
(define back (lambda (top)
  (if (< (- pc top) 127) (le (+ 0xeb (* 256 (- top (+ pc 2)))) 2)
    (le (+ 0xe9 (* 256 (- top (+ pc 5)))) 5)) (freeze)))
; Traps use the same deferred rel32 fixups as calls.
(define trap-target #f)
; A taken JAE keeps CF clear, so it can branch back to another JAE
; that targets the trap. Remember the rel32 fixup, not its position:
; slide updates it when a preceding branch shrinks. Do not cross
; an open jump that could still shrink between the two sites.
(define bounds-site #f)
(define nearby (lambda (site)
  ; From the end of the short jump to the opcode two bytes before the fixup.
  (if (if site (<= (- pc (car site)) 124) #f)
    (if (null? pending) #t (< (car pending) (car site))) #f)))
(define guard (lambda (cc)
  (if (if (= cc 0x83) (nearby bounds-site) #f)
    (le (+ 0x73 (* 256 (- (car bounds-site) (+ pc 4)))) 2)
    (begin (le (+ 15 (* cc 256)) 6)
      (set! calls (cons (cons (- pc 4) trap-target) calls))
      (if (= cc 0x83) (set! bounds-site (car calls)) nil)))))
; A shared branch target must also have the same stack depth. Give
; operands evaluated under a temporary push their own guard site and
; restore the caller's site for use after the matching pop.
(define unspill (lambda (site t) (set! bounds-site site) t))
(define spilled (lambda (x)
  (unspill bounds-site (begin (set! bounds-site #f) (expr x)))))
(define spilled-as (lambda (t x)
  (unspill bounds-site (begin (set! bounds-site #f) (typed t x)))))
(define literal (lambda (n)
  (if (= n 0) (le 0xc031 2)
    (if (if (< n 256) (> n 0) #f) (le (+ 0xb0c031 (* n 0x1000000)) 4) ; xor eax,eax; mov al,n
      (if (< n 4294967296) (le (+ 0xb8 (* n 256)) 5) (begin (le 0xb848 2) (le n 8))))) 'literal))
(define wide-value (lambda (s)
  (if (= (bytes-ref s 2) 120) (wide-words s 3 16 0 0) (wide-words s 1 10 0 0))))
(define wide (lambda (words)
  (le 0xb848 2) (dword (cdr words)) (dword (car words)) 'literal))
(define header (lambda ()
  (emit '(127 69 76 70 2 1 1 0)) (le 0 8)
  (emit '(2 0 62 0 1 0 0 0)) (le 0x400078 8) (le 64 8) (le 0 8) (dword 0)
  (emit '(64 0 56 0 1 0 0 0 0 0 0 0)) (dword 1) (dword 5) (le 0 8)
  (le 0x400000 8) (le 0x400000 8) (le 0 8) (le 0 8) (le 4096 8)))

; Module-private declarations shadow imports. Exported names may also be
; referred to as Module.name. Index all definitions before lowering any body.
(define modules (vector 1024)) (define active #f) (define public (vector 1024))
; Keep all colliding symbols. An untouched vector slot is zero, not nil.
(define chain (lambda (b) (if (pair? b) b nil)))
(define fetch (lambda (table key)
  (set! table (vector-ref table (symbol-slot key)))
  (if (pair? table) (assq key table) #f)))
(define insert (lambda (table key value)
  (vector-set! table (symbol-slot key)
    (bind key value (chain (vector-ref table (symbol-slot key)))))))
(define exported (vector 1024)) (define checked-imports #f)
(define owners nil) (define functions nil) (define entry #f)
(define addresses nil) (define calls nil)
(define exports (lambda (m) (cdr (car (cdr (cdr m))))))
; Turn each module's export list into an assq set. Also index export names
; across all modules so projections need not scan every import.
(define index-exports (lambda (xs)
  (if (null? xs) nil
    (begin (insert exported (car xs) #t)
      (set-car! xs (cons (car xs) nil)) (index-exports (cdr xs))))))
; Erase only the optional, empty marker in the module header. Boot does
; not establish purity. The native compiler checks the resolved closure.
(define module-header (lambda (m)
  (if (= (head (third m)) 'pure)
    (if (null? (cdr (third m))) (set-cdr! (cdr m) (rest3 m))
      (error "expected (pure)")) nil)))
(define no-effects (lambda (x) (error "effects require Direct")))
(define capability (lambda (c)
  (if (symbol? c) (if (assq c '((linux) (stdin) (stdout) (argv))) nil (no-effects c)) nil)))
(define check-uses (lambda (x)
  (if (= (head x) 'uses) (each capability (cdr x))
    (if (= (head x) 'meta) (error "unexpected meta") nil))))
(define implementation (lambda (xs)
  (if (null? xs) (error "missing implementation")
    (if (assq (head (car xs)) '((ct) (intrinsic) (stack-fuel) (uses) (bounds) (spec) (proof) (meta)))
      (begin (check-uses (car xs)) (implementation (cdr xs))) xs))))
; Discard ghost clauses as each module arrives. This keeps them out of
; the live set if the reader collects before processing a later file.
(define prepare-decl (lambda (d)
  (if (if (= (car d) 'struct) (= (head (third d)) 'open-record) #f)
    (set-cdr! (cdr d) (cdr (rest2 d))) nil)
  (if (= (car d) 'meta) (error "unexpected meta") nil)
  (if (= (car d) 'effect) (no-effects d) nil)
  (if (= (car d) 'pure) (error "misplaced (pure)") nil)
  (if (if (assq (car d) '((fn) (struct) (enum))) (= (head (third d)) 'generic) (= (car d) 'instance))
    (fail "generic declarations require Direct" (second d)) nil)
  (if (= (car d) 'fn)
    (begin (set! d (cdr (cdr (cdr d)))) (set-cdr! d (implementation (cdr d)))) nil)))
(define prepare-module (lambda (m)
  (module-header m)
  (if (= (head (third m)) 'export) nil (error "expected export"))
  (if (= (head (fourth m)) 'import) nil (error "expected import"))
  (if (= (car m) 'module) nil (error "expected module"))
  (each prepare-decl (rest2 (rest2 m)))))
(define register-item (lambda (m names d key item)
  (if (fetch names key) (fail "duplicate declaration" key) nil)
  (insert names key item)
  (if (assq (car d) '((struct) (enum))) (set! owners (bind d m owners)) nil)
  (if (assq key (exports m)) (insert public (qualify (car (cdr m)) key) item) nil)
  (if (= (car d) 'fn)
    (begin (set! functions (cons item functions))
      (if (= key 'main) (if entry (error "duplicate main") (set! entry item)) nil)) nil)))
(define register-module (lambda (m)
  (if (fetch modules (second m)) (fail "duplicate module" (second m)) nil)
  (index-exports (exports m))
  (let ((names (vector 1024)))
    (each (lambda (d)
      (if (assq (car d) '((fn) (const) (struct) (enum) (type)))
        (register-item m names d (car (cdr d)) (cons m d)) nil)) (rest2 (rest2 m)))
    (insert modules (second m) names))))
; Lisp0 lowers let to a call that boxes the enclosing frame. Pass temporary
; results to named helpers instead on hot lookup and lowering paths.
(define declarations (lambda (m) (required m (fetch modules m))))
(define try-import (lambda (key imports binding)
  (if (if binding (assq key (exports (second binding))) #f)
    binding (imported key (cdr imports)))))
(define imported (lambda (key imports)
  (if (null? imports) (begin (set! checked-imports active) #f)
    (try-import key imports (fetch (declarations (car imports)) key)))))
; Payload constructors follow declarations in lookup order. Only the
; enclosing enum must be exported for an imported variant to be visible.
(define unions nil)
(define constructor (lambda (key ts found)
  (if (null? ts) (if found found (fail "unknown declaration" key))
    (let ((t (car (car ts))))
      (let ((v (assq key (rest3 t))) (m (lookup t owners)))
        (if (if v (if (= m active) #t
              (if (member (second m) (cdr (fourth active))) (assq (second t) (exports m)) #f)) #f)
          (if found (fail "ambiguous variant" key) (set! found (cons t (cdr v)))) nil)
        (constructor key (cdr ts) found))))))
; Cache misses too: dotted field references also need exact lookup first.
(define resolutions (vector 1024))
; A complete miss visits every imported module. Only then is it safe
; to skip that walk without suppressing an unbound module diagnostic.
(define find-import (lambda (key p)
  (if p p
    (if (if (= active checked-imports) (fetch exported key) #t)
      (imported key (cdr (fourth active))) #f))))
(define find (lambda (key p)
  (if p p (find-import key (fetch public key)))))
(define cache-resolution (lambda (key binding)
  (vector-set! resolutions (symbol-slot key) (cons active (cons key binding))) binding))
(define resolve-slot (lambda (key cached)
  (if (if (pair? cached) (if (= active (car cached)) (= key (car (cdr cached))) #f) #f)
    (cdr (cdr cached))
    (cache-resolution key (find key (fetch (declarations (car (cdr active))) key))))))
(define find-name (lambda (key) (resolve-slot key (vector-ref resolutions (symbol-slot key)))))
(define restore-module (lambda (saved value) (set! active saved) value))
(define in-module (lambda (m f) (restore-module active (begin (set! active m) (f)))))
(define ref-call (lambda (item)
  (le 0xe8 5) (set! calls (cons (cons (- pc 4) item) calls))))

; Scalars travel in RAX. Aggregate expressions yield an address. Array and
; record storage is inline, slices are {address, count}.
(define widths '((u64 8) (u8 1) (bool 1) (u32 4) (i64 8) (i8 1)
                 (i32 4) (f32 4) (u16 2) (i16 2) (unit 8) (literal 8) (linux 8)))
(define slice? (lambda (t) (if (pair? t) (assq (car t) '((slice) (mut-slice))) #f)))
; A local pair? followed by a branch is one VM operation. Hot scalar
; paths can therefore skip this call altogether for non-pairs.
(define aggregate (lambda (t)
  (if (pair? t) (assq (car t) '((slice) (mut-slice) (array) (struct) (enum))) #f)))
(define signed (lambda (t) (assq t '((i8) (i16) (i32) (i64)))))
(define canonical-item (lambda (item)
  (if (= (car (cdr item)) 'type)
    (in-module (car item) (lambda () (canonical (third (cdr item))))) (cdr item))))
(define named-type (lambda (key binding)
  (if binding (canonical-item (cdr binding)) (fail "unknown declaration" key))))
(define canonical (lambda (t)
  (if (= t 'bytes) '(slice u8)
    (if (assq t widths) t
      (if (pair? t)
        (if (assq (car t) '((struct) (enum))) t
          (cons (car t) (cons (canonical (car (cdr t))) (cdr (cdr t)))))
        (named-type t (find-name t)))))))
(define member-type (lambda (t ft)
  (if (assq ft widths) ft (in-module (lookup t owners) (lambda () (canonical ft))))))
(define larger (lambda (a b) (if (> a b) a b)))
(define has-payload (lambda (vs)
  (if (null? vs) #f (if (null? (rest2 (car vs))) (has-payload (cdr vs)) #t))))
(define payload-align (lambda (ty)
  (let ((t (if (= (head ty) 'array) (second ty) ty)))
    (if (= (head ty) 'array)
      (if (if (> (third ty) 0) (<= (third ty) 65536) #f) nil (fail "array size" ty)) nil)
    (if (slice? t) 8
      (if (= (head t) 'struct)
        (let ((a (begin (arrange t) (third (third t)))))
          (if (assq a '((1) (2) (4) (8))) a (fail "bad struct alignment" t)))
        (if (assq t '((u8) (u16) (u32) (u64) (i8) (i16) (i32) (i64) (bool) (f32))) (width t)
          (fail "bad enum payload" t)))))))
(define visiting nil)
(define record-align (lambda (ty)
  (let ((t (if (= (head ty) 'array) (second ty) ty)))
    (if (assq (head t) references) 8
      (if (= (head t) 'enum)
        (begin (width t) (let ((p (assq t unions))) (if p (third p) (width (third t)))))
        (payload-align ty))))))
(define padded (lambda (x a) (* a (/ (+ x (- a 1)) a))))
(define arrange (lambda (t)
  (if (= (head (car (cdr (cdr t)))) 'layout) nil
    (let ((size 0) (align 1) (names nil) (fs (rest2 t)))
      (if (member t visiting) (fail "recursive struct" t) nil)
      (set! visiting (cons t visiting))
      (if (= (head (third t)) 'inv) (set! fs (cdr fs)) nil)
      (each (lambda (f)
        (if (null? (rest2 f)) nil (fail "unexpected field offset" f))
        (if (member (car f) names) (fail "duplicate field" f) nil)
        (set! names (cons (car f) names))
        (let ((ty (member-type t (second f))))
          (let ((a (record-align ty)) (w (width ty)))
            (set! align (larger a align))
            (set! size (padded size a))
            (set-cdr! (cdr f) (cons size nil))
            (set! size (+ size w))))) fs)
      (set! size (padded size align))
      (if (if (> size 0) (<= size 65536) #f) nil (fail "bad struct size" t))
      (set-cdr! (cdr t) (cons (cons 'layout (pair size align)) (rest2 t)))
      (set! visiting (cdr visiting))))))
; A layout entry is (enum-declaration size payload-offset). The tag starts
; at zero. Both the offset and the final size respect every member alignment.
(define layout-enum (lambda (t)
  (if (if (assq t unions) #f (has-payload (rest3 t)))
    (let ((a (width (third t))) (n 0) (codes nil) (names nil)
          (limit (car (lookup (third t) '((u8 255) (u16 65535) (u32 4294967295))))))
      (each (lambda (v)
        (if (> (second v) limit) (fail "enum tag out of range" v) nil)
        (if (if (member (car v) names) #t (member (second v) codes)) (fail "duplicate variant" v) nil)
        (set! codes (cons (second v) codes)) (set! names (cons (car v) names))
        (if (null? (rest2 v)) nil
          (let ((ty (member-type t (third v))))
            (set! a (larger a (payload-align ty))) (set! n (larger n (width ty)))))) (rest3 t))
      (if (> (+ a n) 1048576) (fail "oversized enum" t) nil)
      (set! unions (bind t (pair (* a (+ 1 (/ (+ n (- a 1)) a))) a) unions))) nil)))
(define width (lambda (t)
  (if (= t 'u64) 8 (if (symbol? t) (car (lookup t widths))
    (if (assq (car t) references) 8 (if (slice? t) 16
      (if (= (car t) 'array) (* (width (second t)) (third t))
        (if (= (car t) 'struct) (begin (arrange t) (second (car (cdr (cdr t)))))
          (if (= (car t) 'enum) (let ((p (begin (layout-enum t) (assq t unions))))
            (if p (second p) (width (third t)))) (fail "bad type" t))))))))))

; Opcode tables store little-endian bits and byte count.
(define packed (lambda (p) (le (car p) (car (cdr p)))))
; A load also records the place value of its final ModRM byte.
(define load-ops '((u8 0xb60f 3 65536) (bool 0xb60f 3 65536) (i8 0xbe0f48 4 0x1000000)
  (u16 0xb70f 3 65536) (i16 0xbf0f48 4 0x1000000) (u32 0x8b 2 256) (f32 0x8b 2 256)
  (i32 0x6348 3 65536)))
(define narrow (lambda (op)
  (if op (if (= (second op) 0x8b) (le 0xc089 2) ; mov eax,eax
    (le (+ (second op) (* 0xc0 (fourth op))) (third op))) nil))) ; ModRM register form
; Only skip a bool cast when the current RAX is already 0 or 1.
; Shortening a branch invalidates the marker. Even bool loads may be arbitrary bytes.
(define bool-end #f)
(define test (lambda (t) (if (assq t load-ops) (le 0xc085 2) (le 0xc08548 3)) t))
(define cast (lambda (t)
  (if (= t 'u64) nil
    (if (= t 'bool) (if (= pc bool-end) nil (begin (le 0xc08548 3) (flag 0x95)))
      (narrow (assq t load-ops)))) t))
(define scalar-load (lambda (p) (if p (packed (cdr p)) (le 0x008b48 3))))
(define load (lambda (t) (if (aggregate t) nil (scalar-load (assq t load-ops))) t))
; SSE2 is baseline on x86-64. Cover a small aggregate with two unaligned
; 16-byte moves, loading both ends before either store, even when they
; overlap. A slice descriptor needs only the first move.
(define short-block (lambda (n) (if (>= n 16) (<= n 32) #f)))
(define copy-bytes (lambda (n)
  (if (= n 16) (le 0x077f0ff3006f0ff3 8) ; movdqu xmm0,[rax]; movdqu [rdi],xmm0
    (if (short-block n)
      (begin (le 0x486f0ff3 4) (byte (- n 16)) ; movdqu xmm1,[rax+tail]
        (le 0x077f0ff3006f0ff3 8)
        (le 0x4f7f0ff3 4) (byte (- n 16))) ; movdqu [rdi+tail],xmm1
      (if (= n 12) ; qword and dword, both loaded before either store
        (begin (le 0x08508b088b48 6) (le 0x0857890f8948 6))
        (if (= n 4) (le 0x0f89088b 4) ; mov ecx,[rax]; mov [rdi],ecx
          (if (= n 8) (le 0x0f8948088b48 6)
            (begin (le 0xb9c68948 4) (dword n) (le 0xa4f3 2)))))))))
(define store (lambda (t)
  (byte 0x5f) ; pop destination
  (if (aggregate t) (copy-bytes (width t))
    (packed (lookup (width t) '((1 0x788 2) (2 0x78966 3) (4 0x789 2) (8 0x78948 3)))))))
(define env nil) (define frame-size 0) (define result-type 'unit)
(define reserve (lambda (n)
  (set! frame-size (+ frame-size (* 8 (/ (+ n 7) 8))))
  (if (> frame-size 2147483647) (error "frame too large") (- 0 frame-size))))
; Short displacement and immediate forms sign-extend their last byte.
(define small (lambda (n) (if (number? n) (if (< n 0) #f (< n 128)) #f)))
; Sign-extended arithmetic immediates must stay nonnegative at 32 bits.
(define immediate-int? (lambda (n) (if (number? n) (if (< n 0) #f (< n 2147483648)) #f)))
; The accumulator form omits ModRM and takes just two opcode bytes
; before imm32. Other instructions keep their three-byte opcode.
(define immediate (lambda (short full n)
  (if (if (< n -128) #f (< n 128))
    (le (+ short (* n 0x1000000)) 4)
    (if (< full 65536) (le (+ full (* n 65536)) 6) (le (+ full (* n 0x1000000)) 7)))))
; Frame and field loads dominate emission. Pack the displacement once;
; changing ModRM from mod=01 to mod=10 selects disp32 instead of disp8.
; Use two local < tests so Lisp0 can fuse each comparison and branch.
(define offset (lambda (op n)
  (set! op (+ op (* n 0x1000000)))
  (if (if (< n -128) #f (< n 128))
    (if (> pc limit) (slow-le op 4) (set! pc (store-le! image pc op 4)))
    (le (+ op 0x400000) 7))))
(define offset2 (lambda (op n)
  (set! op (+ op (* n 65536)))
  (if (if (< n -128) #f (< n 128))
    (if (> pc limit) (slow-le op 3) (set! pc (store-le! image pc op 3)))
    (le (+ op 0x4000) 6))))
(define frame (lambda (n) (offset 0x458d48 n)))
; Zero short blocks directly. For 12 bytes, clear a word and its
; four-byte tail. A 16-byte block needs only the first vector store.
(define clear-ops '((4 0x0889c931 4) (8 0x088948c931 5) (12 0x084889088948c931 8)))
(define clear-block (lambda (n scalar)
  (if scalar (packed (cdr scalar))
    (if (short-block n)
      (begin (le 0x007f0ff3c0ef0f66 8) ; pxor xmm0,xmm0; movdqu [rax],xmm0
        (if (= n 16) nil (begin (le 0x407f0ff3 4) (byte (- n 16)))))
      (begin (le 0xb9c031c78948 6) (dword n) (le 0xaaf3 2))))))
(define cleared (lambda (size)
  (let ((off (reserve size)))
    (frame off)
    (clear-block size (assq size clear-ops))
    off)))
; A fresh scalar binding leaves its value in RAX. Code motion and loop
; entry invalidate the marker. Direct argument pushes preserve RAX.
(define held #f) (define held-offset 0)
; A local is always a simple name. Cache only checked symbols, not slots.
(define simple-names (vector 1024))
(define simple-name (lambda (s i)
  (if (= i (length s)) nil
    (if (= (bytes-ref s i) 46) (fail "dotted local binding" s) (simple-name s (+ i 1))))))
(define local (lambda (name t off)
  (if (= name (vector-ref simple-names (symbol-slot name))) nil
    (begin (simple-name (symbol->bytes name) 0)
      (vector-set! simple-names (symbol-slot name) name)))
  (set! env (cons (cons name (cons t off)) env))))
; Displaced scalar loads use RBP for a frame slot or RAX for a field.
(define load-at (lambda (base off op)
  (if op
    (begin
      (set! op (cdr op)) ; bits, length, ModRM place
      (if (if (< off -128) #f (< off 128))
        (le (+ (car op) (* (+ (+ base 64) (* 256 off)) (car (cdr (cdr op))))) (+ 1 (car (cdr op))))
        (begin (le (+ (car op) (* (+ base 128) (car (cdr (cdr op))))) (car (cdr op))) (dword off))))
    (offset (if (= base 5) 0x458b48 0x408b48) off))))
; A simple index leaves both RCX and RDX intact. Capture the two
; descriptor words directly at their known frame or field offsets.
; 'index asks for that register pair if available; 'captured marks a
; result whose descriptor no longer needs to be fetched through RAX.
(define capture (lambda (t base size off)
  (offset base off) (offset size (+ off 8)) (cons 'captured (cdr t))))
; Parameters hold aggregate pointers. Locals store aggregates inline.
; For 'len, return the same marker if RAX already has the count instead
; of an address. A slice parameter still needs a pointer load first.
(define slot (lambda (value t off)
  (if (if (pair? t) (aggregate t) #f)
    (if (if (= value 'len) (= (head t) 'array) #f)
      (begin (literal (third t)) (set! t 'len))
      (if (if (< off 0) (if (assq value '((index) (len))) (slice? t) #f) #f)
        (if (= value 'index) (set! t (capture t 0x4d8b48 0x558b48 off))
          (begin (offset 0x458b48 (+ off 8)) (set! t 'len)))
        (offset (if (> off 0) 0x458b48 0x458d48) off)))
    (if value
      (if (if (= pc held) (= held-offset off) #f) nil
        (if (= t 'u64) (offset 0x458b48 off) (load-at 5 off (assq t load-ops))))
      (frame off))) t))
(define effective (lambda (t)
  (if (if (pair? t) (assq (car t) references) #f) (car (cdr t)) t)))
(define add-offset (lambda (n)
  (if (= n 0) nil (if (= n 1) (le 0xc0ff48 3) ; inc rax
    (if (= n -1) (le 0xc8ff48 3) (immediate 0xc08348 0x0548 n))))))
; inv belongs to the contract, not the record's runtime layout.
(define fields (lambda (t)
  (set! t (cdr (cdr (cdr t)))) (if (= (head (car t)) 'inv) (cdr t) t)))
(define explicit-record (lambda (t)
  (let ((size (width t)) (a (payload-align t)) (names nil) (ranges nil))
    (if (null? (rest3 (third t))) nil (fail "bad layout" t))
    (if (if (> size 0) (if (<= size 65536) (= (% size a) 0) #f) #f) nil (fail "bad size" t))
    (each (lambda (f)
      (if (member (car f) names) (fail "duplicate field" f) nil)
      (set! names (cons (car f) names))
      (if (null? (rest3 f)) nil (fail "bad offset" f))
      (let ((ty (member-type t (second f))) (lo (third f)))
        (let ((b (record-align ty)) (hi (+ lo (width ty))))
          ; Reuse the owner-resolved type at every field access and constructor.
          (set-car! (cdr f) ty)
          (if (if (<= b a) (= (% lo b) 0) #f) nil (fail "bad alignment" f))
          (if (if (>= lo 0) (<= hi size) #f) nil (fail "field outside layout" f))
          (each (lambda (p)
            (if (if (< (car p) hi) (< lo (cdr p)) #f) (fail "overlapping fields" f) nil)) ranges)
          (set! ranges (cons (cons lo hi) ranges))))) (fields t)))))
(define read-field (lambda (value ft off)
  (if (if value (if (pair? ft) (not (aggregate ft)) #t) #f)
    (if (= off 0) (load ft)
      (if (= ft 'u64) (offset 0x408b48 off) (load-at 0 off (assq ft load-ops))))
    (if (if (= value 'index) (if (> off 0) (slice? ft) #f) #f)
      (set! ft (capture ft 0x488b48 0x508b48 off))
      (if (if (= value 'len) (slice? ft) #f)
        (begin (offset 0x408b48 (+ off 8)) (set! ft 'len)) (add-offset off)))) ft))
; Both reads and constructors operate on the finalized (layout size align).
(define checked-field (lambda (t ft off x)
  (set! t (car (cdr (cdr t))))
  (if (> (+ off (width ft)) (car (cdr t))) (fail "field beyond layout" x) ft)))
(define field-slot (lambda (x value t f)
  (read-field value (checked-field t (car f) (car (cdr f)) x) (car (cdr f)))))
(define field-at (lambda (x value t name)
  (if (if (pair? t) (= (car t) 'struct) #f) (field-slot x value t (lookup name (fields t)))
    (fail "field of non-struct" x))))
; Inline record locals already have a known frame displacement. Fold the
; field offset into the slot, without materializing a base address first.
(define local-field (lambda (x value t off f)
  (slot value (checked-field t (car f) (car (cdr f)) x) (+ off (car (cdr f))))))
(define field-value (lambda (x value name entry)
  (if (if entry (not (assq (car (cdr x)) builtins)) #f)
    (begin (set! entry (cdr entry))
      (if (if (< (cdr entry) 0) (= (head (car entry)) 'struct) #f)
        (local-field x value (car entry) (cdr entry) (lookup name (fields (car entry))))
        (field-at x value (effective (slot #t (car entry) (cdr entry))) name)))
    (field-at x value (effective (expr (car (cdr x)))) name))))
(define field (lambda (x value)
  (field-value x value (car (cdr (cdr x))) (assq (car (cdr x)) env))))

(define ops (vector 1024))
(define install (lambda (keys f) (each (lambda (key) (insert ops key f)) keys)))
; A sequence is unpacked into RAX=base and RDX=element count.
(define unpack (lambda (t)
  (if (= (head t) 'array) (begin (byte 0xba) (dword (third t)))
    (if (slice? t) (le 0x008b4808508b48 7) (fail "not an array or slice" t)))
  (second t)))
; The final two stores and LEA have no internal branches. If a binding
; immediately consumes this fresh descriptor, save-at can redirect both
; stores without copying the descriptor or changing the frame layout.
(define descriptor-end #f) (define descriptor-start 0)
(define store-descriptor (lambda (off)
  (offset 0x458948 off) (offset 0x558948 (+ off 8))))
(define descriptor-at (lambda (elem off)
  (set! descriptor-start pc)
  (store-descriptor off) (frame off)
  (set! descriptor-end pc) (pair 'mut-slice elem)))
(define descriptor (lambda (elem) (descriptor-at elem (reserve 16))))
(define scale (lambda (short size)
  (if (= size 1) nil (immediate short (- short 0x200) size)))) ; IMUL r,r,imm8 or imm32
; Save length then base. Both must be captured before evaluating the index.
(define push-sequence (lambda (t)
  (if (slice? t) (le 0x30ff0870ff 5) ; push [rax+8]; push [rax]
    (if (if (= (head t) 'array) (small (third t)) #f)
      (le (+ 0x50006a (* (third t) 256)) 3) ; push imm8; push rax
      (begin (unpack t) (le 0x5052 2)))) (second t)))
; RAX=index, RCX=base. Fold legal scales into LEA.
(define emit-index (lambda (n op)
  (if op (le (second op) 4) (begin (scale 0xc06b48 n) (le 0xc80148 3)))))
(define indexed (lambda (n)
  (emit-index n (assq n '((2 0x41048d48) (4 0x81048d48) (8 0xc1048d48))))))
; Locals and small literals (including scalar tags) need only RAX.
; Comparisons can also use a numeric result directly as imm8.
; Spill the captured base and count before any general index expression.
(define index-int (lambda (n t) n))
(define index-operand (lambda (i)
  (if (symbol? i)
    (if (assq i env) i (if (assq i builtins) #f (emit-name i (find-name i) index-int)))
    (if (small i) i #f))))
(define index-from (lambda (t i operand)
  (if operand
    (begin
      ; Capture the slice directly in RCX and RDX. Simple indices only use RAX.
      (if (if (pair? t) (= (car t) 'captured) #f) nil
        (if (slice? t) (le 0x08508b48088b48 7) ; mov rcx,[rax]; mov rdx,[rax+8]
          (begin (unpack t) (le 0xc18948 3)))) ; mov rcx,rax
      (typed 'u64 operand))
    (begin (push-sequence t) (spilled-as 'u64 i) (le 0x5a59 2))) ; pop rcx; pop rdx
  (le 0xd03948 3) (guard 0x83) (car (cdr t)))) ; cmp index,count
; A scalar read can use [rcx+rax*width] after the bounds check. Keep
; address-taking, field selection and aggregate reads on the general path.
(define indexed-loads '((u8 0x0104b60f 4) (bool 0x0104b60f 4) (u16 0x4104b70f 4)
  (u32 0x81048b 3) (u64 0xc1048b48 4) (i64 0xc1048b48 4)))
(define read-indexed (lambda (t op)
  (if op (packed (cdr op)) (begin (indexed (width t)) (load t))) t))
(define select-indexed (lambda (x value t)
  (if (null? (cdr (cdr (cdr x))))
    (if value (read-indexed t (assq t indexed-loads)) (begin (indexed (width t)) t))
    (begin (indexed (width t)) (field-at x value t (fourth x))))))
(define index-base (lambda (x i)
  (index-from-place x i (index-operand i))))
(define index-from-place (lambda (x i operand)
  (index-from
    (effective (if (if operand (symbol? x) #f) (identifier x 'index) (expr x))) i operand)))
(define indexed-place (lambda (x value)
  (select-indexed x value (index-base (car (cdr x)) (car (cdr (cdr x)))))))
; Cache a dotted name as the common field form. Recheck the base in
; the current scope each time: it can also denote an enum.
(define splits (vector 1024))
(define split-member (lambda (s i)
  (if (= i 0) (fail "unknown declaration" s)
    (if (= (bytes-ref s i) 46)
      (pair (read (bytes-slice s 0 i)) (read (bytes-slice s (+ i 1) (length s))))
      (split-member s (- i 1))))))
(define classify-member (lambda (form item)
  (if (if item (= (car (cdr (cdr item))) 'enum) #f) (cons 'tag (cdr form)) form)))
(define resolve-member (lambda (x s cached)
  (if (if (pair? cached) (= (car cached) x) #f) nil
    (begin (set! cached (cons x (cons 'field (split-member s (- (length s) 1)))))
      (vector-set! splits (symbol-slot x) cached)))
  (set! cached (cdr cached))
  (if (assq (car (cdr cached)) env) cached
    (classify-member cached (find-name (car (cdr cached)))))))
(define member-form (lambda (x s) (resolve-member x s (vector-ref splits (symbol-slot x)))))
(define member-address (lambda (form)
  (if (= (car form) 'field) (field form #f) (fail "not assignable" form))))
(define local-address (lambda (x b)
  (if b (slot #f (second b) (rest2 b)) (member-address (member-form x (symbol->bytes x))))))
(define address (lambda (x)
  (if (symbol? x) (local-address x (assq x env))
    (if (= (car x) 'at) (indexed-place x #f) (fail "not assignable" x)))))
(define view-type (lambda (base elem)
  (let ((result (descriptor elem))) (if (= (head base) 'slice) (pair 'slice elem) result))))
(install '(window) (lambda (x)
  (let ((base (effective (expr (second x)))))
    (let ((elem (push-sequence base)))
      (spilled-as 'u64 (third x)) (byte 0x50) (spilled-as 'u64 (fourth x))
      ; mov rdx,rax; pop rcx; pop rax; pop rsi; sub rsi,rcx
      (le 0x485e5859c28948 7) (le 0xce29 2) (guard 0x82)
      ; CMP changes flags but not the stack. If count exceeds the
      ; remainder, JB keeps CF set and takes the preceding JB rel32.
      (le 0xf572d63948 5) ; cmp rsi,rdx; jb -11
      (scale 0xc96b48 (width elem)) (le 0xc80148 3) (view-type base elem)))))
(define byte-count (lambda (elem) (scale 0xd26b48 (width elem))))
; RDX holds an unsigned byte count. SHR discards partial elements just
; like DIV for power-of-two widths. A byte view needs neither operation.
(define element-count (lambda (n)
  (if (= n 1) nil
    (let ((shift (assq n '((2 1) (4 2) (8 3) (16 4) (32 5) (64 6)))))
      (le 0xd0894850 4) ; push rax; mov rax,rdx
      (if shift (le (+ 0xe8c148 (* (second shift) 0x1000000)) 4)
        (begin (le 0xb9d231 3) (dword n) (le 0xf1f748 3)))
      (le 0x58c28948 4))))) ; mov rdx,rax; pop rax
(install '(view-as) (lambda (x)
  (let ((elem (canonical (second x))) (base (expr (third x))))
    (byte-count (unpack base))
    (element-count (width elem)) (view-type base elem))))
(define pointer (lambda (t) (if (slice? t) (le 0x008b48 3) nil) 'u64))
(define convert-block (lambda (t from)
  (if (assq t unions) (fail "enum mismatch" t) nil)
  (if (if (slice? t) (= (head from) 'array) #f) (descriptor (unpack from))
    (if (if (aggregate from) (= (width t) (width from)) #f) nil (fail "aggregate mismatch" t))) t))
; Identity needs no conversion except for bool: a loaded byte may still
; need normalization even when its declared type is bool.
(define convert (lambda (t from)
  (if (= t from) (if (= t 'bool) (cast t) t)
    (if (if (pair? t) (aggregate t) #f)
      (convert-block t from) (begin (untag from) (cast t))))))
; Remember two strings per bucket so colliding literals can share code
; without an unbounded chain. Always compare the full byte sequence.
(define strings (vector 8192))
(define emit-string (lambda (s key addr previous) (freeze)
  (vector-set! strings key (cons (cons s addr) previous))
  (le (+ addr 16) 8) (le (length s) 8)
  (grow (length s)) (set! pc (bytes-copy! image pc s)) (byte 0) addr))
(define new-string (lambda (s key previous skip)
  (if (< skip 128) (le (+ 0xeb (* 256 skip)) 2) (le (+ 0xe9 (* 256 skip)) 5))
  (emit-string s key (+ pc 0x400000) previous)))
(define intern-string (lambda (s key hits)
  (if (pair? hits)
    (if (bytes-eq? s (car (car hits))) (cdr (car hits))
      (if (if (cdr hits) (bytes-eq? s (car (cdr hits))) #f) (cdr (cdr hits))
        (new-string s key (car hits) (+ 17 (length s)))))
    (new-string s key #f (+ 17 (length s))))))
(define string-key (lambda (s n)
  (if (= n 0) 0 (% (+ (* n 131) (+ (bytes-ref s 0) (* 7 (bytes-ref s (- n 1))))) 8192))))
(define string-slot (lambda (s key) (intern-string s key (vector-ref strings key))))
(define string-address (lambda (s) (string-slot s (string-key s (length s)))))
(define string-value (lambda (s) (literal (string-address s)) '(slice u8)))
(define write-value (lambda (t x) (byte 0x50) (spilled-as t x) (store t)))
(define fill-array (lambda (xs elem at left)
  (if (null? xs) nil
    (begin (if (= left 0) (error "array initializer too long") nil)
      (frame at) (write-value elem (car xs))
      (fill-array (cdr xs) elem (+ at (width elem)) (- left 1))))))
(define typed (lambda (t x)
  (if (if (if (pair? t) (= (car t) 'array) #f)
        (assq (head x) '((array) (values) (zeros) (zeros32))) #f)
    (let ((off (cleared (width t))))
      (if (assq (car x) '((array) (values))) (fill-array (cdr x) (second t) off (third t)) nil)
      (frame off) t)
    (if (symbol? x) (convert t (identifier x t))
      (if (if (number? x) (small-int t x) #f) (begin (literal x) t) (convert t (expr x)))))))
(define fits-literal (lambda (t x)
  (if (= t 'u64) #t
    (if (number? x)
      (let ((p (assq t '((u8 255) (i8 127) (u16 65535) (i16 32767)
                         (u32 4294967295) (i32 2147483647)))))
        (if p (<= x (second p)) (= t 'i64)))
      (if (if (= t 'i64) (symbol? x) #f)
        (let ((s (symbol->bytes x)))
          (if (= (bytes-ref s 0) 64) (< (car (wide-value s)) 2147483648) #f)) #f)))))
(define payload-type (lambda (t from x)
  (if (= t from) #t
    (if (= from 'literal) (fits-literal t x)
      (if (slice? t)
        (if (member (head from) (if (= (car t) 'slice) '(array slice mut-slice) '(array mut-slice)))
          (= (second t) (second from)) #f)
        (if (if (= (head t) 'array) (= (head from) 'array) #f)
          (if (= (second t) (second from)) (= (third t) (third from)) #f) #f))))))
(define make-variant (lambda (t v xs)
  (if (not (= (count (cdr v)) (count xs))) (fail "variant arity" v) nil)
  (let ((off (cleared (width t))))
    (frame off) (byte 0x50) (literal (car v)) (store (third t))
    (if (null? xs) nil
      (let ((ty (member-type t (second v))))
        (frame (+ off (second (lookup t unions)))) (byte 0x50)
        (let ((from (spilled (car xs))))
          (if (payload-type ty from (car xs)) (store (convert ty from)) (fail "variant type" ty)))))
    (frame off) t)))
(define tag-value (lambda (x)
  (if (null? (rest2 x)) (load (third (expr (second x))))
    (let ((t (canonical (second x))))
      (make-variant t (lookup (third x) (rest3 t)) (rest3 x))))))
(define flag (lambda (cc)
  (le (+ 0xc0b60fc0000f (* cc 256)) 6) (set! bool-end pc) 'bool))
(define variant (lambda (x)
  (if (not (= (count x) 3)) (fail "variant arity" x) nil)
  (let ((t (expr (second x))))
    (if (not (= (head t) 'enum)) (fail "not an enum" t) nil)
    (let ((v (lookup (third x) (rest3 t))))
      (le 0xc18948 3) (load (third t)) (byte 0x3d) (dword (car v))
      (if (= (car x) 'is) (flag 0x94)
        (begin (if (null? (cdr v)) (fail "unit variant" x) nil)
          (guard 0x85) (le 0x418d48 3) (byte (second (lookup t unions)))
          (load (member-type t (second v)))))))))

; Binary evaluation preserves the left operand across calls. Quotients and
; comparisons are signed for signed source types. Narrow results wrap.
; Register opcode and size, then the RAX,[RBP+disp8] form. IMUL has
; a two-byte opcode, so its frame form uses the wider load-at encoder.
(define math-ops '((+ 0xc80148 3 0x450348) (- 0xc82948 3 0x452b48) (* 0xc1af0f48 4)
  (& 0xc82148 3 0x452348) (| 0xc80948 3 0x450b48) (^ 0xc83148 3 0x453348)))
(define comparisons '((== 0x94 0x94) (!= 0x95 0x95) (< 0x92 0x9c) (<= 0x96 0x9e)
  (> 0x97 0x9f) (>= 0x93 0x9d)))
(define divide (lambda (op t)
  (le 0xc98548 3) (guard 0x84)
  (if (signed t)
    (begin ; INT64_MIN / -1 cannot be represented by idiv.
      (le 0xfff98348 4)
      (let ((ok (jump 0x850f 2))) (le 0xdaf748c28948 6) (guard 0x80) (rel ok))
      (le 0xf9f7489948 5))
    (le 0xf1f748d231 5))
  (if (= op '%) (le 0xd08948 3) nil)))
(define arithmetic (lambda (op t a)
  (if a (packed (cdr a))
    (if (assq op '((/) (%))) (divide op t)
      (begin
        (le 0xf98348 3) (byte (* 8 (width t))) (guard 0x83)
        (le 0xd348 2) (byte (if (= op '<<) 0xe0 (if (signed t) 0xf8 0xe8))))))
  (cast t)))
(define untag (lambda (t)
  (if (if (pair? t) (= (car t) 'enum) #f) (load (third t)) t)))
(define builtins '((true) (false) (unit)))
(define word? (lambda (t)
  (if (= t 'u64) #t
    (if (pair? t) (assq (car t) references)
      (assq t '((i64) (linux) (literal)))))))
; Small literals fit every integer type. Named constants keep their type:
; e.g. a literal on the left still needs the RHS width and signedness.
(define small-int (lambda (t x) (if (small x) (if (= t 'bool) #f (assq t widths)) #f)))
(define push-small (lambda (n t)
  (le (+ 0x6a (* n 256)) 2) (if (= held (- pc 2)) (set! held pc) nil) t))
(define push-int (lambda (n)
  (le (+ 0x68 (* n 256)) 5) (if (= held (- pc 5)) (set! held pc) nil)))
(define emit-int (lambda (n t emit) (if (small-int t n) (emit n t) #f)))
(define emit-enum (lambda (t name emit)
  (if (assq t unions) #f
    (begin (set! t (cdr (cdr t))) ; underlying type followed by variants
      (emit-int (car (lookup name (cdr t))) (car t) emit)))))
(define emit-tag (lambda (m emit)
  (if (= (car m) 'tag)
    (begin (set! m (cdr m)) (emit-enum (canonical (car m)) (car (cdr m)) emit)) #f)))
(define emit-constant (lambda (d emit)
  (if (= (car d) 'const) (emit-int (fourth d) (third d) emit) #f)))
(define emit-dotted (lambda (x s emit)
  (if (= (bytes-ref s 0) 64) #f (emit-tag (member-form x s) emit))))
(define emit-name (lambda (x p emit)
  (if p (emit-constant (rest2 p) emit) (emit-dotted x (symbol->bytes x) emit))))
; Consume word locals in place for comparisons or as RCX operands.
; Every other right operand goes through normal expression lowering.
(define named-operand (lambda (x b emit)
  (if (assq x builtins) (emit (if (= x 'true) 1 0) (if (= x 'unit) 'unit 'bool))
    (if b
      (begin (set! b (cdr b))
        (if (word? (car b))
          (begin (offset (if (= emit compare-int) 0x453b48 0x4d8b48) (cdr b)) (car b)) #f))
      (emit-name x (find-name x) emit)))))
(define simple-operand (lambda (x emit)
  (if (symbol? x) (named-operand x (assq x env) emit)
    (if (immediate-int? x) (emit x 'literal) #f))))
; Complex RHS evaluation can clobber every scratch register. Recover the
; saved left in RCX for symmetric arithmetic, or compare RCX against RAX.
(define literal-rhs (lambda (n t) (le (+ 0xb9 (* n 256)) 5) t)) ; mov ecx,imm32
(define rhs (lambda (a b t restore)
  (if t nil
    (begin (byte 0x50) (set! t (untag (spilled b)))
      (if restore (le 0x58c18948 4) (byte 0x59)))) ; mov rcx,rax; pop rax or just pop rcx
  (if (= a 'literal) t a)))
(define inputs (lambda (op a b)
  (rhs a b (simple-operand b literal-rhs) (not (assq op '((+) (*) (&) (|) (^)))))))
(define reverse-compare (lambda (t) (le 0xc13948 3) t)) ; cmp rcx,rax
(define compare-int (lambda (n t)
  (if (if (= n 0) (not (signed t)) #f) 'zero
    (begin (immediate 0xf88348 0x3d48 n) t)))) ; cmp rax,imm8 or imm32
(define compare-type (lambda (t b operand)
  (if (= operand 'zero) (test t)
    (if operand
      (if (= t 'literal) operand t) (reverse-compare (rhs t b operand #f))))))
(define cmp (lambda (op t b)
  (if (signed (if (= b 0) (test t) (compare-type t b (simple-operand b compare-int))))
    (third op) (car (cdr op)))))
(define fold-list (lambda (k acc args fuel)
  (if (null? args) acc
    (if (= fuel 0) (error "fold too deep")
      (fold-list k (cons k (pair acc (car args))) (cdr args) (- fuel 1))))))
(define fold-form (lambda (x)
  (if (null? (cdr (cdr (cdr x)))) x (fold-list (car x) (car (cdr x)) (cdr (cdr x)) 256))))
; AND shares false exits, OR true exits. Pair shared fixups for rel;
; patch other short-circuit exits just past the RHS.
(define merge-exits (lambda (a b shared) (if shared (cons a b) (begin (rel a) b))))
(define short-circuit (lambda (x yes skip)
  (merge-exits (branch-on (car (cdr x)) skip) (branch-on (car (cdr (cdr x))) yes) (= yes skip))))
; Convert SETcc to Jcc and invert the low condition bit for a false exit.
(define jcc (lambda (yes cc)
  (jump (+ 15 (* 256 (- cc (if yes 16 (if (= (% cc 2) 0) 15 17))))) 2)))
; Compare frame scalars in place. The sign-extended imm8 has the
; same value for either signedness, so the left type still selects CC.
(define frame-condition (lambda (op t off b)
  (if (word? t) (offset 0x7d8348 off)
    (if (assq t '((u8) (i8) (bool))) (offset2 0x7d80 off) (offset2 0x7d83 off)))
  (byte b) (if (signed t) (third op) (car (cdr op)))))
(define compare-local (lambda (op t off b n)
  (if (number? n)
    (if (if (= pc held) (= held-offset off) #f) (cmp op t n) (frame-condition op t off n))
    (cmp op (slot #t t off) b))))
(define local-condition (lambda (op a b entry)
  (if (if entry (not (assq a builtins)) #f)
    (begin (set! entry (cdr entry))
      (if (if (word? (car entry)) #t (assq (car entry) '((u8) (bool) (u32) (i8) (i32))))
        (compare-local op (car entry) (cdr entry) b (index-operand b))
        (cmp op (untag (slot #t (car entry) (cdr entry))) b)))
    (cmp op (untag (expr a)) b))))
(define condition (lambda (x op)
  (if op
    (if (null? (cdr (cdr (cdr x))))
      (begin (set! x (cdr x))
        (if (symbol? (car x))
          (local-condition op (car x) (car (cdr x)) (assq (car x) env))
          (cmp op (untag (expr (car x))) (car (cdr x)))))
      (fail "bad comparison arity" x))
    (begin (test (expr x)) 0x95))))
(define branch-op (lambda (x yes op)
  (if (= op 'not) (if (null? (rest2 x)) (branch-on (second x) (not yes)) (fail "bad not arity" x))
    (if (assq op '((and) (or))) (short-circuit (fold-form x) yes (= op 'or))
      (jcc yes (condition x (assq op comparisons)))))))
; A bool occupies one byte even when its frame slot is a full word.
; Compare that byte with zero, not one. Loads may see any nonzero value.
(define test-name (lambda (x binding)
  (if (if binding (if (= (car (cdr binding)) 'bool) (not (assq x builtins)) #f) #f)
    (if (if (= pc held) (= held-offset (cdr (cdr binding))) #f) (le 0xc085 2)
      (begin (offset2 0x7d80 (cdr (cdr binding))) (byte 0)))
    (test (expr x)))))
(define branch-on (lambda (x yes)
  (if (pair? x) (branch-op x yes (car x))
    (begin (if (symbol? x) (test-name x (assq x env)) (test (expr x)))
      (jump (if yes 0x850f 0x840f) 2)))))
; In value position materialize only the selected result. The short
; circuit skips the RHS entirely, including any side effects.
(define logical (lambda (x skip end)
  (expr (third x)) (cast 'bool)
  (le (if skip 0x04eb 0x02eb) 2) ; skip xor eax,eax and optional mov al,1
  (rel end) (literal (if skip 1 0)) (set! bool-end pc) 'bool))
(define logic (lambda (x skip) (logical x skip (branch-on (car (cdr x)) skip))))
(install '(and or) (lambda (x) (logic (fold-form x) (= (car x) 'or))))

; Stack ABI: source-order pushes; aggregate results use a final hidden
; caller-owned destination. Callees may recurse or reference later modules.
; Resolve all signatures in their declaring modules before lowering calls.
(define param-type (lambda (p) (set-car! (cdr p) (canonical (car (cdr p))))))
(define signature (lambda (item)
  (set! active (car item))
  (set! item (cdr (cdr (cdr item)))) ; parameters, result type and body
  (set-car! (cdr item) (canonical (car (cdr item))))
  (if (= (head (car item)) 'params) (error "write ((name T) ...) or ()") nil)
  (each param-type (car item))))
; Every scalar slot is a word. For identical narrow types, the callee
; reads and extends just the declared bytes. Bool still needs conversion
; to 0 or 1. Only parameters hold aggregate pointers; locals are inline.
(define arg-slot (lambda (t from off)
  (if (if (= t from)
        (if (pair? t) (if (> off 0) #t (assq (car t) references)) (not (= t 'bool)))
        (if (word? t) (word? from)
          (if (> off 0) (if (slice? t) (slice? from) #f) #f)))
    (if (= held pc)
      (begin (if (= off held-offset) (byte 0x50) (offset2 0x75ff off)) (set! held pc))
      (offset2 0x75ff off))
    (begin (convert t (slot #t from off)) (byte 0x50))) #t))
(define name-arg (lambda (t x b)
  (if (assq x builtins) (if (assq t widths) (push-small (if (= x 'true) 1 0) t) #f)
    (if b (arg-slot t (car (cdr b)) (cdr (cdr b)))
      (if (if (word? t) #t (assq t '((u8) (u16) (u32) (i8) (i16) (i32))))
        (emit-name x (find-name x) push-small) #f)))))
(define push-arg (lambda (t x)
  (if (if (symbol? x) (name-arg t x (assq x env))
        (if (number? x)
          (if (small-int t x) (push-small x t)
            (if (if (immediate-int? x) (fits-literal t x) #f) (begin (push-int x) #t) #f))
          (if (if (bytes? x) (slice? t) #f) (begin (push-int (string-address x)) #t) #f)))
    nil (begin (spilled-as t x) (byte 0x50)))))
(define push-args (lambda (params xs n)
  (if (null? params) (if (null? xs) n (error "too many arguments"))
    (begin (if (null? xs) (error "missing argument") nil)
      (push-arg (car (cdr (car params))) (car xs))
      (push-args (cdr params) (cdr xs) (+ 8 n))))))
(define init-field (lambda (t f x base)
  (frame (+ base (third f))) (write-value (checked-field t (car (cdr f)) (third f) f) x)))
(define init-fields (lambda (t fields xs base)
  (if (null? fields) (if (null? xs) nil (error "too many fields"))
    (begin
      (if (null? xs) (error "missing field") nil)
      (init-field t (car fields) (car xs) base)
      (init-fields t (cdr fields) (cdr xs) base)))))
(define construct-at (lambda (t xs off) (init-fields t (fields t) xs off) (frame off) t))
(define construct (lambda (t xs) (construct-at t xs (cleared (width t)))))
(define invoke (lambda (item t n)
  (if (if (pair? t) (aggregate t) #f)
    (begin (frame (reserve (width t))) (byte 0x50) (set! n (+ n 8))) nil)
  (ref-call item)
  ; RET imm16 discards the arguments unless their total exceeds 16 bits.
  (if (> n 65535) (immediate 0xc48348 0xc48148 n) nil)
  (if (= t 'bool) (set! bool-end pc) nil) t))
(define application (lambda (x item d)
  (if (= (car d) 'fn)
    (begin (set! d (cdr (cdr d)))
      (invoke item (car (cdr d)) (push-args (car d) (cdr x) 0)))
    (if (= (car d) 'struct) (construct d (cdr x))
      (if (= (car d) 'enum) (tag-value (cons 'tag (cons d x)))
        (fail "expected function" (second d)))))))
(define constant (lambda (item)
  (let ((d (cdr item)) (saved env))
    (if (not (= (car d) 'const)) (fail "expected constant" (second d)) nil)
    (set! env nil)
    (let ((t (in-module (car item) (lambda () (typed (canonical (third d)) (fourth d))))))
      (set! env saved) t))))
(define tag-literal (lambda (n t) (literal n) t))
(define member-value (lambda (m t)
  (if (= (car m) 'field) (field m (if t t #t))
    (let ((v (if (if t (not (aggregate t)) #f) (emit-tag m tag-literal) #f)))
      (if v v (tag-value m))))))
(define global-value (lambda (x t s item)
  (if item (constant (cdr item)) (member-value (member-form x s) t))))
(define named-value (lambda (x t s)
  (if (= (bytes-ref s 0) 64) (wide (wide-value s)) (global-value x t s (find-name x)))))
; For a local, consume the type/offset pair directly in the VM.
(define name-value (lambda (x b t)
  (if b (begin (set! b (cdr b)) (slot (if t t #t) (car b) (cdr b)))
    (named-value x t (symbol->bytes x)))))
(define identifier (lambda (x t)
  (if (assq x builtins)
    (begin (literal (if (= x 'true) 1 0)) (set! bool-end pc) (if (= x 'unit) 'unit 'bool))
    (name-value x (assq x env) t))))

; Raw syscall convention: pop operands into rdi,rsi,rdx,r10,r8,r9.
; The two-argument I/O forms take their byte count from a slice or array.
(define syscalls '((read 0 3) (write 1 3) (openat 257 4) (close 3 1)
  (mmap 9 6) (munmap 11 2) (exit_group 231 1) (exit-group 231 1)))
(define sys (lambda (nr) (byte 0xb8) (dword nr) (le 0x050f 2)))
(define sys-args (lambda (xs regs)
  (if (null? xs) nil
    (begin (pointer (spilled (car xs))) (byte 0x50)
      (sys-args (cdr xs) (cdr regs)) (emit (car regs))))))
(define mapping (lambda (size)
  (expr size)
  (emit '(0x48 0x89 0xc6 0x31 0xff 0xba 3 0 0 0 0x41 0xba 34 0 0 0
          0x49 0xc7 0xc0 255 255 255 255 0x45 0x31 0xc9))
  (sys 9)
  (emit '(0x48 0x89 0xf2 0x48 0x85 0xc0 0x79 4 0x31 0xc0 0x31 0xd2))
  (descriptor 'u8)))
(define syscall (lambda (op args n nr arity)
  (if (= n arity)
    (begin (sys-args args '((0x5f) (0x5e) (0x5a) (0x41 0x5a) (0x41 0x58) (0x41 0x59))) (sys nr) 'i64)
    (if (if (= n 2) (assq op '((read) (write))) #f)
      (begin (expr (car args)) (byte 0x50) (byte-count (unpack (spilled (second args))))
        (le 0x5fc68948 4) (sys nr) 'i64)
      (if (if (= op 'mmap) (assq n '((1) (2))) #f) (mapping (last args))
        (if (if (= n 1) (= op 'munmap) #f)
          (begin (byte-count (unpack (expr (car args)))) (le 0xd68948c78948 6) (sys nr) 'i64)
          (fail "wrong syscall arity" op)))))))
(each (lambda (p) (install (cons (car p) nil) (lambda (x)
  (syscall (car x) (cdr x) (count (cdr x)) (second p) (third p))))) syscalls)
(install '(argv) (lambda (x)
  (expr (second x))
  (le 0x073b49 3) (guard 0x83) ; argc at [r15]
  (emit '(0x49 0x8b 0x44 0xc7 8 0x48 0xc7 0xc2 255 255 255 255
          0x48 255 0xc2 0x80 0x3c 0x10 0 0x75 0xf7))
  (descriptor 'u8)))

; Reuse field offsets and array scales for arithmetic immediates.
(define immediate-ops '((+) (-) (*) (& 0xe08348 0x2548) (| 0xc88348 0x0d48) (^ 0xf08348 0x3548)))
; Only a whole word can be read from the frame without extension.
; The left operand has already run, so the read observes its effects.
(define frame-math (lambda (op t b entry binding)
  (if (if binding (if (assq b builtins) #f (word? (car (cdr binding)))) #f)
    (begin
      (set! binding (cdr binding))
      (if (= op '*) (load-at 5 (cdr binding) '(* 0xaf0f48 4 0x1000000))
        (offset (fourth entry) (cdr binding)))
      (cast (if (= t 'literal) (car binding) t)))
    (arithmetic op (inputs op t b) entry))))
(define math (lambda (op t b entry)
  (if entry
    (begin
      (if (null? (cdr entry))
        (if (= op '*) (scale 0xc06b48 b) (add-offset (if (= op '+) b (- 0 b))))
        (immediate (second entry) (third entry) b))
      (cast t))
    ; Use SHL/SAR/SHR imm8 only when the literal is within the operand width.
    (if (if (small b) (if (assq op '((<<) (>>))) (< b (* 8 (width t))) #f) #f)
      (begin
        (le (+ (if (= op '<<) 0xe0c148 (if (signed t) 0xf8c148 0xe8c148)) (* b 0x1000000)) 4)
        (cast t))
      (begin (set! entry (assq op math-ops))
        (if (if entry (symbol? b) #f) (frame-math op t b entry (assq b env))
          (arithmetic op (inputs op t b) entry)))))))
(define binary (lambda (op t b)
  (math op t b (if (immediate-int? b) (assq op immediate-ops) #f))))
(install '(+ - * / % & | ^ << >>) (lambda (x)
  (if (null? (cdr (cdr (cdr x)))) nil
    (if (assq (car x) '((+) (*) (&) (|) (^))) (set! x (fold-form x)) (fail "invalid binary arity" x)))
  (binary (car x) (untag (expr (car (cdr x)))) (car (cdr (cdr x))))))
(install '(== != < <= > >=) (lambda (x) (flag (condition x (assq (car x) comparisons)))))
(install '(not) (lambda (x)
  (if (null? (rest2 x)) nil (fail "bad not arity" x))
  (test (expr (second x))) (flag 0x94)))
(install '(ref mut-ref) (lambda (x) (pair 'ref (address (second x)))))
(install '(at) (lambda (x) (indexed-place x #t)))
(define emit-length (lambda (t)
  (if (slice? t) (le 0x08408b48 4)
    (if (= (head t) 'array) (literal (third t)) (fail "not an array or slice" t))) 'u64))
(define length-value (lambda (x)
  (set! x (if (symbol? x) (identifier x 'len) (expr x)))
  (if (= x 'len) 'u64 (emit-length x))))
(install '(len) (lambda (x) (length-value (car (cdr x)))))
(install '(data ptr) (lambda (x) (pointer (expr (second x)))))
(install '(view) (lambda (x) (descriptor (unpack (expr (second x))))))
(install '(buffer slice mut-slice) (lambda (x)
  (expr (third x)) (byte 0x50) (spilled (fourth x)) (le 0x58c28948 4)
  (descriptor (canonical (second x)))))
(install '(tag) tag-value)
(install '(is payload) variant)
(install '(call var put field meta params body) (lambda (x) (fail "retired form" (car x))))
(install '(argc) (lambda (x) (le 0x078b49 3) 'u64))
(install '(sizeof) (lambda (x) (literal (width (canonical (second x))))))
(install '(cast) (lambda (x) (untag (expr (third x))) (cast (canonical (second x)))))
(install '(u8 u16 u32 u64 i8 i16 i32 i64 bool) (lambda (x) (untag (expr (second x))) (cast (car x))))
(install '(not32) (lambda (x) (expr (second x)) (le 0xd0f7 2) 'u32))
(install '(ror32 rol32) (lambda (x)
  (expr (second x)) (byte 0x50) (spilled (third x)) (le 0xd358c189 4)
  (byte (if (= (car x) 'ror32) 0xc8 0xc0)) 'u32))
; Avoid let closures and boxes on the hot expression dispatch path.
(define named-call (lambda (x p)
  (if p (application x (cdr p) (cdr (cdr p)))
    (let ((v (constructor (car x) unions #f))) (make-variant (car v) (cdr v) (cdr x))))))
(define dispatch (lambda (x p)
  (set! p (if (pair? p) (assq (car x) p) #f))
  (if p ((cdr p) x) (named-call x (find-name (car x))))))
(define expr (lambda (x)
  (if (pair? x) (dispatch x (vector-ref ops (symbol-slot (car x))))
    (if (symbol? x) (identifier x #f)
      (if (number? x) (literal x) (string-value x))))))

; Ghosts cannot affect frames, labels, lookup or the constant pool.
; All initializers leave their result in RAX. Each local owns at least a
; word, so scalar bindings can store it directly without a stack spill.
(define save-at (lambda (t off)
  (if (if (pair? t) (aggregate t) #f)
    (if (if (= pc descriptor-end) (slice? t) #f)
      (begin (set! pc descriptor-start) (set! descriptor-end #f) (store-descriptor off))
      (begin (offset 0x7d8d48 off) (copy-bytes (width t))))
    (offset 0x458948 off)) off))
(define save (lambda (t) (save-at t (reserve (width t)))))
(define bind-value (lambda (key t)
  (set! held-offset (save t)) (local key t held-offset)
  ; An aggregate leaves its address, not its first field, in RAX.
  (set! held (if (if (pair? t) (aggregate t) #f) #f pc))))
(define statements nil)
(define stmt (lambda (k f) (set! statements (bind k f statements))))
(define typed-local (lambda (key t init)
  (if (null? init) (local key t (cleared (width t))) (bind-value key (typed t (car init))))))
(define let-value (lambda (key v)
  (if (= (head v) 'type)
    (typed-local (if (= (head key) 'mut) (car (cdr key)) key)
      (canonical (car (cdr v))) (cdr (cdr v)))
    (if (= key '_) (expr v)
      (bind-value (if (= (head key) 'mut) (car (cdr key)) key) (expr v))))))
(install '(handle) no-effects) (stmt 'escape no-effects)
(define increment? (lambda (k x)
  (if (pair? x) (if (= (car x) '+) (if (= (second x) k) (= (third x) 1) #f) #f) #f)))
(define assign (lambda (k x b)
  (if b (set! b (cdr b)) nil)
  (if (if b (if (increment? k x) (if (assq k builtins) #f (word? (car b))) #f) #f)
    (offset 0x45ff48 (cdr b))
    (if (if b (not (aggregate (car b))) #f)
      (begin (typed (car b) x) (offset 0x458948 (cdr b)))
      (write-value (address k) x)))))
; LEAVE; RET or LEAVE; RET imm16. Count the hidden result pointer too.
(define epilogue #f)
(define cleanup (lambda (n)
  (set! epilogue (if (if (> n 0) (<= n 65535) #f)
    (pair (+ 0xc2c9 (* n 65536)) 4) '(0xc3c9 2)))))
; A pending site between the two instructions could change the
; displacement. Otherwise any shortening moves both or neither.
(define finish-return (lambda ()
  (if (if (< (- pc ret-pc) 127) (if (null? pending) #t (< (car pending) ret-pc)) #f)
    (le (+ 0xeb (* 256 (- ret-pc (+ pc 2)))) 2)
    (begin (set! ret-pc pc) (packed epilogue)))))
(define return-zero (lambda ()
  (if (if (< (- pc zero-pc) 127) (if (null? pending) #t (< (car pending) zero-pc)) #f)
    (le (+ 0xeb (* 256 (- zero-pc (+ pc 2)))) 2)
    (begin (set! zero-pc pc) (le 0xc031 2) (finish-return)))))
(define zero-result (lambda (x)
  (if (= x 'unit) (= result-type 'unit)
    (if (= x 'false) (= result-type 'bool) (if (= x 0) (= result-type 'u64) #f)))))
(define return-value (lambda (x)
  (if (zero-result x)
    (return-zero)
    (begin (typed result-type x)
      (if (if (pair? result-type) (aggregate result-type) #f)
        (begin (le 0x1075ff 3) (store result-type) (le 0x10458b48 4)) nil)
      (finish-return)))))
(define else-body (lambda (x no end) (rel no) (block (fourth x)) (rel end)))
; A lone zero return can branch directly to a preceding zero epilogue.
; Save the open jumps before emitting the test. None may intervene
; between the epilogue and the branch, or shortening could move just
; the branch. A single exit can save four more bytes by inverting Jcc.
(define erased-statements '((spec) (proof) (invariant) (decreases) (assert) (by)))
(define zero-arm (lambda (xs seen)
  (if (null? xs) seen
    (if (pair? (car xs))
      (if (= (car (car xs)) 'return)
        (if (if seen #f (zero-result (car (cdr (car xs))))) (zero-arm (cdr xs) #t) #f)
        (if (assq (car (car xs)) erased-statements) (zero-arm (cdr xs) seen) #f)) #f))))
; For a compound test, keep all short-circuit destinations. Resolve
; its exits before fixing the final distance to the old epilogue.
(define jump-zero (lambda (no)
  (le 0xeb 2) (rel no) (store-le! image (- pc 1) (- zero-pc pc) 1)))
; Invert the low condition bit while changing 0F 8x to 7x. The end
; of this two-byte instruction is four bytes before the current PC.
(define reuse-zero (lambda (cc)
  (set! pending (cdr pending)) (set! pc (- pc 4))
  (store-le! image (- pc 2)
    (+ (- cc (if (= (% cc 2) 0) 15 17)) (* 256 (- zero-pc pc))) 2)))
(define when-body (lambda (xs outer no direct)
  (if (if (<= (- pc zero-pc) (if direct 132 126))
        (if (if (null? outer) #t (< (car outer) zero-pc)) (zero-arm xs #f) #f) #f)
    (if direct (reuse-zero (bytes-ref image (- pc 5))) (jump-zero no))
    (begin (sequence xs) (rel no)))))
(define branch-body (lambda (x outer no)
  (if (= (car x) 'when)
    (when-body (cdr (cdr x)) outer no (if (= no pending) (null? targets) #f))
    (begin (block (third x)) (else-body x no (jump 0xe9 1))))))
(define branch (lambda (x) (branch-body x pending (branch-on (car (cdr x)) #f))))
(stmt 'if branch)
; Reserve the backedge first. Resolving the exit can shorten the loop
; but cannot move its head or make a short backedge too long. Every
; remaining open jump precedes the head, so it moves both ends together.
(define close-loop (lambda (top end n)
  (le (if (= n 1) 0xeb 0xe9) (+ n 1))
  (rel end) (store-le! image (- pc n) (- top pc) n)))
(define loop-end (lambda (top end)
  (close-loop top end (if (< (- pc top) 127) 1 4))))
; Capture loop positions as arguments without boxing the enclosing frame.
(define while-body (lambda (x top end)
  (sequence (cdr (cdr x))) (loop-end top end)))
(stmt 'while (lambda (x)
  (set! held #f) (while-body x pc (branch-on (car (cdr x)) #f))))
(define save-bound (lambda (x) (typed 'u64 x) (save 'u64)))
; Keep the original slot reservation even when the limit fits in the
; compare. Negative displacements denote bounds evaluated once at entry.
(define loop-bound (lambda (x)
  (if (immediate-int? x) (begin (reserve 8) x) (save-bound x))))
(define for-body (lambda (xs idx top end)
  (sequence xs) (offset 0x45ff48 idx) (loop-end top end)))
(define for-test (lambda (x idx limit top)
  (local (car x) 'u64 idx)
  (if (>= limit 0)
    (if (small limit) (begin (offset 0x7d8348 idx) (byte limit))
      (begin (offset 0x458b48 idx) (compare-int limit 'u64)))
    (begin (offset 0x458b48 idx) (offset 0x453b48 limit)))
  (for-body (cdr (cdr (cdr x))) idx top (jump 0x830f 2))))
(stmt 'for (lambda (x)
  (set! x (cdr x))
  (restore-env env (for-test x (save-bound (car (cdr x))) (loop-bound (third x)) pc))))
; cond requires a bool even though when accepts integer conditions.
; Boolean operators and comparisons can branch without a SETcc round trip.
(define choice-test (lambda (x)
  (if (if (pair? x) (if (assq (car x) comparisons) #t (assq (car x) '((and) (or) (not)))) #f)
    (branch-on x #f)
    (if (= (expr x) 'bool) (begin (le 0xc085 2) (jump 0x840f 2)) (error "expected bool")))))
(define choices (lambda (arms)
  (let ((arm (car arms)))
    (if (null? (cdr arms)) (block arm)
      (begin
        (if (if (= (car arm) 'on) (= (count arm) 3) #f) nil (error "expected on"))
        (let ((no (choice-test (second arm))))
          (block (third arm))
          (let ((end (jump 0xe9 1))) (rel no) (choices (cdr arms)) (rel end))))))))
(stmt 'cond (lambda (x)
  (if (null? (rest2 x)) (error "missing fallback") (choices (cdr x)))))
; Snapshot into $match (unnameable in S1). Keep explicit is/payload guards
; and trap invalid tags even for exhaustive matches.
(define cases (lambda (vs arms seen)
  (if (null? arms)
    (if (= (count seen) (count vs)) (back trap) (error "non-exhaustive match"))
    (let ((arm (car arms)) (saved env))
      (if (= (car arm) 'case) nil (error "expected case"))
      (let ((p (second arm)) (key (head (second arm))))
        (let ((v (lookup key vs)) (args (pair '$match key)))
          (if (member key seen) (error "duplicate case") nil)
          (if (if (null? (cdr v)) (not (pair? p)) (if (pair? p) (= (count p) 2) #f))
            nil (error "wrong case arity"))
          (let ((no (branch-on (cons 'is args) #f)))
            (if (null? (cdr v)) nil
              (bind-value (second p) (variant (cons 'payload args))))
            (sequence (rest2 arm)) (set! env saved)
            (let ((end (jump 0xe9 1))) (rel no)
              (cases vs (cdr arms) (cons key seen)) (rel end)))))))))
(stmt 'match (lambda (x)
  (let ((saved env) (t (expr (second x))))
    (if (= (head t) 'enum) nil (error "expected enum"))
    (bind-value '$match t)
    (cases (rest3 t) (rest2 x) nil) (set! env saved))))
; Only an unrecognized statement can be a final expression. Ignore erased
; forms when testing for a final return.
(define other-statement (lambda (x prev tail k)
  (if (assq k erased-statements) prev
    (if tail (begin (return-value x) 'return)
      (if (if k (assq (expr x) '((unit) (never))) (= x 'unit)) 'unit (fail "unused call result" k))))))
; The four frequent forms account for most statements. Branch on a
; local symbol before searching the list of remaining handlers.
(define statement (lambda (x prev tail k)
  (if (= k 'let) (begin (let-value (car (cdr x)) (car (cdr (cdr x)))) k)
    (if (= k 'when) (begin (branch x) k)
      (if (= k 'return) (begin (return-value (car (cdr x))) k)
        (if (= k 'set!)
          (begin (set! x (cdr x))
            (assign (car x) (car (cdr x)) (if (symbol? (car x)) (assq (car x) env) #f)) k)
          (slow-statement x prev tail k (assq k statements))))))))
(define slow-statement (lambda (x prev tail k handler)
  (if handler (begin ((cdr handler) x) k) (other-statement x prev tail k))))
(define body (lambda (xs prev outer)
  (if (null? xs) (= prev 'return)
    (body (cdr xs) (statement (car xs) prev (if outer (null? (cdr xs)) #f)
      (if (pair? (car xs)) (car (car xs)) #f)) outer))))
(define restore-env (lambda (saved result) (set! env saved) result))
(define sequence (lambda (xs)
  (if (null? xs) (error "missing statement")
    (if (assq (head (car xs)) '((invariant) (decreases))) (sequence (cdr xs))
      (restore-env env (body xs #f #f))))))
(define block (lambda (x)
  (if (not (= (car x) 'body)) (error "expected body") nil)
  (restore-env env (body (cdr x) #f #f))))
(define params (lambda (xs base)
  (if (null? xs) base
    (begin (set! base (params (cdr xs) base))
      (local (car (car xs)) (second (car xs)) base) (+ 8 base)))))
(define emit-body (lambda (result size)
  (if (body (cdr result) #f #t) nil (return-zero))
  (patch size frame-size)
  ; Only the signature is needed for later calls. Drop the lowered body
  ; so a collection does not copy it along with the remaining syntax.
  (set-cdr! result nil)))
(define emit-function (lambda (item d)
  (set! active (car item)) (set! env nil) (set! frame-size 0) (set! bounds-site #f)
  (set! ret-pc 0) (set! zero-pc 0)
  (set! addresses (bind item pc addresses))
  (set! d (cdr (cdr d))) ; skip the function head and name
  (set! result-type (car (cdr d)))
  (cleanup (- (params (car d) (if (aggregate result-type) 24 16)) 16))
  (le 0xec8148e5894855 7) (emit-body (cdr d) (hole))))
(define function (lambda (item) (emit-function item (cdr item))))
(define startup (lambda ()
  (if (not entry) (error "missing main") nil)
  (header) (le 0xe78949 3) ; preserve initial Linux rsp in r15
  (let ((arity (count (third (cdr entry)))))
    (if (> arity 2) (error "main arity") nil)
    (if (= arity 1) (le 0x50c8ff48078b49 7) nil) ; argc - 1
    (if (= arity 2) (emit '(0x41 255 0x37 0x49 0x8d 0x47 8 0x50)) nil))
  (ref-call entry) (le 0xc789 2) (sys 231)
  (set! trap pc) (set! trap-target (cons pc nil))
  (byte 0xbf) (dword 255) (sys 231)))
(define command (lambda (i) (let ((arg (argv i)))
  (if arg (cons arg (command (+ i 1))) nil))))
(define output #f)
(define sources (lambda (args)
  (if (null? args) nil
    (if (bytes-eq? (car args) "-o")
      (begin (if output (error "duplicate -o") nil)
        (set! output (second args)) (sources (rest2 args)))
      (cons (car args) (sources (cdr args)))))))
(define files (sources (command 1)))
(if output nil (begin (set! output (car files)) (set! files (cdr files))))
; Let read-s1 use the free heap before allocating per-module declaration
; indexes. Keep file order, discarding each source bytevector immediately.
(define prepare (lambda (ms) (each prepare-module ms) ms))
(define read-modules (lambda (xs)
  (if (null? xs) nil
    (cons (prepare (read-s1 (read-file (car xs)))) (read-modules (cdr xs))))))
(each (lambda (ms) (each register-module ms)) (read-modules files))
(each (lambda (p)
  (let ((t (car p)))
    (if (= (car t) 'enum) (layout-enum t) (explicit-record t)))) owners)
(set! image (make-bytes (+ limit 8)))
(startup)
(each signature functions)
(each function functions)
; All bodies have been lowered. Replace each function item's module with
; its final address so forward and backward calls patch in constant time.
(each (lambda (a) (set-car! (car a) (cdr a))) addresses)
(each (lambda (p) (store-le! image (car p) (- (car (cdr p)) (+ 4 (car p))) 4)) calls)
(patch 96 pc) (patch 104 pc)
(write-file output (bytes-slice image 0 pc))
