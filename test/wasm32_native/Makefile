# Only microbench needs the old external test/wasm32 micro-kernel oracle.
NODE ?= node
REFERENCE ?= ../wasm32
OUT := ../../build/wasm32_native
CLANG_OUT := $(abspath $(OUT)/clang)
KERNELS := fib qsort byte_scan sha256 simd_dot

.PHONY: check bench bootstrap microbench clean
bootstrap:
	../../bootstrap.sh build/wasm32_native
	$(OUT)/blade_rel core *.blade workloads/*.blade

check: bootstrap
	$(NODE) check.mjs $(OUT)
	bash clang.sh $(CLANG_OUT)
	$(NODE) canonical.mjs $(OUT)

bench: check

microbench: bootstrap
	$(MAKE) -C $(REFERENCE) BUILD=$(CLANG_OUT) $(KERNELS:%=$(CLANG_OUT)/clang_%.wasm)
	$(NODE) check.mjs $(OUT) $(CLANG_OUT)

clean:
	rm -rf $(OUT)
