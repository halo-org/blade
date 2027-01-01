; lisp0 bootstrap/compiler/boot.lisp module.blade ... -o program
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
(define lookup (lambda (k xs)
  (set! xs (assq k xs)) (if xs (cdr xs) (fail "unbound name" k))))
(define bind (lambda (k v xs) (cons (cons k v) xs)))
(define pair (lambda (a b) (cons a (cons b nil))))
(define head (lambda (x) (if (pair? x) (car x) x)))
(define references '((ref) (mut-ref)))
(define qualify (lambda (mod name)
  (set! mod (symbol->bytes mod)) (set! name (symbol->bytes name))
  (join-name mod name (make-bytes (+ 1 (+ (length mod) (length name)))))))
(define join-name (lambda (a b out)
  (bytes-copy! out 0 a) (bytes-set! out (length a) 46)
  (bytes-copy! out (+ 1 (length a)) b) (read out)))

; Long unsigned literals come from read-s1 as @<digits>.
(define wide-words (lambda (s i base hi lo d)
  (if (= i (length s)) (cons hi lo)
    (begin
      (set! d (bytes-ref s i))
      (set! lo (+ (* lo base) (- d (if (< d 58) 48 (if (< d 97) 55 87)))))
      (set! hi (+ (* hi base) (/ lo 4294967296)))
      (if (>= hi 4294967296) (error "u64 literal overflow")
        (wide-words s (+ i 1) base hi (% lo 4294967296) #f))))))

; One flat RX ELF segment. Positions include the 120-byte ELF header.
(define image #f) (define pc 0) (define trap 0)
; Keep the live image small during collection. Grow geometrically up
; to 4 MiB. A store takes at most eight bytes. Short templates can
; take three more for the full prologue. Longer sequences use
; copy-code directly.
(define limit (- 1048576 8))
(define code-limit (- limit 3))
; Select the destination as part of the write. Near the limit, check
; the exact width and return the new image if it moved. The busiest
; emitters use the same check directly to avoid a call per instruction.
(define grow (lambda (n)
  (if (> (+ pc n) (length image))
    (if (= (length image) 4194304) (error "image too large")
      (let ((next (make-bytes (* 2 (length image)))))
        (bytes-copy! next 0 image) (set! image next)
        (set! limit (- (length next) 8)) (set! code-limit (- limit 3)) (grow n))) image)))
(define le (lambda (n width)
  (set! pc (store-le! (if (> pc limit) (grow width) image) pc n width))))
(define byte (lambda (n) (set! pc (store-le! (if (> pc limit) (grow 1) image) pc n 1))))
(define copy-code (lambda (s) (set! pc (bytes-copy! (grow (length s)) pc s))))
(define dword (lambda (n) (set! pc (store-le! (if (> pc limit) (grow 4) image) pc n 4))))
(define patch (lambda (pos n) (store-le! image pos n 4)))
; Record the end PC of each rel32 instruction, the base of its
; displacement. A pending jump holds this PC, or (target . end) when
; resolved out of order. Settle from the inside out so intervening
; branches reach their final size before computing the displacement.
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
        (patch (- (cdr (car xs)) 4) (- (car (car xs)) (cdr (car xs)))) nil)
      (flush (cdr xs))) nil)))
(define freeze (lambda ()
  (if (pair? targets) (begin (flush pending) (set! targets nil)) nil)
  (set! pending nil) (set! frozen pc)))
; The reserved width includes the four-byte displacement.
(define jump (lambda (op n)
  (set! pc (store-le! (if (> pc limit) (grow n) image) pc op n))
  (set! pending (cons pc pending))))
; The open jumps themselves precede the one shrinking. Their resolved
; targets and the call sites are both newest first, so only visit the
; entries inside the moved suffix. A settled target is never read again.
(define slide-targets (lambda (xs p n)
  (if (>= (car (car xs)) p)
    (begin (set-car! (car xs) (- (car (car xs)) n))
      (if (pair? (cdr xs)) (slide-targets (cdr xs) p n) nil)) nil)))
; Calls are a flat list of (end item ...) so the moving PC is always
; at the head. The startup call precedes every movable branch and
; stops this walk. A call cannot end at the same PC as the branch.
(define slide-calls (lambda (xs p n)
  (set-car! xs (- (car xs) n))
  (if (> (car (cdr (cdr xs))) p) (slide-calls (cdr (cdr xs)) p n) nil)))
; A direct jump targets pc, so the displacement is also the size of
; the suffix. For a crossing jump it may be smaller. Check that suffix
; separately before recursing so each copy stays within 512 bytes.
(define settle (lambda (p delta)
  (set! held #f)
  (set! pending (cdr pending))
  (if (< delta 128)
    (begin
      ; Reuse delta for the bytes saved: three for JMP, four for Jcc.
      (if (= (bytes-ref image (- p 5)) 0xe9)
        (begin (store-le! image (- p 5) (+ 0xeb (* 256 delta)) 2) (set! delta 3))
        (begin
          (store-le! image (- p 6) (+ (- (bytes-ref image (- p 5)) 16) (* 256 delta)) 2)
          (set! delta 4)))
      (set! pc (bytes-copy! image (- p delta) (bytes-slice image p pc)))
      (if (>= zero-pc p) (set! zero-pc (- zero-pc delta)) nil)
      (if (>= ret-pc p) (set! ret-pc (- ret-pc delta)) nil)
      (if (> (car calls) p) (slide-calls calls p delta) nil)
      (set! value-end #f))
    (store-le! image (- p 4) delta 4))
  (if (pair? targets)
    (if (null? pending) (set! targets nil)
      (begin
        ; On a short jump delta now holds the saved width. Long jumps
        ; keep their original displacement and move nothing.
        (if (< delta 128) (slide-targets targets p delta) nil)
        (if (pair? (car pending))
          (if (<= (- pc (cdr (car pending))) 512)
            (settle (cdr (car pending)) (- (car (car pending)) (cdr (car pending))))
            (settle-long (car pending))) nil))) nil)))
; Every earlier jump has at least as long a suffix. Patch the resolved
; prefix without moving it. Stop at the first unknown target.
(define settle-long (lambda (site)
  (set! pending (cdr pending))
  (store-le! image (- (cdr site) 4) (- (car site) (cdr site)) 4)
  (if (null? pending) (set! targets nil)
    (if (pair? (car pending)) (settle-long (car pending)) nil))))
(define rel (lambda (site)
  (if (= site pending) (settle (car site) (- pc (car site)))
    (if (pair? (car site)) (begin (rel (cdr site)) (rel (car site)))
      (begin
        (set! held #f)
        (if (<= (car site) frozen)
          (begin (store-le! image (- (car site) 4) (- pc (car site)) 4) (freeze))
          (begin (set-car! site (cons pc (car site))) (set! targets (cons (car site) targets)))))))))
(define back (lambda (top)
  (if (< (- pc top) 127) (le (+ 0xeb (* 256 (- top (+ pc 2)))) 2)
    (le (+ 0xe9 (* 256 (- top (+ pc 5)))) 5)) (freeze)))
; Traps use the same deferred rel32 fixups as calls.
(define trap-target #f)
; A taken JAE keeps CF clear, so it can branch back to another JAE
; that targets the trap. Remember its list cell so slide-calls can
; update its end PC when a preceding branch shrinks. Do not cross
; an open jump that could still shrink between the two sites.
(define bounds-site #f)
(define nearby (lambda (site reach)
  ; Subtract the old JAE (6 bytes) and the new short JAE (2 bytes)
  ; from the 128-byte backward reach. A fused CMP costs three more.
  (if (if site (<= (- pc (car site)) reach) #f)
    (if (null? pending) #t (< (car pending) (car site))) #f)))
(define guard (lambda (cc)
  (if (if (= cc 0x83) (nearby bounds-site 120) #f)
    (set! pc (store-le! (if (> pc limit) (grow 2) image) pc
      (+ 0x73 (* 256 (- (car bounds-site) (+ pc 8)))) 2))
    (begin (set! pc (store-le! (if (> pc limit) (grow 6) image) pc (+ 15 (* cc 256)) 6))
      (set! calls (cons pc (cons trap-target calls)))
      (if (= cc 0x83) (set! bounds-site calls) nil)))))
; A shared branch target must also have the same stack depth. Give
; operands evaluated under a temporary push their own guard site and
; restore the caller's site for use after the matching pop.
(define unspill (lambda (site t) (set! bounds-site site) t))
(define spilled (lambda (x)
  (unspill bounds-site (begin (set! bounds-site #f) (expr x)))))
(define spilled-as (lambda (site t x)
  (set! bounds-site #f) (typed t x) (set! bounds-site site)))
(define literal (lambda (n)
  (if (= n 0) (set! pc (store-le! (if (> pc limit) (grow 2) image) pc 0xc031 2))
    (if (if (< n 0) #f (< n 256))
      ; xor eax,eax; mov al,n
      (set! pc (store-le! (if (> pc limit) (grow 4) image) pc (+ 0xb0c031 (* n 0x1000000)) 4))
      (if (< n 4294967296)
        (set! pc (store-le! (if (> pc limit) (grow 5) image) pc (+ 0xb8 (* n 256)) 5))
        (begin
          (set! pc (store-le! (if (> pc limit) (grow 2) image) pc 0xb848 2))
          (set! pc (store-le! (if (> pc limit) (grow 8) image) pc n 8)))))) 'literal))
(define wide-value (lambda (s)
  (if (= (bytes-ref s 2) 120) (wide-words s 3 16 0 0 #f) (wide-words s 1 10 0 0 #f))))
(define wide (lambda (words)
  ; Pack MOV RAX with the low 32 bits, then emit the high 32 bits.
  (set! pc (store-le! (if (> pc limit) (grow 6) image) pc (+ 0xb848 (* (cdr words) 65536)) 6))
  (set! pc (store-le! (if (> pc limit) (grow 4) image) pc (car words) 4)) 'literal))
(define header (lambda ()
  ; ELF64 ident, executable type, x86-64 machine and version.
  (le 0x010102464c457f 8) (le 0 8) (le 0x1003e0002 8) (le 0x400078 8) (le 64 8)
  (le 0 8) (dword 0)
  (le 0x000100380040 8) (dword 0) ; 64-byte header, one 56-byte program header
  (le 0x500000001 8) (le 0 8) ; PT_LOAD, RX
  (le 0x400000 8) (le 0x400000 8) (le 0 8) (le 0 8) (le 4096 8)))

; Private names shadow imports. Exports also support Module.name.
(define modules (vector 1024)) (define active #f) (define public (vector 1024))
; Use symbol-slot directly for private lookups on small module sets.
; Above 512 KiB of slot storage, switch to compact indexes. Both forms
; retain complete collision chains. Unoccupied slots contain zero.
(define module-count 0) (define compact-tables #f) (define private-slots 1024)
(define chain (lambda (b) (if (pair? b) b nil)))
(define fetch (lambda (table key)
  (set! table (vector-ref table (symbol-slot key)))
  (if (= table 0) #f (assq key table))))
(define insert-at (lambda (table key value i)
  (vector-set! table i (cons (cons key value) (chain (vector-ref table i))))))
(define insert (lambda (table key value) (insert-at table key value (symbol-slot key))))
(define exported (vector 1024)) (define checked-imports #f)
(define owners nil) (define functions nil) (define entry #f)
(define calls nil)
(define exports (lambda (m) (cdr (car (cdr (cdr m))))))
; Each exported name has a short list of (module-name . item) bindings.
; The header reserves a binding. Only an actual declaration fills it.
(define index-export (lambda (key name bucket)
  (if bucket (set-cdr! bucket (bind name #f (cdr bucket)))
    (insert exported key (bind name #f nil)))))
(define index-exports (lambda (xs name)
  (if (pair? xs)
    (begin
      (if (pair? (car xs)) nil
        (index-export (car xs) name (assq (car xs) (vector-ref exported (symbol-slot (car xs))))))
      (index-exports (cdr xs) name)) nil)))
; Erase only the optional, empty marker in the module header. Boot does
; not establish purity. The native compiler checks the resolved closure.
(define module-header (lambda (m)
  (if (= (head (third m)) 'pure)
    (if (null? (cdr (third m))) (set-cdr! (cdr m) (rest3 m))
      (error "expected (pure)")) nil)))
(define no-effects (lambda (x) (error "effects require Direct")))
(define capabilities (lambda (xs)
  (if (null? xs) nil
    (begin
      (if (symbol? (car xs))
        (if (assq (car xs) '((linux) (stdin) (stdout) (argv))) nil (no-effects (car xs))) nil)
      (capabilities (cdr xs))))))
; The seed erases literal resource clauses only. read-s1 represents
; integer literals outside the Lisp0 range as symbols starting with @.
(define literal-bounds (lambda (b)
  (let ((steps (assq 'steps (cdr b))))
    (if (if steps (= (head (second b)) 'stack) #f) nil
      (fail "inferred bounds require Direct" b))
    (let ((n (second steps)))
      (if (if (number? n) #t (if (symbol? n) (= (bytes-ref (symbol->bytes n) 0) 64) #f))
        nil (fail "symbolic bounds require Direct" b))))))
; Carry the clause head in a spare slot while walking to the body.
(define implementation (lambda (xs k)
  (if (null? xs) (error "missing implementation")
    (begin
      (set! k (if (pair? (car xs)) (car (car xs)) (car xs)))
      (if (= k 'bounds) (literal-bounds (car xs)) nil)
      (if (assq k '((bounds) (ct) (intrinsic) (stack-fuel) (spec) (proof)))
        (implementation (cdr xs) #f)
        (if (= k 'uses)
          (begin (capabilities (cdr (car xs))) (implementation (cdr xs) #f))
          (if (= k 'meta) (error "unexpected meta") xs)))))))
; Contract slots are (name module declaration implementation . used).
; Keep this namespace separate from callable exports. Collect local slots
; before pairing any function, then resolve bases after reading all files.
(define contract-scopes nil)
(define public-contracts nil)
(define use-contract (lambda (slot)
  (set-cdr! (rest3 slot) #t) slot))
(define contract-export (lambda (m slots key)
  (if (if (= (car key) 'contract) (= (count key) 2) #f) nil
    (fail "expected contract export" key))
  (let ((name (second key)))
    (let ((slot (assq name slots)) (qualified (qualify (second m) name)))
      (if (not slot) (fail "unknown contract export" name) nil)
      (if (assq qualified public-contracts) (fail "duplicate contract export" name) nil)
      (set! public-contracts (bind qualified (use-contract slot) public-contracts))))))
(define contract-import (lambda (name imports)
  (if (null? imports) (fail "unknown base contract" name)
    (let ((found (assq (qualify (car imports) name) public-contracts)))
      (if found (cdr found) (contract-import name (cdr imports)))))))
(define contract-target (lambda (m name)
  (let ((local (assq name (lookup m contract-scopes))) (imports (cdr (fourth m))))
    (use-contract (if local local
      (let ((found (assq name public-contracts)))
        (if (if found (member (second (second (cdr found))) imports) #f)
          (cdr found) (contract-import name imports))))))))
(define signature-owners nil)
(define base-contract (lambda (slot path)
  (if (member slot path) (fail "cyclic contract refinement" (car slot)) nil)
  (let ((d (third slot)))
    (if (symbol? (third d))
      (base-contract (contract-target (second slot) (third d)) (cons slot path)) slot))))
(define signature-of (lambda (slot) (rest2 (third (base-contract slot nil)))))
(define signature-body (lambda (sig)
  (if (= (head (car sig)) 'generic) (cdr sig) sig)))
(define signature-options (lambda (xs allowed)
  (if (pair? xs)
    (let ((k (head (car xs))))
      (if (not (assq k allowed)) (fail "invalid contract clause" k) nil)
      (if (assq k (cdr xs)) (fail "duplicate contract clause" k) nil)
      (if (assq k '((extern) (ct) (stack-fuel) (intrinsic)))
        (let ((n (count (car xs))))
          (if (if (= k 'ct) (= n 1) (if (= k 'extern) (if (= n 3) #t (= n 2)) (= n 2)))
            nil (fail "invalid attribute arity" k))) nil)
      (if (= k 'bounds) (literal-bounds (car xs)) nil)
      (if (assq k '((requires) (ensures))) (set-cdr! (car xs) nil) nil)
      (signature-options (cdr xs) allowed)) nil)))
(define check-signature (lambda (sig native)
  (if (= (head (car sig)) 'params) nil (error "expected contract params"))
  (if (if (= (head (second sig)) 'returns) (= (count (second sig)) 2) #f) nil
    (error "expected contract returns"))
  (let ((names nil))
    (each (lambda (p)
      (if (if (symbol? (car p)) (= (count p) 2) #f) nil (fail "bad contract parameter" p))
      (if (if (= (car p) 'result) #t (member (car p) names))
        (fail "bad contract parameter name" (car p)) nil)
      (set! names (cons (car p) names))) (cdr (car sig))))
  (signature-options (rest2 sig)
    (if native '((ct) (extern) (uses) (bounds) (stack-fuel) (intrinsic) (requires) (ensures))
      '((ct) (uses) (bounds) (requires) (ensures))))))
(define declared-effects #f)
(define prepare-effect (lambda (d)
  ; Declarations alone have no code. Invoking or handling an operation
  ; still requires the native compiler, just as an open effect row does.
  (set! declared-effects #t)
  (each (lambda (op)
    (if (= (car op) 'contract) (check-signature (rest2 op) #f)
      (if (= (car op) 'op) nil (fail "invalid operation" op)))) (rest2 d))
  (set-cdr! (cdr d) nil)))
(define collect-contracts (lambda (m ds)
  (let ((slots nil))
    (each (lambda (d)
      (if (= (car d) 'contract)
        (begin
          (if (assq (second d) slots) (fail "duplicate contract" (second d)) nil)
          (if (symbol? (third d)) (signature-options (rest3 d) '((ct) (bounds) (ensures)))
            (check-signature (signature-body (rest2 d)) #t))
          (set! slots (cons (cons (second d) (cons m (cons d (cons #f #f)))) slots))) nil)) ds)
    (set! contract-scopes (bind m slots contract-scopes))
    (each (lambda (key) (if (pair? key) (contract-export m slots key) nil)) (exports m))
    (each (lambda (d)
      (if (= (car d) 'fn)
        (let ((slot (assq (second d) slots)))
          (if slot
            (begin
              (if (fourth slot) (fail "duplicate function" (second d)) nil)
              (set-car! (rest3 (use-contract slot)) d))
            (prepare-decls d nil)))
        (if (= (car d) 'instance) nil (prepare-other d (car d))))) ds))))
(define type-count (lambda (xs)
  (if (if (pair? xs) (symbol? (car xs)) #f) (+ 1 (type-count (cdr xs))) 0)))
(define check-need (lambda (m need)
  (if (if (= (head need) 'needs) (= (count need) 3) #f) nil (fail "invalid need" need))
  (let ((target (third need)))
    (if (= (car target) 'contract) (check-signature (cdr target) #f)
      (let ((sig (signature-of (contract-target m (car target)))))
        (if (= (count (cdr target))
              (if (= (head (car sig)) 'generic) (type-count (cdr (car sig))) 0)) nil
          (fail "contract type arity" target)))))))
; Rebuild every parameter pair: signature-size later overwrites the type
; and tail with a canonical type and frame displacement. Two refinements
; must never share those cells, even when they have identical signatures.
(define binder-key (lambda (x)
  (if (if (pair? x) (= (car x) 'mut) #f)
    (if (= (count x) 2) (second x) (fail "invalid mutable binder" x)) x)))
(define typed-binders (lambda (xs ps)
  (if (null? ps) (if (null? xs) nil (error "too many function binders"))
    (begin
      (if (null? xs) (error "missing function binder") nil)
      (let ((name (binder-key (car xs))) (p (car ps)))
        (if (if (pair? name) #t (if (= name '_) #t (= name (car p)))) nil
          (fail "binder differs from contract" name))
        (cons (pair name (second p)) (typed-binders (cdr xs) (cdr ps))))))))
(define same-names (lambda (a b)
  (if (null? a) (null? b)
    (if (null? b) #f (if (= (car a) (car b)) (same-names (cdr a) (cdr b)) #f)))))
(define check-binders (lambda (xs seen)
  (if (pair? xs)
    (let ((key (binder-key (car xs))))
      (if (pair? key)
        (begin
          (if (null? (cdr key)) (error "expected record pattern") nil)
          (set! seen (check-binders key seen)))
        (if (= key '_) nil
          (begin
            (if (member key seen) (fail "duplicate function binder" key) nil)
            (set! seen (cons key seen)))))
      (check-binders (cdr xs) seen)) seen)))
; A final conditional can supply a value instead of two statement blocks.
; Reuse the boot emitter's existing branch and explicit return lowering.
(define tail-arm (lambda (value)
  (if (= (head value) 'body)
    (begin (if (pair? (cdr value)) (lower-tail (cdr value) #t) nil) value)
    (pair 'body (if (= (head value) 'if) (tail-if value) (pair 'return value))))))
(define tail-if (lambda (x)
  (cons 'if (cons (second x) (pair (tail-arm (third x)) (tail-arm (fourth x)))))))
(define lower-tail (lambda (xs nested)
  (if (pair? (cdr xs)) (lower-tail (cdr xs) nested)
    (let ((x (car xs)))
      (if (= (head x) 'return) (begin (set! x (second x)) (set! nested #f)) nil)
      (if (= (head x) 'if) (set-car! xs (tail-if x))
        (if (if nested (not (assq (head x) '((let) (set!) (when) (for) (while) (match)
                                            (cond) (by) (assert)))) #f)
          (set-car! xs (pair 'return x)) nil))))))
(define pair-body (lambda (d sig)
  (let ((args (typed-binders (third d) (cdr (car sig)))) (body (rest3 d))
        (uses (assq 'uses sig)) (external (assq 'extern sig)))
    (if (null? body) (error "missing implementation") nil)
    (check-binders (third d) nil)
    (if (= (second (second sig)) 'unit) nil (lower-tail body #f))
    (if uses (capabilities (cdr uses)) nil)
    (if external
      (begin
        (if (if (null? (cdr body)) (if (pair? (car body)) (same-names external (car body)) #f) #f)
          nil (fail "extern body differs from contract" (second d)))
        ; Boot writes a closed ELF, not a relocatable object. Reserve the
        ; adapter name so a call cannot fall through to a different import.
        (set-car! d 'extern-adapter))
      (if (= (head (car body)) 'extern) (error "missing extern clause") nil))
    (set-cdr! (cdr d) (cons args (cons (second (second sig)) body))))))
(define prepare-slot (lambda (slot)
  (let ((base (base-contract slot nil)) (d (fourth slot)))
    (let ((sig (rest2 (third base))) (owner (second base)))
      (if d (pair-body d (signature-body sig)) nil)
      (if (= (head (car sig)) 'generic)
        (begin
          (each (lambda (arg) (if (pair? arg) (check-need owner arg) nil)) (cdr (car sig)))
          (if d (set-car! d 'template) nil))
        ; A local type must not shadow a type from the defining contract.
        (if (if d (not (= owner (second slot))) #f)
          (set! signature-owners (bind d owner signature-owners)) nil))))))
; A canonical template emits no code of its own. Local instances replace
; type and operation formals in a fresh copy, including recursive calls.
(define template-args (lambda (formals actuals env)
  (if (null? formals) (if (null? actuals) env (error "extra instance argument"))
    (begin
      (if (null? actuals) (error "missing instance argument") nil)
      (let ((f (car formals)))
        (template-args (cdr formals) (cdr actuals)
          (bind (if (pair? f) (second f) f) (car actuals) env)))))))
(define specialize-name (lambda (x args)
  (let ((p (assq x args))) (if p (cdr p) x))))
(define specialize-type (lambda (t args)
  (if (pair? t) (cons (car t) (cons (specialize-type (second t) args) (rest2 t)))
    (specialize-name t args))))
; Substitute call heads and type positions, never ordinary value names,
; field selectors or binding patterns that happen to have the same spelling.
(define specialize-body (lambda (xs args)
  (if (null? xs) nil
    (let ((x (car xs)))
      (if (pair? x)
        (let ((k (car x)) (tail (cdr x)))
          (if (assq k '((type) (cast) (view-as) (sizeof) (buffer) (slice) (mut-slice)))
            (set! tail (cons (specialize-type (car tail) args) (specialize-body (cdr tail) args)))
            (set! tail (specialize-body tail args)))
          (set! x (cons (specialize-name k args) tail))) nil)
      (cons x (specialize-body (cdr xs) args))))))
(define specialize-params (lambda (xs args)
  (if (null? xs) nil
    (cons (pair (car (car xs)) (specialize-type (second (car xs)) args))
      (specialize-params (cdr xs) args)))))
; Type arguments belong to the instance site, even if the surrounding
; signature belongs to an imported base. Defer resolving these names
; until all modules have been registered. Do not substitute operations
; or the template's recursive name into a signature.
(define type-arguments (lambda (formals actuals site)
  (if (if (pair? formals) (symbol? (car formals)) #f)
    (bind (car formals) (if site (cons '$actual (cons site (car actuals))) (car actuals))
      (type-arguments (cdr formals) (cdr actuals) site)) nil)))
(define instantiate (lambda (d slots)
  (let ((slot (assq (third d) slots)))
    (if (if slot (if (fourth slot) (= (car (fourth slot)) 'template) #f) #f) nil
      (fail "generic declarations require Direct" (second d)))
    (let ((base (base-contract slot nil)) (sig (rest2 (fourth slot))))
      (let ((formals (cdr (third (third base)))) (owner (second base)) (site (second slot)))
        (if (= owner site) (set! site #f)
          (set! signature-owners (bind d owner signature-owners)))
        (let ((args (template-args formals (rest3 d) (bind (third d) (second d) nil))))
          (let ((types (type-arguments formals (rest3 d) site)))
            (set-car! d 'fn)
            (set-cdr! (cdr d) (cons (specialize-params (car sig) types)
              (cons (specialize-type (second sig) types)
                (specialize-body (rest2 sig) args)))))))))))
(define lower-contracts (lambda (scope)
  (each prepare-slot (cdr scope))
  (each (lambda (d) (if (= (car d) 'instance) (instantiate d (cdr scope)) nil))
    (rest2 (rest2 (car scope))))))
(define finish-contracts (lambda (scope)
  (each (lambda (slot)
    (if (if (fourth slot) #f (member (car slot) (exports (car scope))))
      (fail "contract has no callable export" (car slot)) nil)
    (if (cdr (rest3 slot)) nil (fail "unused contract" (car slot)))
    (set-cdr! (third slot) nil)) (cdr scope))))
; Discard ghost clauses as each module arrives. This keeps them out of
; the live set if the reader collects before processing a later file.
(define prepare-decls (lambda (d xs)
  (if (= (car d) 'fn)
    (begin
      (set! d (cdr d)) ; name, parameters, result, clauses and body
      (if (if (pair? (car (cdr d)))
            (= (car (car (cdr d))) 'generic) (= (car (cdr d)) 'generic))
        (fail "generic declarations require Direct" (car d)) nil)
      (set! d (cdr (cdr d))) (set-cdr! d (implementation (cdr d) #f)))
    (prepare-other d (car d)))
  (if (pair? xs) (prepare-decls (car xs) (cdr xs)) nil)))
; A field named secret, local or sealed is still a field unless its
; complete shape is a marker. A valid marker precedes all fields.
(define quality-names '((no-copy) (linear) (secret) (local)))
(define checked-header (lambda (entry)
  (if (pair? entry)
    (if (if (= (car entry) 'sealed)
          (if (null? (cdr entry)) #t (assq (second entry) quality-names))
          (if (assq (car entry) quality-names) (null? (cdr entry)) (= (car entry) 'invariant)))
      (fail "checked records require Direct" entry) nil) nil)))
(define prepare-other (lambda (d k)
  (if (if (= k 'struct) (= (head (third d)) 'open-record) #f)
    (set-cdr! (cdr d) (cdr (rest2 d))) nil)
  (if (assq k '((struct) (enum))) (checked-header (third d)) nil)
  (if (if (= k 'type) (pair? (third d)) #f)
    (let ((ty (third d)))
      (if (if (= (car ty) 'secret) #t (= (head (second ty)) 'where))
        (fail "checked types require Direct" ty) nil)) nil)
  (if (= k 'meta) (error "unexpected meta") nil)
  (if (= k 'effect) (prepare-effect d) nil)
  (if (assq k '((ghost-enum) (spec-fn) (ghost-fn) (proof))) (set-cdr! d nil) nil)
  (if (= k 'pure) (error "misplaced (pure)") nil)
  (if (if (assq k '((struct) (enum))) (= (head (third d)) 'generic) (= k 'instance))
    (fail "generic declarations require Direct" (second d)) nil)))
(define prepare-module (lambda (m)
  (set! module-count (+ module-count 1))
  (if (= module-count 65) (begin (set! compact-tables #t) (set! private-slots 128)) nil)
  (module-header m)
  (if (= (head (third m)) 'export) nil (error "expected export"))
  (if (= (head (fourth m)) 'import) nil (error "expected import"))
  (if (= (car m) 'module) nil (error "expected module"))
  (let ((ds (rest2 (rest2 m))))
    (if (assq 'contract ds) (collect-contracts m ds)
      (begin
        (each (lambda (key) (if (pair? key) (contract-export m nil key) nil)) (exports m))
        (if (pair? ds) (prepare-decls (car ds) (cdr ds)) nil))))))
; Use the same private bucket for the duplicate check and insertion.
; Then reuse slot for the export entry. Publish a name only if both
; the spelling and the declaring module match the reserved binding.
(define register-item (lambda (m d key item slot b)
  (set! b (vector-ref (car m) slot))
  (if (pair? b) (if (assq key b) (fail "duplicate declaration" key) nil) (set! b nil))
  (vector-set! (car m) slot (cons (cons key item) b))
  (if (assq (car d) '((struct) (enum))) (set! owners (bind d m owners)) nil)
  (if (if (set! slot (assq key (vector-ref exported (symbol-slot key))))
        (set! slot (assq (car (cdr m)) (cdr slot))) #f)
    (begin (set-cdr! slot item) (insert public (qualify (car (cdr m)) key) item)) nil)
  (if (= (car d) 'fn)
    (begin (set! functions (cons item functions))
      (if (= key 'main) (if entry (error "duplicate main") (set! entry item)) nil)) nil)))
; Carry the module through the declaration walk instead of capturing it
; in a callback. Register in source order, prepending each function.
(define register-items (lambda (m xs)
  (if (pair? xs)
    (begin
      (if (assq (car (car xs)) '((fn) (const) (struct) (enum) (type) (extern-adapter)))
        (register-item m (car xs) (car (cdr (car xs))) (cons m (car xs))
          (% (symbol-slot (car (cdr (car xs)))) private-slots) #f) nil)
      (register-items m (cdr xs))) nil)))
(define register-module (lambda (m)
  (if (fetch modules (second m)) (fail "duplicate module" (second m)) nil)
  (index-exports (exports m) (second m))
  ; Keep private names on the module, and only exports in the import index.
  (set-car! m (vector private-slots))
  (register-items m (rest2 (rest2 m)))
  (insert modules (second m) #t)))
; Search providers in import order, not registration order. Until a full
; traversal succeeds, check each module before consulting its binding.
; An earlier match must still hide a later missing import.
(define imported (lambda (bindings names p)
  (if (pair? names)
    (begin
      (if (if (= active checked-imports) #t (fetch modules (car names))) nil
        (fail "unbound name" (car names)))
      (if (if (set! p (assq (car names) bindings)) (cdr p) #f) (cdr p)
        (imported bindings (cdr names) #f)))
    (begin (set! checked-imports active) #f))))
; Payload constructors follow declarations in lookup order. Only the
; enclosing enum must be exported for an imported variant to be visible.
(define unions nil)
(define constructor (lambda (key ts found)
  (if (null? ts) (if found found (fail "unknown declaration" key))
    (let ((t (car (car ts))))
      (let ((v (assq key (rest3 t))) (m (lookup t owners)))
        (if (if v (if (= m active) #t
              (if (member (second m) (cdr (fourth active)))
                (member (second t) (exports m)) #f)) #f)
          (if found (fail "ambiguous variant" key) (set! found (cons t (cdr v)))) nil)
        (constructor key (cdr ts) found))))))
; A complete miss visits every imported module. Only then is it safe
; to skip that walk without suppressing an unbound module diagnostic.
(define find-import (lambda (key p)
  (set! p (if p (cdr p)
    (if (set! p (assq key (vector-ref exported (symbol-slot key))))
      (imported (cdr p) (cdr (fourth active)) #f)
      (if (= active checked-imports) #f (imported nil (cdr (fourth active)) #f)))))
  ; Cache only successful imports alongside private declarations.
  (if p (insert-at (car active) key p (% (symbol-slot key) private-slots)) nil) p))
; Start with the key's slot. Probe its private bucket once, then let
; find-import handle a miss here or in dispatch.
(define find-name (lambda (key b)
  (set! b (vector-ref (car active) (if compact-tables (% b private-slots) b)))
  (if (if (= b 0) #f (set! b (assq key b))) (cdr b)
    (find-import key (assq key (vector-ref public (symbol-slot key)))))))
(define restore-module (lambda (saved value) (set! active saved) value))
(define in-module (lambda (m f) (restore-module active (begin (set! active m) (f)))))

; Scalars travel in RAX. Aggregate expressions yield an address. Array and
; record storage is inline, slices are {address, count}.
(define widths '((u64 8) (u8 1) (bool 1) (u32 4) (i64 8) (i8 1)
                 (i32 4) (f32 4) (u16 2) (i16 2) (unit 8) (literal 8) (linux 8)))
(define slices '((slice) (mut-slice)))
(define slice? (lambda (t) (if (pair? t) (assq (car t) slices) #f)))
; Lisp0 can branch on a local pair? and skip the table for scalars.
(define aggregates '((slice) (mut-slice) (array) (struct) (enum)))
(define aggregate (lambda (t) (if (pair? t) (assq (car t) aggregates) #f)))
(define signed-types '((i8) (i16) (i32) (i64)))
(define signed (lambda (t) (assq t signed-types)))
(define named-type (lambda (key item)
  (if item
    (if (= (car (cdr item)) 'type) (expand-type item) (cdr item))
    (fail "unknown declaration" key))))
(define expand-type (lambda (item)
  (in-module (car item) (lambda () (canonical (third (cdr item)))))))
; Resolve in the current module, as for a named type. Do not evaluate a
; constant initializer as code or accept an unchecked dynamic length.
(define array-extent (lambda (key)
  (if (number? key) key
    (let ((item (if (symbol? key) (find-name key (symbol-slot key)) #f)))
      (if item (set! item (cdr item)) (fail "expected array length constant" key))
      (if (if (= (car item) 'const) (= (third item) 'u64) #f) nil
        (fail "array length must be a const u64" key))
      (let ((n (fourth item)))
        (if (if (number? n) (if (> n 0) (<= n 65536) #f) #f) n
          (fail "expected literal array length in 1..65536" key)))))))
(define canonical (lambda (t)
  (if (= t 'u64) t
    (if (pair? t)
      (if (assq (car t) '((struct) (enum))) t
        (if (= (car t) '$actual) (in-module (second t) (lambda () (canonical (rest2 t))))
          (if (= (car t) 'array) (cons 'array (pair (canonical (second t)) (array-extent (third t))))
            (if (= (car t) 'secret) (fail "checked types require Direct" t)
              (cons (car t) (cons (canonical (car (cdr t))) (cdr (cdr t))))))))
      (if (= t 'bytes) '(slice u8)
        (if (assq t widths) t (named-type t (find-name t (symbol-slot t)))))))))
(define member-type (lambda (t ft)
  (if (assq ft widths) ft (in-module (lookup t owners) (lambda () (canonical ft))))))
(define larger (lambda (a b) (if (> a b) a b)))
; A payload-free enum has no entry in unions. Remember that negative
; result too, instead of scanning every variant on every width query.
(define empty-enums nil)
(define has-payload (lambda (vs)
  (if (null? vs) #f (if (null? (cdr (cdr (car vs)))) (has-payload (cdr vs)) #t))))
(define payload-scalars '((u64) (u32) (bool) (u8) (u16) (i8) (i16) (i32) (i64) (f32)))
(define payload-align (lambda (ty)
  (let ((t (if (= (head ty) 'array) (second ty) ty)))
    (if (= (head ty) 'array)
      (if (if (> (third ty) 0) (<= (third ty) 65536) #f) nil (fail "array size" ty)) nil)
    (if (slice? t) 8
      (if (= (head t) 'struct)
        (let ((a (third (arrange t (third t)))))
          (if (assq a '((1) (2) (4) (8))) a (fail "bad struct alignment" t)))
        (if (assq t payload-scalars) (width t) (fail "bad enum payload" t)))))))
(define visiting nil)
; A scalar aligns to its width. References and both slice descriptors
; align to a word. Only compound layouts need to inspect the element.
(define record-align (lambda (ty)
  (if (pair? ty)
    (if (assq (car ty) '((slice) (mut-slice) (ref) (mut-ref))) 8 (nested-align ty))
    (if (assq ty payload-scalars) (width ty) (nested-align ty)))))
(define nested-align (lambda (ty)
  (let ((t (if (= (head ty) 'array) (second ty) ty)))
    (if (assq (head t) references) 8
      (if (= (head t) 'enum)
        (begin (width t) (let ((p (assq t unions))) (if p (third p) (width (third t)))))
        (payload-align ty))))))
(define padded (lambda (x a) (* a (/ (+ x (- a 1)) a))))
; A width query may arrange a record before its declaration is checked.
; Stage the resolved types beside the cells that will hold them. Keep the
; original field lists, including their generated offsets, for diagnostics
; until the declaration pass validates the alignment.
(define inferred nil)
(define publish-field (lambda (p)
  (set-car! (car p) (cdr p))
  (set-cdr! (car p) (car (cdr (car p))))))
(define finish-layout (lambda (t record)
  (if record (begin (payload-align t) (each publish-field (cdr record)))
    (explicit-record t))))
(define arrange (lambda (t layout)
  (if (= (if (pair? layout) (car layout) layout) 'layout) layout
    (begin
      (if (member t visiting) (fail "recursive struct" t) nil)
      (set! visiting (cons t visiting))
      (arrange-fields t (if (= (head layout) 'inv) (rest3 t) (rest2 t)) 0 1 nil nil)
      (set! visiting (cdr visiting)) (third t)))))
(define arrange-fields (lambda (t fs size align names ready)
  (if (not (null? fs))
    (begin
      (if (null? (rest2 (car fs))) nil (fail "unexpected field offset" (car fs)))
      (if (assq (car (car fs)) names) (fail "duplicate field" (car fs)) nil)
      (arrange-type t fs size align (cons (car fs) names) ready
        (member-type t (car (cdr (car fs))))))
    (begin
      (set! size (padded size align))
      (if (if (> size 0) (<= size 65536) #f) nil (fail "bad struct size" t))
      (set-cdr! (cdr t) (cons (cons 'layout (pair size align)) (rest2 t)))
      (if ready (set! inferred (bind t ready inferred)) nil)))))
(define arrange-type (lambda (t fs size align names ready ty)
  (arrange-offset t fs size align names ready ty (record-align ty) (width ty))))
(define arrange-offset (lambda (t fs size align names ready ty a w)
  (set! size (padded size a))
  (set-cdr! (cdr (car fs)) (cons size nil))
  ; With positive sizes and alignments, padding places each field at
  ; or after the previous end. The padded record covers every field.
  ; Leave unusual widths to the explicit bounds and overlap checks.
  (arrange-fields t (cdr fs) (+ size w) (if (< a align) align a) names
    (if ready (if (< w 1) #f (if (< a 1) #f (bind (cdr (car fs)) ty ready))) #f))))
; A layout entry is (enum-declaration size payload-offset). The tag starts
; at zero. Both the offset and the final size respect every member alignment.
(define layout-enum (lambda (t)
  (if (if (assq t unions) #f
        (if (assq t empty-enums) #f
          (if (has-payload (rest3 t)) #t (begin (set! empty-enums (bind t #t empty-enums)) #f))))
    (let ((a (width (third t))) (n 0) (codes nil) (names nil)
          (limit (car (lookup (third t) '((u8 255) (u16 65535) (u32 4294967295))))))
      (each (lambda (v)
        (if (> (second v) limit) (fail "enum tag out of range" v) nil)
        (if (if (assq (car v) names) #t (member (second v) codes)) (fail "duplicate variant" v) nil)
        (set! codes (cons (second v) codes)) (set! names (cons v names))
        (if (null? (rest2 v)) nil
          (let ((ty (member-type t (third v))))
            (set! a (larger a (payload-align ty))) (set! n (larger n (width ty)))))) (rest3 t))
      (if (> (+ a n) 1048576) (fail "oversized enum" t) nil)
      (set! unions (bind t (pair (* a (+ 1 (/ (+ n (- a 1)) a))) a) unions))) nil)))
(define width (lambda (t)
  (if (= t 'u64) 8 (if (symbol? t)
    (if (= t 'u32) 4 (if (= t 'u8) 1 (if (= t 'bool) 1 (car (lookup t widths)))))
    (if (= (car t) 'struct) (car (cdr (arrange t (car (cdr (cdr t))))))
      (if (assq (car t) slices) 16 (if (assq (car t) references) 8
        (if (= (car t) 'array) (* (width (second t)) (third t))
          (if (= (car t) 'enum) (let ((p (begin (layout-enum t) (assq t unions))))
            (if p (second p) (width (third t)))) (fail "bad type" t))))))))))

; Opcode tables store little-endian bits and byte count.
(define packed (lambda (p)
  (set! pc (store-le! (if (> pc limit) (grow (car (cdr p))) image) pc (car p) (car (cdr p))))))
; A load also records the place value of its final ModRM byte.
(define load-ops '((u8 0xb60f 3 65536) (bool 0xb60f 3 65536) (i8 0xbe0f48 4 0x1000000)
  (u16 0xb70f 3 65536) (i16 0xbf0f48 4 0x1000000) (u32 0x8b 2 256) (f32 0x8b 2 256)
  (i32 0x6348 3 65536)))
(define narrow (lambda (op)
  (if op
    (if (= (car (cdr op)) 0x8b) ; mov eax,eax
      (set! pc (store-le! (if (> pc limit) (grow 2) image) pc 0xc089 2))
      (begin (set! op (cdr op)) ; use the register form of ModRM
        (set! pc (store-le! (if (> pc limit) (grow (car (cdr op))) image) pc
          (+ (car op) (* 0xc0 (car (cdr (cdr op))))) (car (cdr op)))))) nil)))
; A positive end PC marks a known 0 or 1 in RAX. A negative one marks
; a fresh descriptor instead. Each producer emits code, so the two
; cannot end at the same PC. Shortening a branch invalidates either.
(define value-end #f)
(define test (lambda (t)
  (if (assq t load-ops)
    (set! pc (store-le! (if (> pc limit) (grow 2) image) pc 0xc085 2))
    (set! pc (store-le! (if (> pc limit) (grow 3) image) pc 0xc08548 3))) t))
; A bool load zero-extends one byte. TEST EAX and SETNE AL normalize
; even a noncanonical byte in place. Other inputs can have high bits
; set, so test all of RAX and clear those bits afterwards.
(define truth (lambda (from)
  (if (= pc value-end) nil
    (begin
      (if (= from 'bool) (le 0xc0950fc085 5)
        ; TEST RAX,RAX; SETNE AL; MOVZX EAX,AL
        (set! pc (bytes-copy! (if (> pc code-limit) (grow 9) image) pc
          "\x48\x85\xc0\x0f\x95\xc0\x0f\xb6\xc0")))
      (set! value-end pc))) 'bool))
(define cast (lambda (t)
  (if (= t 'u64) t
    (if (= t 'bool) (truth #f) (begin (narrow (assq t load-ops)) t)))))
(define scalar-load (lambda (p) (if p (packed (cdr p)) (le 0x008b48 3))))
(define load (lambda (t)
  (if (= t 'u64) (le 0x008b48 3)
    (if (if (pair? t) (assq (car t) aggregates) #f) nil (scalar-load (assq t load-ops)))) t))
; SSE2 is baseline on x86-64. Cover a small aggregate with two unaligned
; 16-byte moves, loading both ends before either store, even when they
; overlap. A slice descriptor needs only the first move.
(define short-block (lambda (n) (if (>= n 16) (<= n 32) #f)))
(define copy-bytes (lambda (n)
  (if (= n 16) ; movdqu xmm0,[rax]; movdqu [rdi],xmm0
    (set! pc (store-le! (if (> pc limit) (grow 8) image) pc 0x077f0ff3006f0ff3 8))
    (if (short-block n)
      (begin ; movdqu xmm1,[rax+tail]
        (set! pc (store-le! (if (> pc limit) (grow 5) image) pc
          (+ 0x486f0ff3 (* (- n 16) 0x100000000)) 5))
        (set! pc (store-le! (if (> pc limit) (grow 8) image) pc 0x077f0ff3006f0ff3 8))
        ; movdqu [rdi+tail],xmm1
        (set! pc (store-le! (if (> pc limit) (grow 5) image) pc
          (+ 0x4f7f0ff3 (* (- n 16) 0x100000000)) 5)))
      (if (= n 12) ; qword and dword, both loaded before either store
        (begin (le 0x08508b088b48 6) (le 0x0857890f8948 6))
        (if (= n 4) (le 0x0f89088b 4) ; mov ecx,[rax]; mov [rdi],ecx
          (if (= n 8) (le 0x0f8948088b48 6)
            (begin (le 0xb9c68948 4) (dword n) (le 0xa4f3 2)))))))))
; Scalar stores include POP RDI before the sized MOV.
(define store (lambda (t)
  (if (= t 'u64) (set! pc (store-le! (if (> pc limit) (grow 4) image) pc 0x0789485f 4))
    (if (if (pair? t) (assq (car t) aggregates) #f)
      (begin (set! pc (store-le! (if (> pc limit) (grow 1) image) pc 0x5f 1))
        (copy-bytes (width t)))
      ; The byte and dword stores are common enough to emit directly.
      ; Use width for the other sizes, including references.
      (if (assq t '((u8) (bool) (i8)))
        (set! pc (store-le! (if (> pc limit) (grow 3) image) pc 0x07885f 3))
        (if (assq t '((u32) (i32) (f32)))
          (set! pc (store-le! (if (> pc limit) (grow 3) image) pc 0x07895f 3))
          (packed (lookup (width t) '((2 0x0789665f 4) (8 0x0789485f 4))))))))))
; Keep the signed displacement of the newest slot. Negate it only
; once, when patching the positive stack adjustment in the prologue.
(define env nil) (define frame-offset 0) (define result-type 'unit)
(define reserve (lambda (n)
  (set! frame-offset (- frame-offset (if (= n 8) 8 (* 8 (/ (+ n 7) 8)))))
  (if (< frame-offset -2147483647) (error "frame too large") frame-offset)))
; Short displacement and immediate forms sign-extend their last byte.
(define small (lambda (n) (if (number? n) (if (< n 0) #f (< n 128)) #f)))
; The accumulator form omits ModRM and takes just two opcode bytes
; before imm32. Other instructions keep their three-byte opcode.
(define immediate (lambda (short full n)
  (if (if (< n -128) #f (< n 128))
    (set! pc (store-le! (if (> pc limit) (grow 4) image) pc (+ short (* n 0x1000000)) 4))
    (if (< full 65536)
      (set! pc (store-le! (if (> pc limit) (grow 6) image) pc (+ full (* n 65536)) 6))
      (set! pc (store-le! (if (> pc limit) (grow 7) image) pc (+ full (* n 0x1000000)) 7))))))
; ModRM mod=10 selects disp32 instead of disp8.
(define offset (lambda (op n)
  (if (if (< n -128) #f (< n 128))
    (set! pc (store-le! (if (> pc limit) (grow 4) image) pc (+ op (* n 0x1000000)) 4))
    (set! pc (store-le! (if (> pc limit) (grow 7) image) pc
      (+ (+ op 0x400000) (* n 0x1000000)) 7)))))
(define offset2 (lambda (op n)
  (if (if (< n -128) #f (< n 128))
    (set! pc (store-le! (if (> pc limit) (grow 3) image) pc (+ op (* n 65536)) 3))
    (set! pc (store-le! (if (> pc limit) (grow 6) image) pc (+ (+ op 0x4000) (* n 65536)) 6)))))
(define lea-frame 0x458d48) ; LEA RAX,[RBP+disp]
; Zero short blocks directly. For 12 bytes, clear a word and its
; four-byte tail. A 16-byte block needs only the first vector store.
(define clear-ops '((4 0x0889c931 4) (8 0x088948c931 5) (12 0x084889088948c931 8)))
(define clear-block (lambda (n scalar)
  (if scalar (packed (cdr scalar))
    (if (short-block n)
      (begin (le 0x007f0ff3c0ef0f66 8) ; pxor xmm0,xmm0; movdqu [rax],xmm0
        (if (= n 16) nil (le (+ 0x407f0ff3 (* (- n 16) 0x100000000)) 5)))
      (begin (le 0xb9c031c78948 6) (dword n) (le 0xaaf3 2))))))
(define clear-slot (lambda (size off)
  (offset lea-frame off) (clear-block size (assq size clear-ops)) off))
(define cleared (lambda (size) (clear-slot size (reserve size))))
; A scalar binding or assignment leaves the slot value in RAX. Direct
; argument pushes preserve it. Invalidate at every branch target and
; loop head since another path may have skipped the assignment.
(define held #f) (define held-offset 0)
; Builtins take precedence even when a local has the same spelling.
; Only a binding with a builtin spelling can hide one from a fast
; value lookup. Switch to the filtered lookups on the first collision
; and keep them across scopes and modules. Never change env itself:
; assignment and address lookup still need the actual frame slot.
(define builtins '((true) (false) (unit)))
(define builtin-local #f)
; Cache checked names, not slots. Scan backwards so a local comparison
; against zero ends the scan without reloading the length each time.
(define simple-names (vector 1024))
(define simple-name (lambda (s i)
  (if (< i 0) nil
    (if (= (bytes-ref s i) 46) (fail "dotted local binding" s) (simple-name s (- i 1))))))
(define check-name (lambda (key s)
  (simple-name s (- (length s) 1))
  (if (assq key builtins)
    (begin
      (set! builtin-local #t)
      (set! push-args shadow-push-args)
      (set! identifier shadow-identifier)
      (set! field shadow-field)
      (set! local-condition shadow-local-condition)) nil)
  (vector-set! simple-names (symbol-slot key) key)))
(define local (lambda (key t off)
  (if (= key (vector-ref simple-names (symbol-slot key))) nil (check-name key (symbol->bytes key)))
  (set! env (cons (cons key (cons t off)) env))))
; Displaced scalar loads use RBP for a frame slot or RAX for a field.
(define load-at (lambda (base off op)
  (if op
    (begin
      (set! op (cdr op)) ; bits, length, ModRM place
      (if (if (< off -128) #f (< off 128))
        (set! pc (store-le! (if (> pc limit) (grow (+ 1 (car (cdr op)))) image) pc
          (+ (car op) (* (+ (+ base 64) (* 256 off)) (car (cdr (cdr op)))))
          (+ 1 (car (cdr op)))))
        (begin
          (set! pc (store-le! (if (> pc limit) (grow (car (cdr op))) image) pc
            (+ (car op) (* (+ base 128) (car (cdr (cdr op))))) (car (cdr op))))
          (set! pc (store-le! (if (> pc limit) (grow 4) image) pc off 4)))))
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
  (if (if (pair? t) (assq (car t) aggregates) #f)
    (if (if (= value 'len) (= (car t) 'array) #f)
      (begin (literal (third t)) (set! t 'len))
      (if (if (< off 0) (if (assq value '((index) (len))) (assq (car t) slices) #f) #f)
        (if (= value 'index) (set! t (capture t 0x4d8b48 0x558b48 off))
          (begin (offset 0x458b48 (+ off 8)) (set! t 'len)))
        (offset (if (> off 0) 0x458b48 lea-frame) off)))
    (if value
      (if (if (= pc held) (= held-offset off) #f) nil
        (if (= t 'u64) (offset 0x458b48 off) (load-at 5 off (assq t load-ops))))
      (offset lea-frame off))) t))
(define effective (lambda (t)
  (if (if (pair? t) (assq (car t) references) #f) (car (cdr t)) t)))
(define add-offset (lambda (n)
  (if (= n 0) nil
    (if (= n 1) ; inc rax
      (set! pc (store-le! (if (> pc limit) (grow 3) image) pc 0xc0ff48 3))
      (if (= n -1)
        (set! pc (store-le! (if (> pc limit) (grow 3) image) pc 0xc8ff48 3))
        (immediate 0xc08348 0x0548 n))))))
; inv belongs to the contract, not the record's runtime layout.
(define fields (lambda (t)
  (set! t (cdr (cdr (cdr t))))
  (if (if (pair? (car t)) (= (car (car t)) 'inv) (= (car t) 'inv)) (cdr t) t)))
; A field starting at or beyond every earlier end cannot overlap any
; of them. Explicit layouts can be out of order, so keep the intervals
; for the uncommon case where the new field starts below that mark.
(define check-overlap (lambda (f lo hi xs)
  (if (pair? xs)
    (if (if (< (car (car xs)) hi) (< lo (cdr (car xs))) #f)
      (fail "overlapping fields" f) (check-overlap f lo hi (cdr xs))) nil)))
(define explicit-record (lambda (t)
  (let ((size (width t)) (a (payload-align t)) (names nil) (ranges nil) (end 0))
    (if (null? (rest3 (third t))) nil (fail "bad layout" t))
    (if (if (> size 0) (if (<= size 65536) (= (% size a) 0) #f) #f) nil (fail "bad size" t))
    (each (lambda (f)
      (if (assq (car f) names) (fail "duplicate field" f) nil)
      (set! names (cons f names))
      (if (null? (rest3 f)) nil (fail "bad offset" f))
      (let ((ty (member-type t (second f))) (lo (third f)))
        (let ((b (record-align ty)) (hi (+ lo (width ty))))
          ; Reuse the owner-resolved type at every field access and constructor.
          (set-car! (cdr f) ty)
          (if (if (<= b a) (= (% lo b) 0) #f) nil (fail "bad alignment" f))
          (if (if (>= lo 0) (<= hi size) #f) nil (fail "field outside layout" f))
          (if (< lo end) (check-overlap f lo hi ranges) nil)
          (if (> hi end) (set! end hi) nil)
          (set! ranges (cons (cons lo hi) ranges))
          (set-cdr! (cdr f) lo)))) (fields t)))))
(define read-field (lambda (value ft off)
  (if (if (= ft 'u64) value #f)
    (if (= off 0)
      (set! pc (store-le! (if (> pc limit) (grow 3) image) pc 0x008b48 3))
      (offset 0x408b48 off))
    (if (if value (if (pair? ft) (not (assq (car ft) aggregates)) #t) #f)
      (if (= off 0) (scalar-load (assq ft load-ops)) (load-at 0 off (assq ft load-ops)))
      (if (if (= value 'index) (if (> off 0) (assq (car ft) slices) #f) #f)
        (set! ft (capture ft 0x488b48 0x508b48 off))
        (if (if (= value 'len) (assq (car ft) slices) #f)
          (begin (offset 0x408b48 (+ off 8)) (set! ft 'len)) (add-offset off))))) ft))
; Don't expose cache metadata in diagnostics for dotted expressions.
(define field-form (lambda (x)
  (if (= (car x) 'at) x (cons 'field (pair (second x) (third x))))))
; Only validated fields have a numeric tail. Inline types still have
; proper lists from read-s1 and must pass the bounds check here. A
; constructor passes the field declaration itself as its source form.
(define inline-field (lambda (t f x)
  (if (> (+ (second f) (width (car f))) (second (third t)))
    (fail "field beyond layout" (if (= f (cdr x)) x (field-form x)))
    (cons (car f) (second f)))))
(define checked-field (lambda (t f x) (if (number? (cdr f)) f (inline-field t f x))))
(define field-slot (lambda (value f) (read-field value (car f) (cdr f))))
(define find-field (lambda (t name x fs)
  (if (set! fs (assq name fs))
    (if (number? (cdr (cdr fs))) (cdr fs) (inline-field t (cdr fs) x))
    (fail "unbound name" name))))
(define field-at (lambda (x value t name)
  (if (if (pair? t) (= (car t) 'struct) #f)
    (field-slot value (find-field t name x (fields t)))
    (fail "field of non-struct" (field-form x)))))
; Fold an inline record's field displacement into its frame slot.
(define local-field (lambda (value off f) (slot value (car f) (+ off (cdr f)))))
; Pass the cached field alongside the local binding. A different
; referent can change both the type and the displacement, even for
; the same dotted spelling.
(define direct-field (lambda (x value entry p)
  (if (pair? entry)
    (if (if (pair? (car entry)) (assq (car (car entry)) references) #f)
      (begin
        (if (if (= pc held) (= held-offset (cdr entry)) #f) nil (offset 0x458b48 (cdr entry)))
        (if (if (pair? p) (= (car (cdr (car entry))) (car p)) #f)
          (read-field value (car (cdr p)) (cdr (cdr p)))
          (begin
            (set! entry (car (cdr (car entry))))
            (if (if (pair? entry) (= (car entry) 'struct) #f)
              (begin (set! p (find-field entry (car (cdr (cdr x))) x (fields entry)))
                (set-cdr! (cdr (cdr x)) (cons entry p))
                (read-field value (car p) (cdr p)))
              (fail "field of non-struct" (field-form x))))))
      (record-field x value (car entry) (cdr entry)))
    (field-at x value (effective (expr (car (cdr x)))) (third x)))))
(define field direct-field)
(define shadow-field (lambda (x value entry p)
  (direct-field x value (if (assq (car (cdr x)) builtins) #f entry) p)))
(define record-field (lambda (x value t off)
  (if (if (< off 0) (= (head t) 'struct) #f)
    (local-field value off (find-field t (car (cdr (cdr x))) x (fields t)))
    (field-at x value (slot #t t off) (third x)))))

; Seed all four indexes with empty chains for direct assq probes.
(define ops (vector 1024)) (define splits (vector 1024))
(define clear-tables (lambda (i)
  (if (< i 0) nil
    (begin
      (vector-set! splits i nil) (vector-set! ops i nil)
      (vector-set! exported i nil) (vector-set! public i nil)
      (clear-tables (- i 1))))))
(clear-tables 1023)
(define install (lambda (keys f) (each (lambda (key) (insert ops key f)) keys)))
; A sequence is unpacked into RAX=base and RDX=element count.
(define unpack (lambda (t)
  (if (if (pair? t) (= (car t) 'array) (= t 'array)) ; mov edx,count
    (set! pc (store-le! (if (> pc limit) (grow 5) image) pc
      (+ 0xba (* (car (cdr (cdr t))) 256)) 5))
    (if (if (pair? t) (assq (car t) slices) #f)
      (set! pc (store-le! (if (> pc limit) (grow 7) image) pc 0x008b4808508b48 7))
      (fail "not an array or slice" t)))
  (car (cdr t))))
; The final two stores and LEA have no internal branches. If a binding
; consumes this fresh descriptor immediately, save-block redirects
; both stores without copying it or changing the frame layout.
(define descriptor-start 0)
(define store-descriptor (lambda (off)
  (offset 0x458948 off) (offset 0x558948 (+ off 8))))
(define descriptor-at (lambda (elem off)
  (set! descriptor-start pc)
  (store-descriptor off) (offset lea-frame off)
  (set! value-end (- 0 pc)) (pair 'mut-slice elem)))
(define descriptor (lambda (elem) (descriptor-at elem (reserve 16))))
(define scale (lambda (short size)
  (if (= size 1) nil (immediate short (- short 0x200) size)))) ; IMUL r,r,imm8 or imm32
; Save length then base. Both must be captured before evaluating the index.
(define push-sequence (lambda (t)
  (if (if (pair? t) (assq (car t) slices) #f) ; push [rax+8]; push [rax]
    (set! pc (store-le! (if (> pc limit) (grow 5) image) pc 0x30ff0870ff 5))
    (if (if (if (pair? t) (= (car t) 'array) (= t 'array))
          (small (car (cdr (cdr t)))) #f)
      (set! pc (store-le! (if (> pc limit) (grow 3) image) pc
        (+ 0x50006a (* (car (cdr (cdr t))) 256)) 3)) ; push imm8; push rax
      (begin (unpack t)
        (set! pc (store-le! (if (> pc limit) (grow 2) image) pc 0x5052 2)))))
  (car (cdr t))))
; RAX=index, RCX=base. Use the recorded size of a laid-out struct
; directly. An inline struct may still need its layout computed.
(define indexed (lambda (t n)
  (set! n
    (if (if (pair? t) (= (car t) 'struct) #f)
      (if (if (pair? (set! n (car (cdr (cdr t))))) (= (car n) 'layout) #f)
        (car (cdr n)) (car (cdr (arrange t n))))
      (width t)))
  ; Fold legal scales into LEA, otherwise multiply and add.
  (if (assq n '((8) (4) (2)))
    (set! pc (store-le! (if (> pc limit) (grow 4) image) pc
      (if (= n 8) 0xc1048d48 (if (= n 4) 0x81048d48 0x41048d48)) 4))
    (if (= n 1) (set! pc (store-le! (if (> pc limit) (grow 3) image) pc 0xc80148 3))
      (if (if (< n 0) #f (< n 128))
        (set! pc (store-le! (if (> pc limit) (grow 7) image) pc
          (+ 0xc8014800c06b48 (* n 0x1000000)) 7))
        (begin (scale 0xc06b48 n) (le 0xc80148 3)))))))
; Locals and small literals (including scalar tags) need only RAX.
; Keep the binding so loading the index need not search the frame again.
; Comparisons can also use a numeric result directly as imm8.
; Spill the captured base and count before any general index expression.
(define index-int (lambda (n t) n))
(define index-operand (lambda (i b)
  (if (symbol? i)
    (if (set! b (assq i env)) b
      (if (assq i builtins) #f
        (named-value i #f index-int (assq i (vector-ref splits (symbol-slot i))))))
    (if (number? i) (if (< i 0) #f (if (< i 128) i #f)) #f))))
(define bounds-test "\x48\x39\xd0\x0f\x83\x00\x00\x00\x00")
; A scalar read can use [rcx+rax*width] after the bounds check. Keep
; address-taking, field selection and aggregate reads on the general path.
(define indexed-loads '((u8 0x0104b60f 4) (bool 0x0104b60f 4) (u16 0x4104b70f 4)
  (u32 0x81048b 3) (u64 0xc1048b48 4) (i64 0xc1048b48 4)))
(define read-indexed (lambda (t op)
  (if op
    (begin (set! op (cdr op))
      (set! pc (store-le! (if (> pc limit) (grow (car (cdr op))) image) pc
        (car op) (car (cdr op)))))
    (begin (indexed t #f) (load t))) t))
; A small index into a fixed array can fold the scale into a field
; displacement. Check against the same 32-bit count used by unpack.
; Keep unscaled byte accesses and dynamic indices on the guarded path.
(define scaled-index? (lambda (t i)
  (if (if (pair? t) (= (car t) 'array) #f)
    (if (if (< i (third t)) (< (third t) 4294967296) #f)
      (if (assq (second t) widths) (> (width (second t)) 1) #f) #f) #f)))
; Keep the full form for field diagnostics. Start with the base expression
; in t and replace it with the sequence type, then the element type.
(define indexed-place (lambda (x value t i operand)
  (set! t (if (if operand (symbol? t) #f) (identifier t 'index (assq t env)) (expr t)))
  (if (if (pair? t) (assq (car t) references) #f) (set! t (car (cdr t))) nil)
  (if (if (number? operand) (if (null? (rest3 x)) (scaled-index? t operand) #f) #f)
    (read-field value (second t) (* operand (width (second t))))
    (guarded-place x value t i operand))))
(define guarded-place (lambda (x value t i operand)
  (if operand
    (begin
      ; Capture the slice directly in RCX and RDX. Simple indices only use RAX.
      (if (if (pair? t) (= (car t) 'captured) #f) nil
        (if (if (pair? t) (assq (car t) slices) #f) ; mov rcx,[rax]; mov rdx,[rax+8]
          (set! pc (store-le! (if (> pc limit) (grow 7) image) pc 0x08508b48088b48 7))
          (begin (unpack t) ; mov rcx,rax
            (set! pc (store-le! (if (> pc limit) (grow 3) image) pc 0xc18948 3)))))
      ; A word index can use its slot directly. As in identifier, honor
      ; builtin spellings and reuse a live value in RAX.
      (if (pair? operand)
        (if (if (= (car (cdr operand)) 'u64)
              (if builtin-local (not (assq i builtins)) #t) #f)
          (if (if (= pc held) (= held-offset (cdr (cdr operand))) #f) nil
            (offset 0x458b48 (cdr (cdr operand))))
          (untag (identifier i 'u64 operand)))
        (literal operand)))
    (begin (push-sequence t) (spilled-as bounds-site 'u64 i) ; pop rcx; pop rdx
      (set! pc (store-le! (if (> pc limit) (grow 2) image) pc 0x5a59 2))))
  ; cmp rax,rdx and jae. The old JAE starts six bytes before its
  ; recorded end. The short form ends five bytes past the current PC.
  (if (if (if bounds-site (<= (- pc (car bounds-site)) 117) #f)
        (if (null? pending) #t (< (car pending) (car bounds-site))) #f)
    (set! pc (store-le! (if (> pc limit) (grow 5) image) pc
      (+ 0x73d03948 (* (- (car bounds-site) (+ pc 11)) 0x100000000)) 5))
    (begin
      (set! pc (bytes-copy! (if (> pc code-limit) (grow (length bounds-test)) image)
        pc bounds-test))
      (set! calls (cons pc (cons trap-target calls))) (set! bounds-site calls)))
  (set! t (car (cdr t)))
  (if (null? (cdr (cdr (cdr x))))
    (if value (read-indexed t (assq t indexed-loads)) (begin (indexed t #f) t))
    (begin (indexed t #f) (field-at x value t (car (cdr (cdr (cdr x)))))))))
; Each split bucket holds a chain of (symbol module tag base member . cache)
; entries. A collision no longer forces a new scan and two symbol reads.
; Tag is initially unknown (#f), then field, enum or a small immediate.
; The tail caches (record-type field-type . offset) or (enum-item . tag).
; A registered item wraps a declaration, so its identity can never match
; a record type, even when a local shadows the enum.
; The module marks an exact miss, not merely a spelling match. Address
; lookup may split the name first, without looking up a declaration.
(define split-member (lambda (s i)
  (if (= i 0) (fail "unknown declaration" s)
    (if (= (bytes-ref s i) 46)
      (cons #f (cons (read (bytes-slice s 0 i))
                     (cons (read (bytes-slice s (+ i 1) (length s))) nil)))
      (split-member s (- i 1))))))
(define new-field (lambda (x m s)
  (set! s (split-member s (- (length s) 1)))
  (vector-set! splits (symbol-slot x)
    (cons (cons x (cons m s)) (vector-ref splits (symbol-slot x)))) s))
(define enum-name (lambda (item) (if item (= (car (cdr item)) 'enum) #f)))
(define member-address (lambda (x b)
  (if (if b #f (enum-name (find-name (car (cdr x)) (symbol-slot (car (cdr x))))))
    (fail "not assignable" (cons 'tag (pair (second x) (third x))))
    (field x #f (if b (cdr b) #f) (cdr (cdr (cdr x)))))))
; A cached split proves the whole name contains a dot. Locals cannot,
; so probe only the base in that case. Still match the full spelling
; and look up the base anew in the current scope.
(define field-address (lambda (x p)
  (if p
    (begin (set! p (cdr (cdr p))) (member-address p (assq (car (cdr p)) env)))
    (local-address x (assq x env)))))
(define local-address (lambda (x b)
  (if b (slot #f (car (cdr b)) (cdr (cdr b)))
    (begin (set! b (new-field x #f (symbol->bytes x)))
      (member-address b (assq (car (cdr b)) env))))))
(define address (lambda (x)
  (if (symbol? x) (field-address x (assq x (vector-ref splits (symbol-slot x))))
    (if (= (car x) 'at)
      (indexed-place x #f (car (cdr x)) (car (cdr (cdr x)))
        (index-operand (car (cdr (cdr x))) #f))
      (fail "not assignable" x)))))
; Pass window operands as arguments instead of capturing the caller's
; locals in nested let frames. Preserve the order of emitted operations.
; Descriptor constructs a fresh type. A read-only view can reuse it.
(define view-type (lambda (base elem)
  (set! elem (descriptor elem))
  (if (if (pair? base) (= (car base) 'slice) (= base 'slice))
    (set-car! elem 'slice) nil) elem))
(define window-code (lambda (xs base elem)
  (spilled-as bounds-site 'u64 (car xs))
  (set! pc (store-le! (if (> pc limit) (grow 1) image) pc 0x50 1))
  (spilled-as bounds-site 'u64 (car (cdr xs)))
  ; mov rdx,rax; pop rcx; pop rax; pop rsi; sub rsi,rcx; jb trap
  ; cmp rsi,rdx; jb -11. CMP preserves the stack, and a taken JB
  ; keeps CF set for the first branch. Its end is five bytes back.
  (set! pc (bytes-copy! (grow 20) pc
    "\x48\x89\xc2\x59\x58\x5e\x48\x29\xce\x0f\x82\x00\x00\x00\x00\x48\x39\xd6\x72\xf5"))
  (set! calls (cons (- pc 5) (cons trap-target calls)))
  (scale 0xc96b48 (width elem))
  (set! pc (store-le! (if (> pc limit) (grow 3) image) pc 0xc80148 3))
  (view-type base elem)))
(define window-base (lambda (xs base) (window-code xs base (push-sequence base))))
(install '(window) (lambda (x)
  (window-base (cdr (cdr x)) (effective (expr (car (cdr x)))))))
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
(define view-as (lambda (elem base)
  (byte-count (unpack base))
  (element-count (width elem)) (view-type base elem)))
(install '(view-as) (lambda (x) (view-as (canonical (second x)) (expr (third x)))))
(define pointer (lambda (t) (if (slice? t) (le 0x008b48 3) nil) 'u64))
(define convert-block (lambda (t from)
  (if (assq t unions) (fail "enum mismatch" t) nil)
  (if (if (assq (car t) slices) (= (head from) 'array) #f) (descriptor (unpack from))
    (if (if (aggregate from) (= (width t) (width from)) #f) nil
      (fail "aggregate mismatch" t))) t))
; Identity needs no conversion except for bool: a loaded byte may still
; need normalization even when its declared type is bool.
(define convert (lambda (t from)
  (if (= t from) (if (= t 'bool) (truth from) t)
    (if (if (pair? t) (assq (car t) aggregates) #f)
      ; Both slice kinds already have the same two-word representation.
      (if (if (assq (car t) slices) (if (pair? from) (assq (car from) slices) #f) #f) t
        (convert-block t from))
      (begin (if (pair? from) (untag from) nil) (if (= t 'u64) t (cast t)))))))
; Remember two strings per bucket so colliding literals can share code
; without an unbounded chain. Always compare the full byte sequence.
(define strings (vector 8192))
(define emit-string (lambda (s key addr previous) (freeze)
  (vector-set! strings key (cons (cons s addr) previous))
  ; Reserve both descriptor words, the payload and its NUL together.
  (grow (+ 17 (length s)))
  (set! pc (store-le! image (store-le! image pc (+ addr 16) 8) (length s) 8))
  (set! pc (store-le! image (bytes-copy! image pc s) 0 1)) addr))
(define new-string (lambda (s key previous skip)
  (if (< skip 128)
    (set! pc (store-le! (if (> pc limit) (grow 2) image) pc (+ 0xeb (* 256 skip)) 2))
    (set! pc (store-le! (if (> pc limit) (grow 5) image) pc (+ 0xe9 (* 256 skip)) 5)))
  (emit-string s key (+ pc 0x400000) previous)))
(define intern-string (lambda (s key hits)
  (if (pair? hits)
    (if (bytes-eq? s (car (car hits))) (cdr (car hits))
      (if (if (cdr hits) (bytes-eq? s (car (cdr hits))) #f) (cdr (cdr hits))
        (new-string s key (car hits) (+ 17 (length s)))))
    (new-string s key #f (+ 17 (length s))))))
(define string-address (lambda (s n)
  (set! n (if (= n 0) 0 (% (+ (* n 131) (+ (bytes-ref s 0) (* 7 (bytes-ref s (- n 1))))) 8192)))
  (intern-string s n (vector-ref strings n))))
(define string-value (lambda (s) (literal (string-address s (length s))) '(slice u8)))
(define write-value (lambda (t x site)
  (set! pc (store-le! (if (> pc limit) (grow 1) image) pc 0x50 1))
  (set! bounds-site #f) (typed t x) (set! bounds-site site) (store t)))
(define fill-array (lambda (xs elem at left)
  (if (null? xs) nil
    (begin (if (= left 0) (error "array initializer too long") nil)
      (offset lea-frame at) (write-value elem (car xs) bounds-site)
      (fill-array (cdr xs) elem (+ at (width elem)) (- left 1))))))
(define typed (lambda (t x)
  ; A word target needs only enum extraction, never a narrowing cast.
  (if (= t 'u64)
    (begin
      (set! x (if (pair? x) (dispatch x (assq (car x) (vector-ref ops (symbol-slot (car x)))))
        (if (symbol? x) (identifier x t (assq x env))
          (if (number? x) (literal x) (string-value x)))))
      (if (if (pair? x) (= (car x) 'enum) #f) (load (third x)) nil) t)
    (if (if (if (pair? t) (= (car t) 'array) #f)
          (assq (head x) '((array) (values) (zeros) (zeros32))) #f)
      (array-init t x (cleared (width t)))
      (if (pair? x) (convert t (dispatch x (assq (car x) (vector-ref ops (symbol-slot (car x))))))
        (if (symbol? x) (convert t (identifier x t (assq x env)))
          (if (if (number? x) (small-int t x) #f) (begin (literal x) t) (convert t (expr x)))))))))
; Keep the array temporary out of the common typed expression path.
(define array-init (lambda (t x off)
  (if (assq (car x) '((array) (values))) (fill-array (cdr x) (second t) off (third t)) nil)
  (offset lea-frame off) t))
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
    (offset lea-frame off) (byte 0x50) (literal (car v)) (store (third t))
    (if (null? xs) nil
      (let ((ty (member-type t (second v))))
        (offset lea-frame (+ off (second (lookup t unions)))) (byte 0x50)
        (let ((from (spilled (car xs))))
          (if (payload-type ty from (car xs)) (store (convert ty from)) (fail "variant type" ty)))))
    (offset lea-frame off) t)))
(define tag-value (lambda (x)
  (if (null? (rest2 x)) (load (third (expr (second x))))
    (let ((t (canonical (second x))))
      (make-variant t (lookup (third x) (rest3 t)) (rest3 x))))))
(define flag (lambda (cc)
  (set! pc (store-le! (if (> pc limit) (grow 6) image) pc (+ 0xc0b60fc0000f (* cc 256)) 6))
  (set! value-end pc) 'bool))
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
; Put the common false exit first. Each signedness has two
; little-endian Jcc opcodes (false, true), then the SETcc byte.
(define comparisons
 '((== (0x850f 0x840f 0x94) (0x850f 0x840f 0x94))
   (!= (0x840f 0x850f 0x95) (0x840f 0x850f 0x95))
   (<  (0x830f 0x820f 0x92) (0x8d0f 0x8c0f 0x9c))
   (<= (0x870f 0x860f 0x96) (0x8f0f 0x8e0f 0x9e))
   (>  (0x860f 0x870f 0x97) (0x8e0f 0x8f0f 0x9f))
   (>= (0x820f 0x830f 0x93) (0x8c0f 0x8d0f 0x9d))))
(define divide (lambda (op t)
  (le 0xc98548 3) (guard 0x84)
  (if (signed t)
    (begin ; INT64_MIN / -1 cannot be represented by idiv.
      (le 0xfff98348 4)
      (let ((ok (jump 0x850f 6))) (le 0xdaf748c28948 6) (guard 0x80) (rel ok))
      (le 0xf9f7489948 5))
    (le 0xf1f748d231 5))
  (if (= op '%) (le 0xd08948 3) nil)))
(define arithmetic (lambda (op t a)
  (if a
    (begin (set! a (cdr a))
      (set! pc (store-le! (if (> pc limit) (grow (car (cdr a))) image) pc
        (car a) (car (cdr a)))))
    (if (assq op '((/) (%))) (divide op t)
      (begin
        ; Compare RCX with the bit width before shifting by CL.
        (set! pc (store-le! (if (> pc limit) (grow 4) image) pc
          (+ 0xf98348 (* (width t) 0x8000000)) 4))
        (guard 0x83)
        (set! pc (store-le! (if (> pc limit) (grow 3) image) pc
          (if (= op '<<) 0xe0d348 (if (signed t) 0xf8d348 0xe8d348)) 3)))))
  (if (= t 'u64) t (cast t))))
(define untag (lambda (t)
  (if (if (pair? t) (= (car t) 'enum) #f) (load (car (cdr (cdr t)))) t)))
; Arithmetic, comparisons and casts consume the tag of an enum. Lower
; the operand and extract that tag together, keeping the left type.
(define scalar (lambda (x)
  (set! x (if (pair? x) (dispatch x (assq (car x) (vector-ref ops (symbol-slot (car x)))))
    (if (symbol? x) (identifier x #f (assq x env))
      (if (number? x) (literal x) (string-value x)))))
  (if (if (pair? x) (= (car x) 'enum) #f) (load (car (cdr (cdr x)))) x)))
(define word? (lambda (t)
  (if (= t 'u64) #t
    (if (pair? t) (assq (car t) references)
      (assq t '((i64) (linux) (literal)))))))
; Small literals fit every integer type. Named constants keep their type:
; e.g. a literal on the left still needs the RHS width and signedness.
(define small-int (lambda (t x)
  (if (if (number? x) (if (< x 0) #f (< x 128)) #f) (if (= t 'bool) #f (assq t widths)) #f)))
(define push-small (lambda (n t)
  (set! pc (store-le! (if (> pc limit) (grow 2) image) pc (+ 0x6a (* n 256)) 2))
  (if (= held (- pc 2)) (set! held pc) nil) t))
(define push-int (lambda (n)
  (set! pc (store-le! (if (> pc limit) (grow 5) image) pc (+ 0x68 (* n 256)) 5))
  (if (= held (- pc 5)) (set! held pc) nil)))
; Cache a unit variant as (value . type) only when it fits the
; immediate form. All other tags still need the full constructor.
(define tag-int (lambda (t n) (if (small-int t n) (cons n t) 'enum)))
(define tag-operand (lambda (m t)
  (if (assq t unions) 'enum
    (begin (set! t (cdr (cdr t))) ; tag type followed by variants
      (tag-int (car t) (car (lookup (car (cdr (cdr m))) (cdr t))))))))
; Resolve the base again after a module change. When it names the
; very same enum item, reuse the tag instead of rescanning variants.
; Primitive types still take precedence in canonical.
(define classify (lambda (m item cache)
  (if (enum-name item)
    (if (if (pair? cache) (= item (car cache)) #f) (cdr cache)
      (begin
        (set! cache (tag-operand m
          (if (if (assq (car (cdr m)) widths) #t (= (car (cdr m)) 'bytes))
            (canonical (car (cdr m))) (cdr item))))
        (set-cdr! (cdr (cdr m)) (cons item cache)) cache))
    'field)))
(define projection (lambda (m t emit)
  (if (car m) nil
    (set-car! m (classify m
      (find-name (car (cdr m)) (symbol-slot (car (cdr m)))) (cdr (cdr (cdr m))))))
  (if emit (if (pair? (car m)) (emit (car (car m)) (cdr (car m))) #f)
    (if (= (car m) 'field) (field m (if t t #t) #f #f)
      (if (if t (if (pair? (car m)) (not (aggregate t)) #f) #f)
        (begin (literal (car (car m))) (cdr (car m)))
        (tag-value (cons 'tag (pair (second m) (third m)))))))))
(define emit-constant (lambda (d emit)
  (if (= (car d) 'const)
    (begin (set! d (cdr (cdr d)))
      (if (small-int (car d) (car (cdr d))) (emit (car (cdr d)) (car d)) #f)) #f)))
; Emit is an optional immediate consumer. A failed probe returns #f;
; with no consumer, produce the expression value instead.
(define resolve-projection (lambda (x t emit s item)
  (if item (if emit (emit-constant (cdr item) emit) (constant item))
    (if (if (pair? s) #f (= (bytes-ref s 0) 64)) #f
      (begin
        (if (pair? s)
          (begin (set-car! (cdr s) active) (set! s (cdr (cdr s))) (set-car! s #f))
          (set! s (new-field x active s)))
        (if (set! x (assq (car (cdr s)) env))
          (if emit #f (field s (if t t #t) (cdr x) (cdr (cdr (cdr s)))))
          (projection s t emit)))))))
(define cold-name (lambda (x t emit s)
  (if (if emit #f (= (bytes-ref s 0) 64)) (wide (wide-value s))
    (resolve-projection x t emit s (find-name x (symbol-slot x))))))
; Handle local bases and cached immediates at the lookup site. The
; base must be checked in the current scope before using a cached tag.
(define named-value (lambda (x t emit p)
  (if (pair? p)
    (if (= active (car (cdr p)))
      (begin (set! p (cdr (cdr p)))
        (if (set! x (assq (car (cdr p)) env))
          (if emit #f (field p (if t t #t) (cdr x) (cdr (cdr (cdr p)))))
          (if (if emit (pair? (car p)) #f) (emit (car (car p)) (cdr (car p)))
            (projection p t emit))))
      (resolve-projection x t emit p (find-name x (symbol-slot x))))
    (cold-name x t emit (symbol->bytes x)))))
; Consume word locals in place for comparisons or as RCX operands.
; Every other right operand goes through normal expression lowering.
(define named-operand (lambda (x b emit)
  (if (assq x builtins) (emit (if (= x 'true) 1 0) (if (= x 'unit) 'unit 'bool))
    (if b
      (begin (set! b (cdr b))
        (if (if (= (car b) 'u64) #t (word? (car b)))
          (begin (offset (if (= emit compare-int) 0x453b48 0x4d8b48) (cdr b)) (car b)) #f))
      (named-value x #f emit (assq x (vector-ref splits (symbol-slot x))))))))
(define simple-operand (lambda (x emit)
  (if (symbol? x) (named-operand x (assq x env) emit)
    (if (if (number? x) (if (< x 0) #f (< x 2147483648)) #f) (emit x 'literal) #f))))
; Complex RHS evaluation can clobber every scratch register. Recover the
; saved left in RCX for symmetric arithmetic, or compare RCX against RAX.
(define literal-rhs (lambda (n t) ; mov ecx,imm32
  (set! pc (store-le! (if (> pc limit) (grow 5) image) pc (+ 0xb9 (* n 256)) 5)) t))
; A missing arithmetic operator denotes a comparison. Only complex
; operands need a restore. Combine POP RCX with the reversed CMP.
(define rhs (lambda (a b t op)
  (if (= t 'zero) (test a)
    (begin
      (if t nil
        (begin
          (set! pc (store-le! (if (> pc limit) (grow 1) image) pc 0x50 1))
          ; Evaluate the scalar with its own guard site while RAX is saved.
          (set! t (unspill bounds-site (begin (set! bounds-site #f) (scalar b))))
          (if op
            (if (assq op '((+) (*) (&) (|) (^)))
              (set! pc (store-le! (if (> pc limit) (grow 1) image) pc 0x59 1))
              (set! pc (store-le! (if (> pc limit) (grow 4) image) pc 0x58c18948 4)))
            ; pop rcx; cmp rcx,rax
            (set! pc (store-le! (if (> pc limit) (grow 4) image) pc 0xc1394859 4)))))
      (if (= a 'literal) t a)))))
(define compare-int (lambda (n t)
  (if (if (= n 0) (not (signed t)) #f) 'zero
    (begin (immediate 0xf88348 0x3d48 n) t)))) ; cmp rax,imm8 or imm32
; A literal RHS keeps the left type. Use TEST for zero and CMP for
; other encodable literals without another pass through rhs.
(define cmp (lambda (op t b)
  (if (assq
        (if (= b 0)
          (if (= t 'u64)
            (begin (set! pc (store-le! (if (> pc limit) (grow 3) image) pc 0xc08548 3)) t)
            (test t))
          (if (if (number? b) (if (< b 0) #f (< b 2147483648)) #f)
            (begin (immediate 0xf88348 0x3d48 b) t)
            (rhs t b (if (symbol? b) (named-operand b (assq b env) compare-int) #f) #f)))
        signed-types)
    (car (cdr (cdr op))) (car (cdr op)))))
(define fold-list (lambda (k acc args fuel)
  (if (null? args) acc
    (if (= fuel 0) (error "fold too deep")
      (fold-list k (cons k (pair acc (car args))) (cdr args) (- fuel 1))))))
(define fold-form (lambda (x)
  (if (null? (cdr (cdr (cdr x)))) x (fold-list (car x) (car (cdr x)) (cdr (cdr x)) 256))))
; Walk each chain in source order. Collect the exits in the same
; left-associated pairs as a binary fold, without allocating syntax per
; operand. Check the fold limit before lowering even the first operand.
(define check-depth (lambda (xs fuel)
  (if (null? xs) nil
    (if (= fuel 0) (error "fold too deep") (check-depth (cdr xs) (- fuel 1))))))
; AND shares false exits, OR true exits. Pair shared fixups for rel;
; patch other short-circuit exits just past the RHS.
(define branch-list (lambda (exits xs yes skip)
  (if (null? (cdr xs))
    (if (= yes 'value) (logical (car xs) skip exits)
      (if (= yes skip) (cons exits (branch-on (car xs) yes #f))
        (begin (set! xs (branch-on (car xs) yes #f)) (rel exits) xs)))
    (branch-list (cons exits (branch-on (car xs) skip #f)) (cdr xs) yes skip))))
(define short-circuit (lambda (xs yes skip)
  (if (null? (cdr (cdr xs))) nil (check-depth (cdr (cdr xs)) 255))
  (branch-list (branch-on (car xs) skip #f) (cdr xs) yes skip)))
; Emit TEST and the reserved Jcc together for an ordinary value. Match
; the register width in test. Only the 32-bit form fits one store.
; Keep the end PC for branch relaxation.
(define branch-test (lambda (yes t)
  (if (assq t load-ops)
    (set! pc (store-le! (if (> pc limit) (grow 8) image) pc (if yes 0x850fc085 0x840fc085) 8))
    (set! pc (bytes-copy! (if (> pc code-limit) (grow 9) image) pc
      (if yes
        "\x48\x85\xc0\x0f\x85\x00\x00\x00\x00"
        "\x48\x85\xc0\x0f\x84\x00\x00\x00\x00"))))
  (set! pending (cons pc pending))))
; Use the spare cc slot for the comparison entry, then the row for
; its signedness. The same row supplies both Jcc polarities and SETcc.
(define branch-on (lambda (x yes cc)
  (if (pair? x)
    (if (set! cc (assq (car x) comparisons))
      (begin
        (set! cc
          (if (null? (cdr (cdr (cdr x))))
            (if (symbol? (car (cdr x)))
              (local-condition cc (car (cdr x)) (car (cdr (cdr x))) (assq (car (cdr x)) env))
              (cmp cc (scalar (car (cdr x))) (car (cdr (cdr x)))))
            (fail "bad comparison arity" x)))
        (if (= yes 'value) (flag (third cc))
          (begin
            ; Emit both opcode bytes and the reserved rel32 at once.
            (set! pc (store-le! (if (> pc limit) (grow 6) image) pc
              (if yes (car (cdr cc)) (car cc)) 6))
            (set! pending (cons pc pending)))))
      (if (= (car x) 'not)
        (if (null? (cdr (cdr x))) (branch-on (car (cdr x)) (not yes) #f) (fail "bad not arity" x))
        (if (= (car x) 'and) (short-circuit (cdr x) yes #f)
          (if (= (car x) 'or) (short-circuit (cdr x) yes #t)
            ; A direct bool call leaves ZF set exactly when it returns
            ; false. Builtin expressions do not follow the call ABI.
            (if (set! cc (assq (car x) (vector-ref ops (symbol-slot (car x)))))
              (branch-test yes ((cdr cc) x))
              (if (= (set! cc (dispatch x #f)) 'bool)
                (jump (if yes 0x850f 0x840f) 6)
                (branch-test yes cc)))))))
    (if (symbol? x) (test-name x (assq x env) yes) (branch-test yes (expr x))))))
; Compare frame scalars in place. The sign-extended imm8 has the
; same value for either signedness, so the left type still selects CC.
(define compare-local (lambda (op t off b n)
  (if (number? n)
    (if (if (= pc held) (= held-offset off) #f) (cmp op t n)
      (begin
        (if (if (= t 'u64) #t (word? t)) (offset 0x7d8348 off)
          (if (assq t '((u8) (i8) (bool))) (offset2 0x7d80 off) (offset2 0x7d83 off)))
        (set! pc (store-le! (if (> pc limit) (grow 1) image) pc n 1))
        (if (assq t signed-types) (third op) (car (cdr op)))))
    ; A wider literal or builtin still needs cmp. For another name,
    ; reuse the binding or failed immediate probe. Complex expressions
    ; reach rhs with no binding and use a spill as usual.
    (begin
      (if (= t 'u64)
        (if (if (= pc held) (= held-offset off) #f) nil (offset 0x458b48 off))
        (slot #t t off))
      (if (if (number? b) #t (assq b builtins)) (cmp op t b)
        (if (assq (rhs t b (if n (named-operand b n compare-int) #f) #f) signed-types)
          (car (cdr (cdr op))) (car (cdr op))))))))
(define direct-local-condition (lambda (op a b entry)
  (if entry
    (begin (set! entry (cdr entry))
      (if (if (pair? (car entry)) (assq (car (car entry)) references)
            (assq (car entry) '((u64) (u8) (bool) (u32) (i8) (i32) (i64) (literal) (linux))))
        (compare-local op (car entry) (cdr entry) b
          (if (number? b) (if (if (< b 0) #f (< b 128)) b #f) (index-operand b #f)))
        (cmp op (untag (slot #t (car entry) (cdr entry))) b)))
    (cmp op (scalar a) b))))
(define local-condition direct-local-condition)
(define shadow-local-condition (lambda (op a b entry)
  (direct-local-condition op a b (if (assq a builtins) #f entry))))
; A bool occupies one byte even when its frame slot is a full word.
; Compare that byte with zero, not one. Loads may see any nonzero value.
(define test-name (lambda (x binding yes)
  (if (if binding
        (if (= (car (cdr binding)) 'bool) (if builtin-local (not (assq x builtins)) #t) #f) #f)
    (if (if (= pc held) (= held-offset (cdr (cdr binding))) #f) (branch-test yes 'bool)
      (begin (offset2 0x7d80 (cdr (cdr binding)))
        ; Include the comparison's zero immediate before Jcc.
        (set! pc (store-le! (if (> pc limit) (grow 7) image) pc (if yes 0x850f00 0x840f00) 7))
        (set! pending (cons pc pending))))
    (branch-test yes (identifier x #f binding)))))
; In value position materialize only the selected result. The short
; circuit skips the RHS entirely, including any side effects.
(define logical (lambda (x skip end)
  (truth (expr x))
  ; Skip xor eax,eax and optional mov al,1.
  (set! pc (store-le! (if (> pc limit) (grow 2) image) pc (if skip 0x04eb 0x02eb) 2))
  (rel end) (literal (if skip 1 0)) (set! value-end pc) 'bool))
(install '(and or) (lambda (x) (short-circuit (cdr x) 'value (= (car x) 'or))))

; Stack ABI: source-order pushes; aggregate results use a final hidden
; caller-owned destination. Callees may recurse or reference later modules.
; Resolve all signatures in their declaring modules before lowering calls.
; The source-order parameter list already has the right shadowing order
; for assq. Canonicalize from the front, assigning frame slots on return.
(define param-types (lambda (xs base)
  (if (null? xs) base
    (begin
      (set-car! (cdr (car xs)) (canonical (car (cdr (car xs)))))
      (if (null? (cdr xs)) nil (set! base (param-types (cdr xs) base)))
      (set-cdr! (cdr (car xs)) base) (+ base 8)))))
; Replace fn with the argument byte count, including the hidden pointer.
; Resolve every signature before emitting the first function.
(define signatures (lambda (xs)
  (if (pair? xs)
    (begin
      (set! active (car (car xs)))
      (if (pair? signature-owners)
        (let ((owner (assq (cdr (car xs)) signature-owners)))
          (if owner (set! active (cdr owner)) nil)) nil)
      (set-car! (cdr (car xs)) (signature-size (cdr (cdr (cdr (car xs))))))
      (signatures (cdr xs))) nil)))
(define signature-size (lambda (sig)
  (set-car! (cdr sig) (canonical (car (cdr sig))))
  (if (if (pair? (car sig)) (= (car (car sig)) 'params) (= (car sig) 'params))
    (error "write ((name T) ...) or ()") nil)
  (- (param-types (car sig) (if (aggregate (car (cdr sig))) 24 16)) 16)))
; Every scalar slot is a word. For identical narrow types, the callee
; reads and extends just the declared bytes. Bool still needs conversion
; to 0 or 1. Only parameters hold aggregate pointers; locals are inline.
(define arg-slot (lambda (t from off)
  (if (if (= t 'u64) (if (= from 'u64) #t (word? from))
        (if (pair? t)
          (if (assq (car t) references)
            (if (pair? from) (assq (car from) references) (word? from))
            (if (< off 1) #f
              (if (= t from) #t
                (if (assq (car t) slices) (if (pair? from) (assq (car from) slices) #f) #f))))
          (if (= t from) (not (= t 'bool)) (if (word? t) (word? from) #f))))
    (if (= held pc)
      (begin
        (if (= off held-offset)
          (set! pc (store-le! (if (> pc limit) (grow 1) image) pc 0x50 1))
          (offset2 0x75ff off))
        (set! held pc))
      ; Most arguments push a frame word directly. Encode FF /6 with
      ; disp8 here, without another call through offset2.
      (if (if (< off -128) #f (< off 128))
        (set! pc (store-le! (if (> pc limit) (grow 3) image) pc (+ 0x75ff (* off 65536)) 3))
        (set! pc (store-le! (if (> pc limit) (grow 6) image) pc (+ 0xb5ff (* off 65536)) 6))))
    (begin (convert t (slot #t from off))
      (set! pc (store-le! (if (> pc limit) (grow 1) image) pc 0x50 1))))))
; Applications need normal lowering, not a probe for an immediate.
(define other-arg (lambda (t x site)
  (if (if (pair? x) #f
        (if (number? x)
          (if (if (if (< x 0) #f (< x 128))
                (if (= t 'u64) #t (if (= t 'bool) #f (assq t widths))) #f)
            (begin (set! pc (store-le! (if (> pc limit) (grow 2) image) pc (+ 0x6a (* x 256)) 2))
              (if (= held (- pc 2)) (set! held pc) nil) #t)
            (if (if (if (< x 0) #f (< x 2147483648)) (if (= t 'u64) #t (fits-literal t x)) #f)
              (begin (push-int x) #t) #f))
          (if (symbol? x)
            (if (assq x builtins) (if (assq t widths) (push-small (if (= x 'true) 1 0) t) #f)
              (if (if (pair? t) (assq (car t) references)
                    (assq t '((u64) (u8) (u16) (u32) (i8) (i16) (i32) (i64) (linux) (literal))))
                (named-value x #f push-small (assq x (vector-ref splits (symbol-slot x)))) #f))
            (if (if (bytes? x) (if (pair? t) (assq (car t) slices) #f) #f)
              (begin (push-int (string-address x (length x))) #t) #f))))
    nil
    (begin (set! bounds-site #f) (typed t x) (set! bounds-site site)
      (set! pc (store-le! (if (> pc limit) (grow 1) image) pc 0x50 1))))))
; Dispatch handles empty argument lists. Consume one actual per
; iteration, checking the formals before and after the last push.
; Pass the next symbol's binding directly. Even when a local has
; the same name, a builtin takes precedence over the frame slot.
(define direct-push-args (lambda (params xs b)
  (if (pair? params)
    (begin
      (if b
        (arg-slot (car (cdr (car params))) (car (cdr b)) (cdr (cdr b)))
        (other-arg (car (cdr (car params))) (car xs) bounds-site))
      (if (null? (cdr xs))
        (if (pair? (cdr params)) (error "missing argument") nil)
        (push-args (cdr params) (cdr xs)
          (if (symbol? (car (cdr xs))) (assq (car (cdr xs)) env) #f))))
    (error "too many arguments"))))
(define push-args direct-push-args)
(define shadow-push-args (lambda (params xs b)
  (direct-push-args params xs (if (assq (car xs) builtins) #f b))))
(define init-field (lambda (f x base)
  (offset lea-frame (+ base (cdr f))) (write-value (car f) x bounds-site)))
(define init-fields (lambda (t fields xs base)
  (if (null? fields) (if (null? xs) nil (error "too many fields"))
    (begin
      (if (null? xs) (error "missing field") nil)
      (init-field (checked-field t (cdr (car fields)) (car fields)) (car xs) base)
      (init-fields t (cdr fields) (cdr xs) base)))))
(define construct-at (lambda (t xs off)
  (init-fields t (fields t) xs off) (offset lea-frame off) t))
(define construct (lambda (t xs) (construct-at t xs (cleared (width t)))))
(define construct-value (lambda (x item)
  (if item
    (if (= (car (cdr item)) 'struct) (construct (cdr item) (cdr x))
      (if (= (car (cdr item)) 'enum) (tag-value (cons 'tag (cons (cdr item) x)))
        (if (= (car (cdr item)) 'extern-adapter) (fail "extern calls require Direct" (third item))
          (fail "expected function" (third item)))))
    (begin (set! item (constructor (car x) unions #f)) (make-variant (car item) (cdr item) (cdr x))))))
(define restore-constant (lambda (m bindings t) (set! active m) (set! env bindings) t))
(define constant (lambda (item)
  (if (= (car (cdr item)) 'const)
    (restore-constant active env
      (begin (set! active (car item)) (set! env nil) (set! item (cdr (cdr (cdr item))))
        (typed (canonical (car item)) (car (cdr item)))))
    (fail "expected constant" (third item)))))
(define direct-identifier (lambda (x t b)
  (if (pair? b)
    (if (= (car (cdr b)) 'u64)
      ; Identifier always requests a value, never the slot address.
      (begin
        (set! b (cdr (cdr b)))
        (if (if (= pc held) (= held-offset b) #f) nil
          (if (if (< b -128) #f (< b 128))
            (set! pc (store-le! (if (> pc limit) (grow 4) image) pc
              (+ 0x458b48 (* b 0x1000000)) 4))
            (set! pc (store-le! (if (> pc limit) (grow 7) image) pc
              (+ 0x858b48 (* b 0x1000000)) 7)))) 'u64)
      (slot (if t t #t) (car (cdr b)) (cdr (cdr b))))
    (if (assq x builtins)
      (begin (literal (if (= x 'true) 1 0)) (set! value-end pc) (if (= x 'unit) 'unit 'bool))
      (named-value x t #f (assq x (vector-ref splits (symbol-slot x))))))))

(define identifier direct-identifier)
(define shadow-identifier (lambda (x t b)
  (direct-identifier x t (if (assq x builtins) #f b))))

; Raw syscall convention: pop operands into rdi,rsi,rdx,r10,r8,r9.
; The two-argument I/O forms take their byte count from a slice or array.
(define syscalls '((read 0 3) (write 1 3) (openat 257 4) (close 3 1)
  (mmap 9 6) (munmap 11 2) (clock_gettime 228 2) (exit_group 231 1) (exit-group 231 1)))
; mov eax,nr and syscall
(define sys (lambda (nr) (le (+ 0x050f00000000b8 (* nr 256)) 7)))
(define sys-args (lambda (xs regs)
  (if (null? xs) nil
    (begin (pointer (spilled (car xs))) (byte 0x50)
      (sys-args (cdr xs) (cdr regs)) (copy-code (car regs))))))
(define mapping (lambda (size)
  (expr size)
  ; Anonymous private mapping. Pass length in RSI and request read/write.
  (copy-code
    "\x48\x89\xc6\x31\xff\xba\x03\x00\x00\x00\x41\xba\x22\x00\x00\x00\x49\xc7\xc0\xff\xff\xff\xff\x45\x31\xc9")
  (sys 9)
  ; Keep the length on success or return an empty descriptor on error.
  (copy-code "\x48\x89\xf2\x48\x85\xc0\x79\x04\x31\xc0\x31\xd2")
  (descriptor 'u8)))
(define syscall (lambda (op args n nr arity)
  (if (= n arity)
    (begin (sys-args args '("\x5f" "\x5e" "\x5a" "\x41\x5a" "\x41\x58" "\x41\x59")) (sys nr) 'i64)
    (if (if (= n 2) (assq op '((read) (write))) #f)
      (begin (expr (car args)) (byte 0x50) (byte-count (unpack (spilled (second args))))
        (le 0x5fc68948 4) (sys nr) 'i64)
      (if (if (= op 'mmap) (assq n '((1) (2))) #f) (mapping (last args))
        (if (if (= n 1) (= op 'munmap) #f)
          (begin (byte-count (unpack (expr (car args)))) (le 0xd68948c78948 6) (sys nr) 'i64)
          (fail "wrong syscall arity" op)))))))
(each (lambda (p) (install (cons (car p) nil) (lambda (x)
  (syscall (car x) (cdr x) (count (cdr x)) (second p) (third p))))) syscalls)
; Like the named calls, raw calls require a fixed number of operands.
; Direct checks the syscall capability against the module's ABI axiom.
(each (lambda (p) (install (cons (car p) nil) (lambda (x)
  (let ((nr (second x)) (args (cdr (cdr x))))
    (if (if (number? nr) (if (< nr 0) #f (<= nr 0xffffffff)) #f)
      (syscall (car x) args (count args) nr (second p))
      (fail "expected literal syscall number" (car x)))))))
  '((syscall1 1) (syscall2 2) (syscall3 3) (syscall4 4) (syscall5 5) (syscall6 6)))
(install '(argv) (lambda (x)
  (expr (second x))
  (le 0x073b49 3) (guard 0x83) ; argc at [r15]
  ; Load argv[index] and count bytes before the first NUL.
  (copy-code "\x49\x8b\x44\xc7\x08\x48\xc7\xc2\xff\xff\xff\xff\x48\xff\xc2\x80\x3c\x10\x00\x75\xf7")
  (descriptor 'u8)))

; Reuse field offsets and array scales for arithmetic immediates.
(define immediate-ops '((+) (-) (*) (& 0xe08348 0x2548) (| 0xc88348 0x0d48) (^ 0xf08348 0x3548)))
; Only a whole word can be read from the frame without extension.
; The left operand has already run, so the read observes its effects.
(define frame-math (lambda (op t b entry binding)
  (if (if binding
        (if (if builtin-local (assq b builtins) #f) #f
          (if (= (car (cdr binding)) 'u64) #t (word? (car (cdr binding))))) #f)
    (begin
      (set! binding (cdr binding))
      (if (= op '*) (load-at 5 (cdr binding) '(* 0xaf0f48 4 0x1000000))
        (offset (car (cdr (cdr (cdr entry)))) (cdr binding)))
      (if (= t 'u64) t (cast (if (= t 'literal) (car binding) t))))
    (arithmetic op (rhs t b (named-operand b binding literal-rhs) op) entry))))
(define math (lambda (op t b entry)
  ; A sign-extended arithmetic immediate must stay nonnegative.
  (if (if (number? b)
        (if (< b 0) #f (if (< b 2147483648) (set! entry (assq op immediate-ops)) #f)) #f)
    (if (null? (cdr entry))
      (begin
        (if (= op '*) (scale 0xc06b48 b) (add-offset (if (= op '+) b (- 0 b))))
        (if (= t 'u64) t (cast t)))
      ; The bitwise operators preserve extension when the immediate
      ; fits. A signed mask must not set the sign bit.
      (begin (immediate (second entry) (third entry) b)
        (if (fits-literal t b) t (cast t))))
    ; Use SHL/SAR/SHR imm8 only when the literal is within the operand width.
    (if (if (assq op '((<<) (>>))) (if (small b) (< b (* 8 (width t))) #f) #f)
      (begin
        (set! pc (store-le! (if (> pc limit) (grow 4) image) pc
          (+ (if (= op '<<) 0xe0c148 (if (signed t) 0xf8c148 0xe8c148)) (* b 0x1000000)) 4))
        ; Right shifts preserve extension. A bool still needs normalization.
        (if (if (= op '>>) (not (= t 'bool)) (= t 'u64)) t (cast t)))
      (begin (set! entry (assq op math-ops))
        (if (if entry (symbol? b) #f) (frame-math op t b entry (assq b env))
          (arithmetic op (rhs t b (simple-operand b literal-rhs) op) entry)))))))
(install '(+ - * / % & | ^ << >>) (lambda (x)
  (if (null? (cdr (cdr (cdr x)))) nil
    (if (assq (car x) '((+) (*) (&) (|) (^))) (set! x (fold-form x)) (fail "invalid binary arity" x)))
  (math (car x) (scalar (car (cdr x))) (car (cdr (cdr x))) #f)))
(install '(== != < <= > >=) (lambda (x) (branch-on x 'value #f)))
(install '(not) (lambda (x)
  (if (null? (rest2 x)) nil (fail "bad not arity" x))
  (test (expr (second x))) (flag 0x94)))
(install '(ref mut-ref) (lambda (x) (pair 'ref (address (second x)))))
(install '(at) (lambda (x)
  (indexed-place x #t (car (cdr x)) (car (cdr (cdr x)))
    (index-operand (car (cdr (cdr x))) #f))))
(define emit-length (lambda (t)
  (if (if (pair? t) (assq (car t) slices) #f)
    (set! pc (store-le! (if (> pc limit) (grow 4) image) pc 0x08408b48 4))
    (if (if (pair? t) (= (car t) 'array) (= t 'array))
      (literal (car (cdr (cdr t)))) (fail "not an array or slice" t))) 'u64))
(define length-value (lambda (x)
  (set! x (if (symbol? x) (identifier x 'len (assq x env)) (expr x)))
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
(install '(cast) (lambda (x) (scalar (third x)) (cast (canonical (second x)))))
(install '(u8 u16 u32 u64 i8 i16 i32 i64 bool) (lambda (x) (scalar (car (cdr x))) (cast (car x))))
(install '(not32) (lambda (x) (expr (second x)) (le 0xd0f7 2) 'u32))
(install '(ror32 rol32) (lambda (x)
  (expr (second x)) (byte 0x50) (spilled (third x)) (le 0xd358c189 4)
  (byte (if (= (car x) 'ror32) 0xc8 0xc0)) 'u32))
; Lisp0 can test a pair argument as it enters a function. As in the
; identifier and field lookups, the caller passes an exact binding or #f.
; Resolve known signatures here and reserve the import walk for misses.
; The name must match even when the bucket is occupied.
(define dispatch (lambda (x p)
  (if (pair? p) ((cdr p) x)
    (begin
      (set! p (vector-ref (car active)
        (if compact-tables (% (symbol-slot (car x)) private-slots) (symbol-slot (car x)))))
      (set! p (if (if (pair? p) (set! p (assq (car x) p)) #f) (cdr p)
        (find-import (car x) (assq (car x) (vector-ref public (symbol-slot (car x)))))))
      (if (if p (number? (car (cdr p))) #f)
        (begin
          (if (pair? (cdr x))
            (push-args (car (cdr (cdr (cdr p)))) (cdr x)
              (if (symbol? (car (cdr x))) (assq (car (cdr x)) env) #f))
            (if (pair? (car (cdr (cdr (cdr p))))) (error "missing argument") nil))
          (set! x (car (cdr (cdr (cdr (cdr p))))))
          (if (if (pair? x) (assq (car x) aggregates) #f)
            (begin (offset lea-frame (reserve (width x)))
              (set! pc (store-le! (if (> pc limit) (grow 1) image) pc 0x50 1))) nil)
          (set! pc (store-le! (if (> pc limit) (grow 5) image) pc 0xe8 5))
          (set! calls (cons pc (cons p calls)))
          ; RET imm16 preserves ZF. When the argument bytes do not
          ; fit, ADD RSP in the caller clobbers ZF. Restore it for bool.
          (if (> (car (cdr p)) 65535)
            (begin (immediate 0xc48348 0xc48148 (car (cdr p)))
              (if (= x 'bool) (test x) nil)) nil)
          (if (= x 'bool) (set! value-end pc) nil) x)
        (construct-value x p))))))
(define expr (lambda (x)
  (if (pair? x) (dispatch x (assq (car x) (vector-ref ops (symbol-slot (car x)))))
    (if (symbol? x) (identifier x #f (assq x env))
      (if (number? x) (literal x) (string-value x))))))

; Ghosts cannot affect frames, labels, lookup or the constant pool.
; All initializers leave their result in RAX. Each local owns at least a
; word, so scalar bindings can store it directly without a stack spill.
(define save-block (lambda (t off)
  (if (if (= (- 0 pc) value-end) (assq (car t) slices) #f)
    (begin (set! pc descriptor-start) (set! value-end #f) (store-descriptor off))
    (begin (offset 0x7d8d48 off) (copy-bytes (width t))))))
(define bind-value (lambda (key t)
  ; Aggregates leave an address, so they cannot become a held scalar.
  (if (if (pair? t) (assq (car t) aggregates) #f)
    (begin (save-block t (reserve (width t))) (set! held #f))
    (begin
      (if (if (= t 'u64) #t (assq t widths))
        (begin (set! frame-offset (- frame-offset 8))
          (if (< frame-offset -2147483647) (error "frame too large") nil))
        (reserve (width t)))
      (offset 0x458948 frame-offset) (set! held-offset frame-offset) (set! held pc)))
  (if (= key (vector-ref simple-names (symbol-slot key))) nil (check-name key (symbol->bytes key)))
  (set! env (cons (cons key (cons t frame-offset)) env))))
(define statements nil)
(define stmt (lambda (k f) (set! statements (bind k f statements))))
(define typed-local (lambda (key t init)
  (if (null? init) (local key t (cleared (width t)))
    (bind-value key (typed t (car init))))))
(define let-value (lambda (key v)
  (if (if (pair? v) (= (car v) 'type) (= v 'type))
    (typed-local (if (= (if (pair? key) (car key) key) 'mut) (car (cdr key)) key)
      (canonical (car (cdr v))) (cdr (cdr v)))
    (if (= key '_) (expr v)
      (bind-value (if (= (if (pair? key) (car key) key) 'mut) (car (cdr key)) key)
        (if (pair? v) (dispatch v (assq (car v) (vector-ref ops (symbol-slot (car v))))) (expr v)))))))
(install '(handle) no-effects) (stmt 'escape no-effects)
(define increment? (lambda (k x)
  ; A longer sum must still evaluate the remaining operands.
  (if (pair? x)
    (if (= (car x) '+)
      (if (= (car (cdr x)) k)
        (if (= (car (cdr (cdr x))) 1) (null? (cdr (cdr (cdr x)))) #f) #f) #f) #f)))
(define assign (lambda (k x b)
  (if b (set! b (cdr b)) nil)
  (if (if b
        (if (increment? k x)
          (if (if builtin-local (assq k builtins) #f) #f
            (if (= (car b) 'u64) #t (word? (car b)))) #f) #f)
    (offset 0x45ff48 (cdr b))
    (if (if b (if (pair? (car b)) (not (assq (car (car b)) aggregates)) #t) #f)
      (begin (typed (car b) x) (offset 0x458948 (cdr b))
        (set! held-offset (cdr b)) (set! held pc))
      (write-value (address k) x bounds-site)))))
; LEAVE; RET or LEAVE; RET imm16. Count the hidden result pointer too.
(define ret-code 0) (define ret-width 0)
(define cleanup (lambda (n)
  (if (if (> n 0) (<= n 65535) #f)
    (begin (set! ret-code (+ 0xc2c9 (* n 65536))) (set! ret-width 4))
    (begin (set! ret-code 0xc3c9) (set! ret-width 2)))))
; A pending branch may end exactly at the epilogue. Shortening it
; moves both instructions; only an intervening branch is unsafe.
(define finish-return (lambda ()
  (if (if (< (- pc ret-pc) 127) (if (null? pending) #t (<= (car pending) ret-pc)) #f)
    (set! pc (store-le! (if (> pc limit) (grow 2) image) pc
      (+ 0xeb (* 256 (- ret-pc (+ pc 2)))) 2))
    (begin (set! ret-pc pc)
      (set! pc (store-le! (if (> pc limit) (grow ret-width) image) pc ret-code ret-width))))))
(define return-zero (lambda ()
  (if (if (< (- pc zero-pc) 127) (if (null? pending) #t (<= (car pending) zero-pc)) #f)
    (set! pc (store-le! (if (> pc limit) (grow 2) image) pc
      (+ 0xeb (* 256 (- zero-pc (+ pc 2)))) 2))
    (begin (set! zero-pc pc)
      (set! pc (store-le! (if (> pc limit) (grow 2) image) pc 0xc031 2))
      (finish-return)))))
; The exact source literal that can use this function's zero epilogue.
; Lisp false disables reuse. The Blade literal false is a symbol.
(define zero-result #f)
(define return-value (lambda (x)
  (if (if zero-result (= x zero-result) #f)
    (return-zero)
    (begin
      ; LEAVE, RET and jumps to a shared epilogue preserve flags.
      ; XOR EAX,EAX in return-zero sets ZF. For true, follow XOR with
      ; INC RAX to produce 1 and clear ZF. Keep RAX for value callers.
      (if (= result-type 'bool)
        (if (= x 'true) (le 0xc0ff48c031 5) (test (typed result-type x)))
        (typed result-type x))
      (if (if (pair? result-type) (assq (car result-type) aggregates) #f)
        (begin
          ; PUSH the hidden destination, then POP RDI as in store.
          (set! pc (store-le! (if (> pc limit) (grow 4) image) pc 0x5f1075ff 4))
          (copy-bytes (width result-type))
          (set! pc (store-le! (if (> pc limit) (grow 4) image) pc 0x10458b48 4))) nil)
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
        (if (if seen #f (if zero-result (= (car (cdr (car xs))) zero-result) #f))
          (zero-arm (cdr xs) #t) #f)
        (if (assq (car (car xs)) erased-statements) (zero-arm (cdr xs) seen) #f)) #f))))
; For a compound test, keep all short-circuit destinations. Resolve
; its exits before fixing the final distance to the old epilogue.
(define jump-zero (lambda (no)
  (set! pc (store-le! (if (> pc limit) (grow 2) image) pc 0xeb 2))
  (rel no) (store-le! image (- pc 1) (- zero-pc pc) 1)))
; Invert the low condition bit while changing 0F 8x to 7x. The end
; of this two-byte instruction is four bytes before the current PC.
(define reuse-zero (lambda (cc)
  (set! pending (cdr pending)) (set! pc (- pc 4))
  (store-le! image (- pc 2)
    (+ (- cc (if (= (% cc 2) 0) 15 17)) (* 256 (- zero-pc pc))) 2)))
(define when-arm (lambda (xs outer no)
  ; Reject distant sites first. A lone Jcc shrinks by four bytes;
  ; a compound test needs a new two-byte jump instead.
  (if (if (<= (- pc zero-pc) 132)
        (if (if (null? outer) #t (<= (car outer) zero-pc))
          (if (if (<= (- pc zero-pc) 126) #t (if (= no pending) (null? targets) #f))
            (zero-arm xs #f) #f) #f) #f)
    (if (if (= no pending) (null? targets) #f)
      (reuse-zero (bytes-ref image (- pc 5))) (jump-zero no))
    (begin
      (if (if (pair? xs) (if (null? (cdr xs))
            (if (pair? (car xs)) (= (car (car xs)) 'return) #f) #f) #f)
        (return-value (car (cdr (car xs)))) (sequence xs))
      ; Resolve a single open branch here. Compound and frozen exits
      ; still need the general fixup walk.
      (if (= no pending) (settle (car no) (- pc (car no))) (rel no))))))
(define then-body (lambda (x no) (block (third x)) (else-body x no (jump 0xe9 5))))
(stmt 'if (lambda (x) (then-body x (branch-on (car (cdr x)) #f #f))))
; Reserve the backedge first. Resolving the exit can shorten the loop
; but cannot move its head or make a short backedge too long. Every
; remaining open jump precedes the head, so it moves both ends together.
(define close-loop (lambda (top end n)
  (set! pc (store-le! (if (> pc limit) (grow (+ n 1)) image) pc
    (if (= n 1) 0xeb 0xe9) (+ n 1)))
  (rel end) (store-le! image (- pc n) (- top pc) n)))
(define loop-end (lambda (top end)
  (close-loop top end (if (< (- pc top) 127) 1 4))))
; Capture loop positions as arguments without boxing the enclosing frame.
(define while-body (lambda (x top end)
  (sequence (cdr (cdr x))) (loop-end top end)))
(stmt 'while (lambda (x)
  (set! held #f) (while-body x pc (branch-on (car (cdr x)) #f #f))))
(define save-bound (lambda (x)
  (typed 'u64 x) (set! frame-offset (- frame-offset 8))
  (if (< frame-offset -2147483647) (error "frame too large") nil)
  (offset 0x458948 frame-offset) frame-offset))
; Keep the original slot reservation even when the limit fits in the
; compare. Negative displacements denote bounds evaluated once at entry.
(define loop-bound (lambda (x)
  (if (if (number? x) (if (< x 0) #f (< x 2147483648)) #f)
    (begin (reserve 8) x) (save-bound x))))
(define for-body (lambda (xs idx top end)
  (sequence xs) (offset 0x45ff48 idx) (loop-end top end)))
(define for-test (lambda (x idx limit top)
  (local (car x) 'u64 idx)
  (if (>= limit 0)
    (if (< limit 128) (begin (offset 0x7d8348 idx) (byte limit))
      (begin (offset 0x458b48 idx) (compare-int limit 'u64)))
    (begin (offset 0x458b48 idx) (offset 0x453b48 limit)))
  (for-body (cdr (cdr (cdr x))) idx top (jump 0x830f 6))))
(stmt 'for (lambda (x)
  (set! x (cdr x))
  (restore-env env
    (for-test x (save-bound (car (cdr x))) (loop-bound (car (cdr (cdr x)))) pc))))
; cond requires a bool even though when accepts integer conditions.
; Boolean operators and comparisons can branch without a SETcc round trip.
(define choice-test (lambda (x)
  (if (if (pair? x) (if (assq (car x) comparisons) #t (assq (car x) '((and) (or) (not)))) #f)
    (branch-on x #f #f)
    (if (= (expr x) 'bool) (begin (le 0xc085 2) (jump 0x840f 6)) (error "expected bool")))))
(define choices (lambda (arms)
  (let ((arm (car arms)))
    (if (null? (cdr arms)) (block arm)
      (begin
        (if (if (= (car arm) 'on) (= (count arm) 3) #f) nil (error "expected on"))
        (let ((no (choice-test (second arm))))
          (block (third arm))
          (let ((end (jump 0xe9 5))) (rel no) (choices (cdr arms)) (rel end))))))))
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
          (let ((no (branch-on (cons 'is args) #f #f)))
            (if (null? (cdr v)) nil
              (bind-value (second p) (variant (cons 'payload args))))
            (sequence (rest2 arm)) (set! env saved)
            (let ((end (jump 0xe9 5))) (rel no)
              (cases vs (cdr arms) (cons key seen)) (rel end)))))))))
(stmt 'match (lambda (x)
  (let ((saved env) (t (expr (second x))))
    (if (= (head t) 'enum) nil (error "expected enum"))
    (bind-value '$match t)
    (cases (rest3 t) (rest2 x) nil) (set! env saved))))
; Erased forms after an explicit return must not trigger a default
; epilogue. Skip them there instead of passing the previous statement
; through every step. A later real statement still needs lowering.
(define skip-erased (lambda (xs)
  (if (pair? (car xs))
    (if (assq (car (car xs)) erased-statements)
      (if (pair? (cdr xs)) (skip-erased (cdr xs)) nil) xs) xs)))
(define effect-statement (lambda (x k)
  (if (if k (assq (dispatch x (assq k (vector-ref ops (symbol-slot k)))) '((unit) (never))) (= x 'unit))
    nil (fail "unused call result" k))))
; Nested bodies carry the environment to restore, even if it is nil.
; Only the function body passes #f and can return a final expression.
; Leave k equal to return for either kind of terminal return.
(define statement (lambda (x k xs outer)
  (if (= k 'let) (let-value (car (cdr x)) (car (cdr (cdr x))))
    (if (= k 'when) (when-arm (cdr (cdr x)) pending (branch-on (car (cdr x)) #f #f))
      (if (= k 'set!)
        (assign (car (cdr x)) (car (cdr (cdr x)))
          (if (symbol? (car (cdr x))) (assq (car (cdr x)) env) #f))
        (if (= k 'return)
          (begin (return-value (car (cdr x)))
            (if (pair? xs) (set! xs (skip-erased xs)) nil))
          (if (set! k (assq k statements)) ((cdr k) x)
            (if (if (pair? x) (assq (car x) erased-statements) #f) nil
              (if (if outer #f (null? xs)) (begin (return-value x) (set! k 'return))
                (effect-statement x (if (pair? x) (car x) #f)))))))))
  (if (null? xs) (if outer (set! env outer) (= k 'return))
    (statement (car xs) (if (pair? (car xs)) (car (car xs)) #f) (cdr xs) outer))))
; Only block accepts an empty body.
(define body (lambda (xs outer)
  (statement (car xs) (if (pair? (car xs)) (car (car xs)) #f) (cdr xs) outer)))
(define restore-env (lambda (saved result) (set! env saved) result))
(define sequence (lambda (xs)
  (if (null? xs) (error "missing statement")
    (if (pair? (car xs))
      (if (assq (car (car xs)) '((invariant) (decreases))) (sequence (cdr xs))
        (statement (car xs) (car (car xs)) (cdr xs) env))
      (if (assq (car xs) '((invariant) (decreases))) (sequence (cdr xs))
        (body xs env))))))
(define block (lambda (x)
  (if (not (= (car x) 'body)) (error "expected body") nil)
  (if (null? (cdr x)) #f (body (cdr x) env))))
(define emit-body (lambda (result size)
  (if (body (cdr result) #f) nil (return-zero))
  (store-le! image size (- 0 frame-offset) 4)
  ; Only the signature is needed for later calls. Drop the lowered body
  ; so a collection does not copy it along with the remaining syntax.
  (set-cdr! result nil)))
; Destructuring consumes one ABI slot per input, not one per leaf. Delay
; projections until layouts and parameter offsets have been resolved.
(define patterns nil)
(define bind-pattern (lambda (keys t off)
  (let ((record (effective t)))
    (if (= (head record) 'struct) nil (error "expected record parameter"))
    (let ((fs (fields record)))
      (each (lambda (key)
        (if (null? fs) (error "too many pattern fields") nil)
        (set! key (binder-key key))
        (if (= key '_) nil
          (begin
            (slot #t t off)
            (let ((ty (field-slot #t (cdr (car fs)))))
              (if (pair? key)
                (begin
                  (bind-value '$pattern ty)
                  (bind-pattern key ty (rest2 (car env))))
                (bind-value key ty)))))
        (set! fs (cdr fs))) keys)
      (if (pair? fs) (error "missing pattern field") nil)))))
; Check names in binding order, just before lowering the body.
(define check-params (lambda (xs)
  (if (null? xs) nil
    (begin
      (if (null? (cdr xs)) nil (check-params (cdr xs)))
      (if (pair? (car (car xs))) (set! patterns (cons (car xs) patterns))
        (begin
          (set! xs (car (car xs)))
          (if (= xs (vector-ref simple-names (symbol-slot xs))) nil
            (check-name xs (symbol->bytes xs)))))))))
(define prologue "\x55\x48\x89\xe5\x48\x81\xec\x00\x00\x00\x00")
; Startup requires a main function, so this list is nonempty. Carry the
; current declaration alongside the list of items, as in prepare-decls.
(define emit-functions (lambda (xs d)
  (set! active (car (car xs))) (set! env (car (cdr (cdr d))))
  (set! frame-offset 0) (set! bounds-site #f)
  (set! ret-pc 0) (set! zero-pc 0)
  ; Imports use the export index, so calls can share this address slot.
  (set-car! (car xs) pc) (check-params env) (cleanup (car d))
  (set! d (cdr (cdr d))) ; skip the function head and name
  (set! result-type (car (cdr d)))
  (set! zero-result
    (if (= result-type 'u64) 0
      (if (= result-type 'unit) 'unit (if (= result-type 'bool) 'false #f))))
  ; push rbp, mov rbp,rsp, sub rsp,imm32. Patch the final four bytes.
  (set! pc (bytes-copy! (if (> pc code-limit) (grow (length prologue)) image) pc prologue))
  (let ((size (- pc 4)))
    (if (pair? patterns)
      (begin
        (each (lambda (p) (bind-pattern (car p) (second p) (rest2 p))) patterns)
        (set! patterns nil)) nil)
    (emit-body (cdr d) size))
  (if (pair? (cdr xs)) (emit-functions (cdr xs) (cdr (car (cdr xs)))) nil)))
(define startup (lambda ()
  (if (not entry) (if declared-effects (no-effects #f) (error "missing main")) nil)
  (header) (le 0xe78949 3) ; preserve initial Linux rsp in r15
  (let ((arity (count (third (cdr entry)))))
    (if (> arity 2) (error "main arity") nil)
    (if (= arity 1) (le 0x50c8ff48078b49 7) nil) ; argc - 1
    (if (= arity 2) (copy-code "\x41\xff\x37\x49\x8d\x47\x08\x50") nil))
  (le 0xe8 5) (set! calls (cons pc (cons entry calls))) (le 0xc789 2) (sys 231)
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
; read-s1 reserves 48 bytes per input byte. Read from the end so the
; large backend modules see a mostly empty heap. Drop ghost clauses
; before reading the next file, but keep the original list order for
; registration, type resolution and code generation.
(define read-modules (lambda (xs)
  (if (pair? xs)
    (begin
      (read-modules (cdr xs))
      (set-car! xs (read-s1 (read-file (car xs))))
      (each prepare-module (car xs))) nil)))
(read-modules files)
(each lower-contracts contract-scopes)
(each finish-contracts contract-scopes)
(set! contract-scopes nil) (set! public-contracts nil)
(each (lambda (ms) (each register-module ms)) files)
(set! files nil)
(define finish-type (lambda (t)
  (if (= (car t) 'enum) (layout-enum t)
    (begin (arrange t (third t)) (finish-layout t (assq t inferred))))))
(each (lambda (p) (finish-type (car p))) owners)
(set! inferred nil)
(set! image (make-bytes (+ limit 8)))
(startup)
(signatures functions)
(set! signature-owners nil)
(emit-functions functions (cdr (car functions)))
; Patch two sites per step of the final walk. Each site still uses
; its own end PC, including an unpaired last site.
(define patch-calls (lambda (xs)
  (if (pair? xs)
    (begin
      (store-le! image (- (car xs) 4) (- (car (car (cdr xs))) (car xs)) 4)
      (if (pair? (set! xs (cdr (cdr xs))))
        (begin
          (store-le! image (- (car xs) 4) (- (car (car (cdr xs))) (car xs)) 4)
          (patch-calls (cdr (cdr xs)))) nil)) nil)))
(patch-calls calls)
(patch 96 pc) (patch 104 pc)
(write-file output (bytes-slice image 0 pc))
