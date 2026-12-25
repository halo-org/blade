#!/bin/bash
set -euo pipefail
out=$1
ld=$(command -v wasm-ld || echo "$(rustc --print sysroot)/lib/rustlib/$(rustc -vV|sed -n 's/^host: //p')/bin/gcc-ld/wasm-ld")
clang --version | sed -n "1p"
mkdir -p "$out"
for name in quicksort sha256 byte_scan sexpr_parse btree_ops simd_dot sat_tiny mini_compile; do
  case $name in
    quicksort) vars='data' ;;
    sha256) vars='input digest' ;;
    byte_scan) vars='source flags' ;;
    sexpr_parse) vars='source ast used' ;;
    btree_ops) vars='inserts queries removes found root' ;;
    simd_dot) vars='a b result' ;;
    sat_tiny) vars='formulas states sat' ;;
    mini_compile) vars='source code length' ;;
  esac
  prep=('--export=prepare')
  compare=(-Dmemcmp=__builtin_memcmp)
  if [[ $name == mini_compile ]]; then
      # Freestanding wasm has no libc: mini uses only fixed three- and four-byte equalities.
      compare=('-Dmemcmp(a,b,n)=(((a)[0]!=(b)[0])|((a)[1]!=(b)[1])|((a)[2]!=(b)[2]))'
               '-Dstrncmp(a,b,n)=(memcmp(a,b,3)|((a)[3]!=(b)[3]))')
  fi
  filter=''
  if [[ $name == sexpr_parse || $name == mini_compile ]]; then
      prep=()
      filter='/^void prepare[(]void[)] [{]/,/^}$/d'
  fi
  { sed '/^#include <stdio.h>/d; /^#include <stdlib.h>/d; /^#include <string.h>/d; /fprintf/d; s/exit(1)/__builtin_trap()/' ../../bench/ref_c/bench.h
    sed -E '1d; /^static [^()]+;$/s/^static //; /^_Alignas/s/ static / /' "../../bench/ref_c/$name.c" | sed "$filter"; } |
      clang --target=wasm32-unknown-unknown -x c -Oz -ffreestanding -msimd128 -mbulk-memory -include stddef.h \
          -Dmemset=__builtin_memset -Dmemcpy=__builtin_memcpy -Dmemmove=__builtin_memmove "${compare[@]}" \
          -mllvm -max-loads-per-memcmp-opt-size=8 -ffunction-sections -fdata-sections -c -o "$out/$name.o" -
  args=(--no-entry --export=run --export-memory --strip-all --gc-sections --compress-relocations "$out/$name.o")
  "$ld" "${args[@]}" -o "$out/$name.wasm"
  for v in $vars; do args+=("--export=$v"); done
  "$ld" "${args[@]}" -o "$out/$name.layout"
  "$ld" "${args[@]}" "${prep[@]}" --export=checksum --import-memory --allow-undefined -o "$out/$name.full"
done
