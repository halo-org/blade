CC ?= cc
BUILD ?= ../../build/enc_elf64
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
HEADERS = x64.h simd.h elf64.h

.DELETE_ON_ERROR:
.PHONY: all test bench sanitize clean
all: test bench

test: $(BUILD)/native $(BUILD)/verify $(BUILD)/bounds
	cd $(BUILD) && ./bounds && ./verify && ./native

bench: $(BUILD)/bench
	@echo encoder_loc=$$(cat x64.h simd.h | wc -l) elf_emitter_loc=$$(wc -l <elf64.h)
	$(BUILD)/bench

$(BUILD):
	mkdir -p $@

$(BUILD)/examples.o: examples.c $(HEADERS) | $(BUILD)
	$(CC) $(WARN) -O3 -ffreestanding -fno-stack-protector -c $< -o $@
	@nm -u $@ >$(BUILD)/undefined && test ! -s $(BUILD)/undefined

$(BUILD)/native: native.c $(BUILD)/examples.o $(HEADERS)
	$(CC) $(WARN) $(CFLAGS) $< $(BUILD)/examples.o -o $@

$(BUILD)/%: %.c $(HEADERS) | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $< -o $@

sanitize:
	$(MAKE) test BUILD=$(BUILD)/san CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all'

clean:
	rm -rf $(BUILD)
