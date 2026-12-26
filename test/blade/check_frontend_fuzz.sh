#!/bin/sh
case $0 in */*) . "${0%/*}/unit_common.sh" ;; *) . ./unit_common.sh ;; esac
f=test/blade/frontend_fuzz.blade
"$blade" fmt "$f" >"$d/fmt"
cmp "$f" "$d/fmt"
"$blade" build src/arena.blade src/lex.blade src/parse.blade src/fmt.blade \
    src/check.blade src/mir.blade src/vcgen.blade src/solver.blade src/kernel.blade \
    src/opt.blade src/x64.blade src/elf64.blade src/tval.blade src/cache.blade \
    src/manifest.blade src/normalize.blade src/relopt.blade src/diag.blade src/direct.blade src/std/bytes.blade \
    "$f" -o "$d/fuzz"

# Manifest consumes the selector from argv. In-process trials need no files.
stats=$("$d/fuzz" --manifest plan.blade --all-targets)
[ "$stats" = 'frontend_valid=10240 frontend_invalid=30720' ] || fail "bad fuzz report: $stats"
printf '%s\n' "$stats"

# Replay representatives through Direct's full checking and public audit.
# The two provider files share exports, not bodies.
controls=0
for id in 0 1 2 3 10232 10233; do
    "$d/fuzz" "$id" >"$d/p.blade"
    "$blade" audit --strict "$d/p.blade" >"$d/status"
    grep -Fq 'ensures [proved] (== result 0)' "$d/status" || fail "missing proof: $id"
    rm -f "$d/program"
    "$blade" build --nonfunc "$d/p.blade" -o "$d/program"
    "$d/program"
    case $id in
        0) cp "$d/p.blade" "$d/a.blade" ;;
        1) cp "$d/p.blade" "$d/b.blade" ;;
    esac
    controls=$((controls+1))
done
for id in 4 10239; do
    "$d/fuzz" "$id" >"$d/plan.blade"
    "$blade" audit --strict --manifest "$d/plan.blade" --all-targets >"$d/rows"
    for file in a b; do
        grep -Fxq "source Probe $d/$file.blade" "$d/rows" || fail "provider: $id $file"
    done
    controls=$((controls+1))
done

"$d/fuzz" limit >"$d/p.blade"
"$blade" fmt "$d/p.blade" >"$d/once"
"$blade" fmt "$d/once" >"$d/twice"
[ -s "$d/once" ]
cmp "$d/once" "$d/twice"
controls=$((controls+1))
for id in malformed truncated deep overflow hex; do
    "$d/fuzz" "$id" >"$d/p.blade"
    code=3
    case $id in
        overflow|hex) code=14 ;;
    esac
    status "$code" "$blade" audit --strict "$d/p.blade" >"$d/status" 2>"$d/err"
    status "$code" "$blade" build --nonfunc "$d/p.blade" -o "$d/bad" 2>"$d/err"
    [ ! -e "$d/bad" ] || fail "published rejected case: $id"
    controls=$((controls+1))
done
printf 'frontend_fuzz_controls=%d\n' "$controls"
