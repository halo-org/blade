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
.PHONY: check test run bench measure clean

check:
	$(MAKE) run $(GCC)
	$(MAKE) run $(CLANG)
	$(MAKE) run $(SAN)

test: check

bench: check
	@awk 'END { print "model_loc=" NR }' model/x86.[ch] model/binary32.c model/linux.c
	@awk 'END { print "encoder_loc=" NR }' $(ENC)
	@awk 'END { print "total_loc=" NR }' *.c *.h *.S enc/*.[ch] model/*.[ch]
	$(MAKE) measure $(GCC)
	$(MAKE) measure $(CLANG)

run: $(OUT)/model-test $(OUT)/bounds $(OUT)/diff $(OUT)/elf-test
	$(OUT)/model-test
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

$(OUT)/model-test: model/test.c $(MODEL)
	$(CC) $(CFLAGS) $^ -o $@

$(OUT)/simulate: model/bench.c $(MODEL)
	$(CC) $(CFLAGS) $^ -o $@

$(OUT)/diff: diff.c native.S host.h $(MODEL) $(ENC)
	$(CC) $(CFLAGS) diff.c native.S $(MODEL) -o $@

$(OUT)/examples.o: enc/examples.c $(ENC) | $(OUT)
	$(CC) $(CFLAGS) -ffreestanding -fno-stack-protector -c $< -o $@

$(OUT)/elf-test: elf_test.c host.h $(OUT)/examples.o $(MODEL) $(ENC)
	$(CC) $(CFLAGS) $< $(OUT)/examples.o $(MODEL) -o $@

$(OUT)/bounds: enc/bounds.c $(ENC) | $(OUT)
	$(CC) $(CFLAGS) $< -o $@

$(OUT)/encode: enc/bench.c $(ENC) | $(OUT)
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -rf $(BUILD)
