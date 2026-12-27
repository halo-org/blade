# Cold bootstrap needs only the repository seed. The V8 comparisons
# additionally require clang and wasm-ld (or the linker bundled with rustc).
# The cross-target oracle in check also needs a C11 host compiler.
NODE ?= node
OUT := ../../build/wasm32_native

.PHONY: check bench compare bootstrap clean
bootstrap:
	../../bootstrap.sh build/wasm32_native
	$(OUT)/blade_rel core *.blade canonical/*.blade

check: bootstrap
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 ../reference/prefix.c -o $(OUT)/prefix-c
	$(NODE) cross.mjs $(OUT)
	$(NODE) check.mjs $(OUT)
	$(NODE) canonical.mjs $(OUT)

bench: bootstrap
	$(NODE) canonical.mjs $(OUT)

# Compare warmed V8 execution as well as stripped module size. Run on a
# quiet, pinned CPU for timing. Individual cases: make compare CASES=sha256.
compare: bootstrap
	$(NODE) canonical.mjs $(OUT) --compare $(CASES)

clean:
	rm -rf $(OUT)
