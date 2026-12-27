CONFIG ?= local
OPT ?= -O3
BUILD := ../../build/isa_x86_64
OUT := $(BUILD)/$(CONFIG)
CFLAGS := -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Wpedantic -Werror $(OPT)
MODEL := $(addprefix $(OUT)/,x86.o binary32.o linux.o)
ENC := enc/x64.h enc/simd.h enc/elf64.h
GCC := CONFIG=gcc CC=gcc OPT=-O3
CLANG := CONFIG=clang CC=clang OPT=-O3
SAN := CONFIG=sanitize CC=gcc OPT='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'

.DELETE_ON_ERROR:
.PHONY: check test run bench measure clean check-gcc check-clang check-sanitize

check: check-gcc check-clang check-sanitize

check-gcc:
	$(MAKE) run $(GCC)

check-clang:
	$(MAKE) run $(CLANG)

check-sanitize:
	$(MAKE) run $(SAN)

test: check

bench: check
	@awk 'END { print "total_loc=" NR }' *.c *.S enc/*.[ch] model/*.[ch]
	$(MAKE) measure $(GCC)
	$(MAKE) measure $(CLANG)

run: $(OUT)/model-test $(OUT)/verified $(OUT)/bounds $(OUT)/diff $(OUT)/elf-test
	$(OUT)/model-test
	$(OUT)/verified
	$(OUT)/bounds
	$(OUT)/diff 262144
	cd $(OUT) && ./elf-test

measure: $(OUT)/encode $(OUT)/simulate
	$(OUT)/encode
	$(OUT)/simulate

$(OUT):
	mkdir -p $@

$(OUT)/%.o: model/%.c model/x86.h | $(OUT)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/examples.o: enc/examples.c $(ENC) | $(OUT)
	$(CC) $(CFLAGS) -ffreestanding -fno-stack-protector -c $< -o $@

$(OUT)/model-test: model/test.c $(MODEL)
$(OUT)/simulate: model/bench.c $(MODEL)
$(OUT)/diff: diff.c native.S $(MODEL) $(ENC)
$(OUT)/elf-test: elf_test.c $(OUT)/examples.o $(MODEL) $(ENC)
$(OUT)/verified: verified.c $(MODEL) $(ENC)
$(OUT)/bounds: enc/bounds.c $(ENC)
$(OUT)/encode: enc/bench.c $(ENC)
$(addprefix $(OUT)/,model-test verified simulate diff elf-test bounds encode): | $(OUT)
	$(CC) $(CFLAGS) $(filter %.c %.S %.o,$^) -o $@

clean:
	rm -rf $(BUILD)
