"""Desugar T33's host Lisp *compiler*, never the Blade input, for T06."""
import re


def forms(text):
    tokens = iter(re.findall(r'[^()\s]+|[()]', re.sub(';[^\n]*', '', text)))

    def read(t):
        if t == '(':
            result = []
            while (item := next(tokens)) != ')':
                result.append(read(item))
            return result
        assert t != ')'
        return str(int(t, 16)) if t.startswith('0x') else t

    return [read(t) for t in tokens]


def dump(x):
    return x if isinstance(x, str) else '(' + ' '.join(map(dump, x)) + ')'


def lower(boot, indexed=False, packed=False, profile=False):
    program = forms(boot)
    functions = {x[1][0] for x in program if x[0] == 'def'}

    def body(xs):
        code = [translate(x) for x in xs]
        return ['begin', *code] if len(code) > 1 else code[0]

    def translate(x):
        if isinstance(x, str):
            return x
        op, *a = x
        if op == 'quote':
            return x
        if op == 'def':
            name, *args = a[0]
            return ['define', 'b_'+name, ['lambda', args, body(a[1:])]]
        if op == 'let':  # T33 let is sequential
            expr = body(a[1:])
            for name, value in reversed(a[0]):
                expr = [['lambda', [name], expr], translate(value)]
            return expr
        if op == 'cond':
            expr = 'nil'
            for test, *items in reversed(a):
                if test == '1':
                    expr = body(items)
                else:
                    pred = translate(test)
                    if not isinstance(pred, list) or pred[0] not in ('=', '<', 'number?', 'pair?'):
                        pred = ['truth', pred]
                    expr = ['if', pred, body(items), expr]
            return expr
        if op == 'read':
            return ['read', ['read-file', ['argv', '1']]]
        if op == 'write':
            return ['write-file', ['argv', '2'], ['prefix', *a]]
        if op == 'lookup' and a[1] in ('env', 'functions'):
            kind = a[1]
            key = translate(a[0])
            if indexed and kind == 'functions':
                return ['find-global', key]
            return ['find-'+kind, key, kind]
        if indexed:
            if op == 'set' and a[0] == 'functions':
                if a[1] == 'nil':
                    return ['define', 'functions', ['vector', '1024']]
                _, key, value, table = a[1]
                assert table == 'functions'
                return ['bind-global', translate(key), translate(value)]
        if packed:
            if op in ('emit', 'math') and a[0][0] == 'quote':
                # At most seven bytes per signed 63-bit literal. Larger
                # static sequences are split, in their original byte order.
                data = bytes(map(int, a[0][1]))
                pieces = ['begin']
                for i in range(0, len(data), 7):
                    piece = data[i:i+7]
                    pieces.append(['b_le', str(int.from_bytes(piece,'little')), str(len(piece))])
                if op == 'math':
                    pieces.extend([['b_byte', '80'], ['quote', 'word']])
                return pieces
        names = {'set':'define', 'number':'number?', 'pair':'pair?', 'put':'bytes-set!',
                 'bytes':'make-bytes', 'error':'fail'}
        return ['b_'+op if op in functions else names.get(op,op), *map(translate, a)]

    # T33 uses floor division for negative branch displacements, whereas
    # Lisp0 uses truncation. Extract the unsigned low byte before dividing.
    output = ['''(define fail (lambda (x) (begin (print x) (car nil))))
(define truth (lambda (x) (if (= x 0) #f (if (= x nil) #f x))))''']
    for kind in ('functions', 'env'):
        hook = ''
        if profile:
            output.extend([f'(define calls-{kind} 0)', f'(define probes-{kind} 0)'])
            hook = f'(define probes-{kind} (+ probes-{kind} 1))'
        count = f'(define calls-{kind} (+ calls-{kind} 1))' if profile else ''
        output.append(f'''(define find-{kind} (lambda (name table)
  (begin {count} (scan-{kind} name table))))
(define scan-{kind} (lambda (name table) (begin {hook}
  (if (truth table) (if (= name (car (car table))) (cdr (car table))
      (scan-{kind} name (cdr table))) (fail name)))))''')
    if indexed:
        output.append('''(define bind-global (lambda (key value)
  ((lambda (slot) (vector-set! functions slot (b_bind key value (vector-ref functions slot))))
   (symbol-slot key))))
(define find-global (lambda (key)
  (find-functions key (vector-ref functions (symbol-slot key)))))''')
    if packed:
        output.append('''(define prefix (lambda (src n) (byte-prefix src n)))''')
    else:
        output.append('''(define copy-prefix (lambda (src dst i)
  (if (= i 0) dst (begin (bytes-set! dst (- i 1) (bytes-ref src (- i 1)))
                         (copy-prefix src dst (- i 1))))))
(define prefix (lambda (src n) (copy-prefix src (make-bytes n) n)))''')
    for form in program:
        if form[0] == 'def' and form[1][0] == 'le':
            output.append('''(define b_le (lambda (n width)
  (define pc (store-le! image pc n width))))''' if packed else '''(define b_le (lambda (n width)
  (if (= width 0) nil
    ((lambda (b) (begin (b_byte b) (b_le (/ (- n b) 256) (- width 1))))
     (% (+ 256 (% n 256)) 256)))))''')
        else:
            output.append(dump(translate(form)))
    if profile:
        for kind in ('functions','env'):
            output += [f'(print calls-{kind})', f'(print probes-{kind})']
    return '\n'.join(output) + '\n'
