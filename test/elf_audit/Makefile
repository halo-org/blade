CC ?= cc
CFLAGS ?= -O3
BUILD := ../../build/elf_audit
TEST := ../reference/test_elf_audit.py
WARN := -std=c11 -Wall -Wextra -Werror -pedantic
FREE := -ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables
LINK := -s -nostdlib -static -Wl,--build-id=none,-z,noseparate-code
SAN := -DHOSTED -O1 -g -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all \
       -fno-omit-frame-pointer
FIXFLAGS := -O2 $(FREE) -nostdlib -static -no-pie -fno-pie -fcf-protection=none \
            -Wl,--build-id=none,-Tdata=0x600000
CASES := FRAME DEEP NESTED PATHS CLEAR PUBLIC_MEM PUBLIC_INDIRECT PUBLIC_DIV DATA_FLOW \
         SPILL_CLEAR SPILL_PARTIAL REGISTER_CLEAR REGISTER_PARTIAL SET_BRANCH TAKEN_BRANCH \
         CMOV_ADDRESS DIVIDEND_HIGH SECRET_MEM OVERLAP SPILL CROSS_CALL ADDRESS BASE_ADDRESS \
         INDIRECT_CALL INDIRECT_JMP \
         DIVISOR DIVIDEND CARRY BRANCH_FAR SELECT_SAFE SELECT_BRANCH DYNAMIC CYCLE MUTUAL \
         INVALID_POP UNBALANCED_PATH RETURN_WRITE LOOP UNMODELED INEXACT_PATH BENCH
FIXTURES := $(CASES:%=$(BUILD)/%.elf)
CORE := image.c verify.c digest.c seed.c manifest.c
HEADERS := verify.h decode.h digest.h manifest.h
AUDIT := main.c $(CORE) $(HEADERS)

.DELETE_ON_ERROR:
.PHONY: all check test bench sanitize clean
all: $(BUILD)/elf_audit

$(BUILD):
	mkdir -p $@

$(BUILD)/elf_audit: $(AUDIT) | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $(FREE) $(LINK) main.c $(CORE) -o $@

# Identical C source, with and without GCC if-conversion.
$(BUILD)/SELECT_SAFE.elf: fixture.S select.c | $(BUILD)
	gcc $(FIXFLAGS) -DSELECT $^ -o $@

$(BUILD)/SELECT_BRANCH.elf: fixture.S select.c | $(BUILD)
	gcc $(FIXFLAGS) -DSELECT -fno-if-conversion -fno-if-conversion2 $^ -o $@

$(BUILD)/%.elf: fixture.S | $(BUILD)
	gcc $(FIXFLAGS) -D$* $< -o $@

$(BUILD)/peak: peak.c | $(BUILD)
	$(CC) $(WARN) -O2 $< -o $@

$(BUILD)/bench: bench.c $(CORE) $(HEADERS) | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) bench.c $(CORE) -o $@

$(BUILD)/gcc $(BUILD)/clang: $(AUDIT) | $(BUILD)
	$(@F) $(WARN) $(CFLAGS) $(FREE) $(LINK) main.c $(CORE) -o $@

$(BUILD)/san: $(AUDIT) | $(BUILD)
	gcc $(WARN) $(SAN) main.c $(CORE) -o $@

sanitize: $(BUILD)/san $(FIXTURES) $(BUILD)/peak
	python3 $(TEST) $(BUILD)/san $(BUILD)

check: $(BUILD)/gcc $(BUILD)/clang sanitize
	python3 $(TEST) $(BUILD)/gcc $(BUILD)
	python3 $(TEST) $(BUILD)/clang $(BUILD)

test: check

bench: check $(BUILD)/bench
	@echo auditor_loc=$$(cat $(AUDIT) | wc -l)
	$(BUILD)/bench $(BUILD)/BENCH.elf

clean:
	rm -rf $(BUILD)
