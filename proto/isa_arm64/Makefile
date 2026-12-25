export LC_ALL = C
CC ?= cc
CLANG ?= clang
OUT ?= ../../build/isa_arm64
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
SOURCES = encode.c model.c test.c

.PHONY: test bench oracle

test bench: oracle
	$(CC) $(WARN) -O3 -ffreestanding -fno-builtin -r -nostdlib encode.c model.c -o $(OUT)/core.o
	test -z "$$(nm -u $(OUT)/core.o)"
	$(CC) $(WARN) -O3 $(SOURCES) -o $(OUT)/test
	$(CLANG) $(WARN) -O2 $(SOURCES) -o $(OUT)/clang-test
	$(CC) $(WARN) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all $(SOURCES) -o $(OUT)/san
	cd $(OUT) && ./test && ./clang-test && ./san
	cd $(OUT) && chmod +x hello.elf fib.elf sum.elf && sh $(CURDIR)/check_elf.sh
	@echo encoder_loc=$$(wc -l < encode.c) model_loc=$$(wc -l < model.c) shared_header_loc=$$(wc -l < a64.h)

oracle: | $(OUT)
	$(CC) $(WARN) -O2 oracle.c encode.c -o $(OUT)/oracle
	$(OUT)/oracle > $(OUT)/oracle.s
	$(CLANG) --target=aarch64-linux-gnu -c $(OUT)/oracle.s -o $(OUT)/oracle.o
	readelf -r $(OUT)/oracle.o | grep -q 'no relocations'
	readelf -x .text $(OUT)/oracle.o | grep '^  0x' > $(OUT)/clang.hex
	readelf -x .expected $(OUT)/oracle.o | grep '^  0x' > $(OUT)/blade.hex
	diff -u $(OUT)/clang.hex $(OUT)/blade.hex

$(OUT):
	mkdir -p $@
