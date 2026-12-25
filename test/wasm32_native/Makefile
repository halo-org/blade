# check builds the compiler from the raw seed. Only the optional size oracle
# needs the external test/wasm32 directory from exp/P2_15-wasm32-main.
NODE ?= node
REFERENCE ?= ../wasm32
OUT := ../../build/wasm32_native
CLANG_OUT := $(abspath $(OUT)/clang)
KERNELS := fib qsort byte_scan sha256 simd_dot

.PHONY: check bench bootstrap clean
bootstrap:
	../../bootstrap.sh build/wasm32_native
	$(OUT)/blade_rel core *.blade

check: bootstrap
	$(NODE) check.mjs $(OUT)

bench: bootstrap
	$(MAKE) -C $(REFERENCE) BUILD=$(CLANG_OUT) $(KERNELS:%=$(CLANG_OUT)/clang_%.wasm)
	$(NODE) check.mjs $(OUT) $(CLANG_OUT)

clean:
	rm -rf $(OUT)
