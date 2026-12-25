#!/bin/sh
# Prefer integrated components. For phase branches use pinned local git trees.
set -eu
copy() {
    tree=$1 dir=$2
    shift 2
    for f do
        if test -f "../../$dir/$f"; then
            cp "../../$dir/$f" "$OUT/$f"
        else
            git show "$tree:$dir/$f" > "$OUT/$f"
        fi
    done
}
OUT=$1
mkdir -p "$OUT"
copy 25ca74e92fe4a80b962e395692ecd5b5894579e7fffaa84c24d3636a87cf80dd proto/canon_s1_tool s1.h table.h parse.c
copy 3cfefd929e1d37ccc8ed493d4e0fa949bf9ae413db9273ad61580c08f1378d43 proto/backend_two_tier backend.h internal.h mir.c x64.c
copy 0c462b77756492e2dbb30c7c59dd12fb4854d90310bcb128525d838a0c3479f4 proto/auto_solver blade.h vc.c solve.c check.c
copy 121782c72e4a9bb891369c1e67f62bf35e0844d6694716d22e9e8365311116f6 proto/kernel_k3 k3.h k3.c
copy 3ed52583a627cdc17b488b78b4fafd709e42bc19f66260a0d20f5bedd5a5587d proto/trans_val tv.c tv.h
copy 1051181f80da97b2aeac689da77f346df5dfb3cc52ddf2f6224813986a682ee1 proto/enc_elf64 x64.h elf64.h
copy 559cbfb19672609eca909a0ba98af5a4336097732bb4a6385e6435bff582ecc1 test/isa_x86_64/model x86.h x86.c linux.c binary32.c
