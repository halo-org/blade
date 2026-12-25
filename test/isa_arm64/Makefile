export LC_ALL = C
GCC ?= gcc
CLANG ?= clang
OUT := ../../build/isa_arm64
WARN := -std=c11 -Wall -Wextra -Werror -pedantic
CORE := encode.c model.c
DEPS := $(CORE) test.c a64.h
CONFIGS := gcc clang san

.DELETE_ON_ERROR:
.PHONY: check test bench clean oracle freestanding

check: oracle freestanding $(addsuffix /test,$(addprefix $(OUT)/,$(CONFIGS)))
	@set -e; for cfg in $(CONFIGS); do \
		echo "AArch64 model: $$cfg"; \
		(cd $(OUT)/$$cfg && ./test && sh $(CURDIR)/check_elf.sh); \
	done
	@set -e; for image in hello fib sum; do \
		cmp $(OUT)/gcc/$$image.elf $(OUT)/clang/$$image.elf; \
		cmp $(OUT)/gcc/$$image.elf $(OUT)/san/$$image.elf; \
	done

test: check

bench: check
	@awk 'END { print "total_loc=" NR }' *.c a64.h
	@for image in hello fib sum; do printf '%s_elf_bytes=%s\n' "$$image" "$$(wc -c < $(OUT)/gcc/$$image.elf)"; done

$(OUT):
	mkdir -p $@

$(OUT)/gcc/test: COMPILER := $(GCC) -O3
$(OUT)/clang/test: COMPILER := $(CLANG) -O3
$(OUT)/san/test: COMPILER := $(GCC) -O1 -g -fno-omit-frame-pointer \
                            -fsanitize=address,undefined -fno-sanitize-recover=all
$(OUT)/%/test: $(DEPS) Makefile
	mkdir -p $(@D)
	$(COMPILER) $(WARN) $(CORE) test.c -o $@

# Require an actual freestanding, internally resolved model and encoder.
freestanding: | $(OUT)
	$(GCC) $(WARN) -O3 -ffreestanding -fno-builtin -r -nostdlib $(CORE) -o $(OUT)/core.o
	nm -u $(OUT)/core.o > $(OUT)/undefined
	test ! -s $(OUT)/undefined

# Clang and readelf are test oracles only, never linked into the model.
oracle: | $(OUT)
	$(GCC) $(WARN) -O3 oracle.c encode.c -o $(OUT)/oracle
	$(OUT)/oracle > $(OUT)/oracle.s
	$(CLANG) --target=aarch64-linux-gnu -c $(OUT)/oracle.s -o $(OUT)/oracle.o
	readelf -r $(OUT)/oracle.o | grep -q 'no relocations'
	readelf -x .text $(OUT)/oracle.o | grep '^  0x' > $(OUT)/clang.hex
	readelf -x .expected $(OUT)/oracle.o | grep '^  0x' > $(OUT)/blade.hex
	diff -u $(OUT)/clang.hex $(OUT)/blade.hex

clean:
	rm -rf $(OUT)
