BUILD ?= ../../build/beat_gcc
CFLAGS ?= -std=c11 -O3 -pedantic -Wall -Wextra -Werror
REF = ../../bench/ref_c
# T24 encoder, also vendored by the ISA tests. Override for the T24 branch.
ENC ?= ../../test/isa_x86_64/enc
SRC = emit.c sort.c sha.c

.DELETE_ON_ERROR:
.PHONY: all test bench tune sanitize
all: $(BUILD)/quicksort $(BUILD)/sha256 $(BUILD)/scalar

$(BUILD)/emit: $(SRC) emit.h $(ENC)/x64.h $(ENC)/elf64.h $(BUILD)/constants.h
	$(CC) $(CFLAGS) -I$(ENC) -I$(BUILD) $(SRC) -o $@

$(BUILD)/constants.h: $(REF)/sha256.c
	mkdir -p $(BUILD)
	sed -n '/const uint32_t k\[64\]/,/};/p; /const uint32_t initial\[/,/};/p' $< > $@

$(BUILD)/%: $(BUILD)/emit
	$< $* bench > $@
	chmod +x $@

test: all
	python3 test.py $(BUILD)

bench tune: all
	python3 bench.py $(BUILD) $@

sanitize:
	$(MAKE) test BUILD=$(BUILD)/san CFLAGS='$(CFLAGS) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all'
