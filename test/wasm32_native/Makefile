# Cold bootstrap needs only the repository seed. The V8 size comparison
# additionally uses clang and wasm-ld (or the linker bundled with rustc).
NODE ?= node
OUT := ../../build/wasm32_native

.PHONY: check bench bootstrap clean
bootstrap:
	../../bootstrap.sh build/wasm32_native
	$(OUT)/blade_rel core *.blade canonical/*.blade

check: bootstrap
	$(NODE) check.mjs $(OUT)
	$(NODE) canonical.mjs $(OUT)

bench: bootstrap
	$(NODE) canonical.mjs $(OUT)

clean:
	rm -rf $(OUT)
