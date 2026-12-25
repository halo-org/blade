BUILD := ../../build/unikernel
ENC := ../isa_x86_64/enc
HEADERS := $(ENC)/x64.h $(ENC)/elf64.h
WARN := -std=c11 -Wall -Wextra -Wpedantic -Werror
SAN := -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
VARIANTS := gcc clang gcc-san clang-san
BINS := $(foreach v,$(VARIANTS),$(BUILD)/$(v)-emit $(BUILD)/$(v)-verify)
.DELETE_ON_ERROR:
.PHONY: check clean

# The emitter uses only the shared header encoder. Binutils provide an
# independent oracle for the hosted test; no bootloader or VM is needed.
check: $(BINS)
	@set -eu; cd $(BUILD); export LC_ALL=C; \
	for v in $(VARIANTS); do \
	  ./$$v-emit $$v.elf $$v.sexpr >/dev/null; \
	  cmp gcc.elf $$v.elf; cmp gcc.sexpr $$v.sexpr; \
	done; \
	readelf -hlSW gcc.elf >headers; \
	objdump -d -Mintel -mi386 -j .boot32 --insn-width=15 gcc.elf >boot32; \
	objdump -d -Mintel -mi386:x86-64 -j .text --insn-width=15 gcc.elf >long64; \
	for v in $(VARIANTS); do \
	  printf '%s: ' "$$v"; \
	  ./$$v-verify $$v.elf $$v.sexpr headers boot32 long64; \
	done
	@awk 'END { print "emitter_loc=" NR }' emit.c

$(BUILD):
	mkdir -p $@

$(BUILD)/gcc-%: %.c $(HEADERS) | $(BUILD)
	gcc $(WARN) -O2 $< -o $@

$(BUILD)/clang-%: %.c $(HEADERS) | $(BUILD)
	clang $(WARN) -O2 $< -o $@

$(BUILD)/gcc-san-%: %.c $(HEADERS) | $(BUILD)
	gcc $(WARN) $(SAN) $< -o $@

# Minimal Linux images may have Clang but only GCC's sanitizer runtime.
$(BUILD)/clang-san-%: %.c $(HEADERS) | $(BUILD)
	clang $(WARN) $(SAN) -c $< -o $@.o
	gcc $(SAN) $@.o -o $@

clean:
	rm -rf ../../build/unikernel
