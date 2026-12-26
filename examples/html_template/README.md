# Stage an HTML fragment

From the repository root, compile the generator and stage [page.html.sexp](page.html.sexp).
The checked-in [page.blade](page.blade) is the canonical output. The last build
links only the renderer, Html and the example caller. It needs no template at
runtime.

```sh
./bootstrap.sh build
ex=examples/html_template
build/blade_rel build --nonfunc --invariants src/std/sexpr.blade src/std/html.blade \
    "$ex/gen_core.blade" "$ex/htmlgen.blade" -o build/htmlgen
"$ex/stage.sh" build build/htmlgen "$ex/page.html.sexp" "$ex/page_demo.blade" >build/page.blade &&
    cmp build/page.blade "$ex/page.blade"
build/blade_rel build --nonfunc --invariants src/std/html.blade \
    build/page.blade "$ex/page_demo.blade" -o build/page
build/page
```

Use a fresh output path. The generator writes candidate Blade to stdout. With
no argument it reads stdin. The stage driver formats the candidate twice,
checks for identical output, checks and audits the sources, builds the caller
and verifies the image with both compilers before emitting canonical Blade.
It never runs the image. Keep the template unchanged while staging.

## Template syntax

These forms give the same renderer. Choose one notation per template.

```lisp
(template card (params title url)
  (div (@ (class "card")) (h1 (slot title)) (a (@ (href (slot url))) "Read")))

(template card ((title (slice u8)) (url (slice u8)))
  (div ((class "card")) (h1 (text title)) (a ((href url)) (text "Read"))))
```

Use one root element. Template and parameter names must match
`[a-z][a-z0-9_]{0,30}`. Declare each parameter once and use it at least
once. Attribute pairs, if present, come first. Values are whole strings
or slots. Strings contain printable ASCII and the escapes `\"`, `\\` and `\n`.
A semicolon starts a line comment outside a string. There are no expressions
or raw HTML insertions.

The generator replays all events through [Html](../../src/std/html.blade)
in measure mode. Html defines the permitted elements, attributes, nesting,
UTF-8 and URL rules. The fixed attributes `type`, `name` and `rel` require literals.
Limits are 16 KiB input, 4096 tokens, 16 parameters, 32 nested non-void
elements, 8 attributes per element and 256 open, text and close calls combined.
The pure core takes caller-owned output scratch of up to 256 KiB. The CLI
allocates this scratch once. Neither the core nor the renderer allocates heap.

Import `Tpl_card` and `Html` to call `(render-card out title url)`. Pass a
writable byte slice followed by the parameters in declaration order. Keep
inputs unchanged and disjoint from the output throughout both passes.
Use the result only in an HTML data context with a trusted HTTP(S) base, not
in scripts, CSS or attribute values. The first pass validates dynamic inputs
and measures the whole fragment. On success the second pass emits exactly
`result.used` bytes. On `Capacity`, `result.required` is the whole size needed.
An invalid value or insufficient space leaves the entire destination intact.
The generated functional predicate describes this obligation. The resource
and invariant checks do not prove escaping or URL safety.

## Diagnostics

Run `build/htmlgen FILE --map` for rows of zero-based operation number, first
byte and exclusive end byte. The driver matches operations by order after
formatting. Template errors report a one-based line and column and a half-open
byte range. The exit code is the number in the diagnostic:

| Code | Failure |
| --- | --- |
| HT001 | S-expression or string escape |
| HT002 | Template syntax, arity or extra form |
| HT003 | Invalid name, duplicate, unused or unbound slot |
| HT004 | Tag or attribute policy |
| HT005 | Literal value or URL |
| HT006 | Void child or forbidden context |
| HT007 | Resource limit |
| HT008 | Stage driver formatting, compilation or verification |

Usage and I/O failures in `htmlgen` return 9. Dynamic failures return `HtmlResult`,
not template diagnostics. Run `./test/blade/check_html_template.sh build` after
changing Html or code generation. It also checks that reducing each generated
stack or step budget by one rejects the example.
