CC ?= cc
CONFIG ?= local
CFLAGS ?= -O3
FLAGS := -std=c11 -Wall -Wextra -Werror -Wpedantic $(CFLAGS)
BUILD := ../../build/compile_scale
OUT := $(BUILD)/$(CONFIG)
S1 := ../../grammar/tool
X64 := ../../test/isa_x86_64/enc
SOURCES := main.c generate.c lower.c prove.c emit.c $(S1)/parse.c $(S1)/format.c
HEADERS := scale.h $(S1)/s1.h $(S1)/table.h

.DELETE_ON_ERROR:
.PHONY: all check test bench clean run
all: $(OUT)/scale

$(OUT):
	mkdir -p $@

$(OUT)/sse2.o: simd.c $(HEADERS) | $(OUT)
	$(CC) $(FLAGS) -msse2 -mno-avx -c $< -o $@

$(OUT)/avx2.o: simd.c $(HEADERS) | $(OUT)
	$(CC) $(FLAGS) -mavx2 -c $< -o $@

$(OUT)/scale: $(SOURCES) $(HEADERS) $(X64)/x64.h $(X64)/elf64.h $(OUT)/sse2.o $(OUT)/avx2.o
	$(CC) $(FLAGS) -mno-avx $(filter %.c %.o,$^) -o $@

run: $(OUT)/scale
	sh test.sh $<
	sh bench.sh $< build

check:
	$(MAKE) run CONFIG=gcc CC=gcc CFLAGS=-O3
	$(MAKE) run CONFIG=clang CC=clang CFLAGS=-O3
	$(MAKE) run CONFIG=sanitize CC=gcc CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all'

test: check
bench: $(OUT)/scale
	sh bench.sh $< bench

clean:
	rm -rf $(BUILD)
