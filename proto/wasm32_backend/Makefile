CC ?= cc
BUILD ?= ../../build/wasm32_backend
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
KERNELS = fib qsort sha256 byte_scan simd_dot
LDWASM ?= $(shell command -v wasm-ld || echo "$$(rustc --print sysroot)/lib/rustlib/$$(rustc -vV | sed -n 's/host: //p')/bin/gcc-ld/wasm-ld")

.PHONY: all test bench sanitize clean emit
all: bench

test: emit $(KERNELS:%=$(BUILD)/clang_%.wasm)
	node check.mjs $(BUILD)

bench: emit $(KERNELS:%=$(BUILD)/clang_%.wasm)
	@echo backend_loc=$$(cat wasm.c wasm.h | wc -l)
	node check.mjs $(BUILD) bench

emit: $(BUILD)/emit
	cd $(BUILD) && ./emit

$(BUILD):
	mkdir -p $@

$(BUILD)/emit: kernels.c wasm.c wasm.h tables.h | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) kernels.c wasm.c -o $@

$(BUILD)/baseline.o: baseline.c tables.h | $(BUILD)
	clang --target=wasm32-unknown-unknown -Oz -msimd128 -mbulk-memory -fno-builtin -ffreestanding \
	      -ffunction-sections -fdata-sections -c $< -o $@

$(BUILD)/clang_%.wasm: $(BUILD)/baseline.o
	$(LDWASM) --no-entry --export=$* --export-memory --strip-all --gc-sections --compress-relocations $< -o $@

sanitize:
	$(MAKE) test BUILD=$(BUILD)/san CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all'

clean:
	rm -rf $(BUILD)
