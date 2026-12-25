CC ?= cc
CLANG ?= clang
NODE ?= node
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
ROOT := ../../build/wasm32
BUILD := $(ROOT)/$(notdir $(CC))$(SUFFIX)
KERNELS := fib qsort sha256 byte_scan simd_dot
BASELINES := $(KERNELS:%=$(BUILD)/clang_%.wasm)
# Some hosts only install LLVM's wasm-ld alongside the Rust toolchain.
WASM_LD ?= $(shell command -v wasm-ld || { command -v rustc >/dev/null && \
	echo "$$(rustc --print sysroot)/lib/rustlib/$$(rustc -vV | sed -n 's/host: //p')/bin/gcc-ld/wasm-ld"; })

.PHONY: all check bench sanitize matrix clean emit
all: check

check: emit $(BASELINES)
	$(NODE) check.mjs $(BUILD)

bench: emit $(BASELINES)
	@awk 'END{print "backend_loc=" NR}' wasm.c wasm.h
	$(NODE) check.mjs $(BUILD) bench

emit: $(BUILD)/emit
	cd $(BUILD) && ./emit

$(BUILD):
	mkdir -p $@

$(BUILD)/emit: kernels.c wasm.c wasm.h tables.h | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) kernels.c wasm.c -o $@

$(BUILD)/baseline.o: baseline.c tables.h | $(BUILD)
	$(CLANG) --target=wasm32-unknown-unknown -Oz -msimd128 -mbulk-memory -fno-builtin -ffreestanding \
	    -ffunction-sections -fdata-sections -c $< -o $@

$(BUILD)/clang_%.wasm: $(BUILD)/baseline.o
	@test -x "$(WASM_LD)" || command -v "$(WASM_LD)" >/dev/null || \
	    { echo 'set WASM_LD to the wasm-ld executable' >&2; exit 1; }
	"$(WASM_LD)" --no-entry --export=$* --export-memory --strip-all --gc-sections --compress-relocations $< -o $@

sanitize:
	$(MAKE) check CC=gcc SUFFIX=-san CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'

matrix:
	$(MAKE) check CC=gcc
	$(MAKE) check CC=clang
	$(MAKE) sanitize
	@set -e; for w in wide $(KERNELS); do \
	    cmp $(ROOT)/gcc/$$w.wasm $(ROOT)/clang/$$w.wasm; \
	    cmp $(ROOT)/gcc/$$w.wasm $(ROOT)/gcc-san/$$w.wasm; \
	done

clean:
	rm -rf $(ROOT)
