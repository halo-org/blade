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
TUNED := tuned.c $(CORE)
PROGRAMS := byte_scan simd_dot quicksort sha256
IMAGES := $(PROGRAMS:%=$(BUILD)/tuned-%.elf)
BENCH := ../../bench/blade
MODULES := $(addprefix ../../src/,lex.blade parse.blade check.blade mir.blade opt.blade x64.blade elf64.blade tval.blade)

.DELETE_ON_ERROR:
.PHONY: all check test bench sanitize clean tuned-images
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

$(BUILD)/tuned-gcc $(BUILD)/tuned-clang: $(TUNED) $(HEADERS) | $(BUILD)
	$(@F:tuned-%=%) $(WARN) $(CFLAGS) $(TUNED) -o $@

$(BUILD)/tuned-san: $(TUNED) $(HEADERS) | $(BUILD)
	gcc $(WARN) $(SAN) $(TUNED) -o $@

# Compile fresh images, but never execute the optional ISA paths on the host.
tuned-images: | $(BUILD)
	../../bootstrap.sh "$(abspath $(BUILD))/compiler"
	@set -e; for p in $(PROGRAMS); do \
	    $(BUILD)/compiler/blade_rel --internal-release $(BENCH)/$$p.blade \
	        $(BENCH)/native/$$p.blade $(BENCH)/lib/*.blade -o $(BUILD)/tuned-$$p.elf; \
	    $(BUILD)/compiler/blade1 verify $(BUILD)/tuned-$$p.elf; \
	done

sanitize: $(BUILD)/san $(FIXTURES) $(BUILD)/peak $(BUILD)/tuned-san tuned-images
	$(BUILD)/tuned-san $(IMAGES) $(BUILD)/san.cases
	python3 $(TEST) $(BUILD)/san $(BUILD)

check: $(BUILD)/gcc $(BUILD)/clang $(BUILD)/tuned-gcc $(BUILD)/tuned-clang sanitize
	$(BUILD)/tuned-gcc $(IMAGES) $(BUILD)/gcc.cases
	$(BUILD)/tuned-clang $(IMAGES) $(BUILD)/clang.cases
	cmp $(BUILD)/gcc.cases $(BUILD)/clang.cases
	cmp $(BUILD)/gcc.cases $(BUILD)/san.cases
	$(BUILD)/compiler/blade1 --internal-dev $(MODULES) replay.blade -o $(BUILD)/replay-dev
	$(BUILD)/compiler/blade_rel --internal-release $(MODULES) replay.blade -o $(BUILD)/replay-release
	$(BUILD)/replay-dev <$(BUILD)/gcc.cases
	$(BUILD)/replay-release <$(BUILD)/clang.cases
	@echo tuned_replay=2
	python3 $(TEST) $(BUILD)/gcc $(BUILD)
	python3 $(TEST) $(BUILD)/clang $(BUILD)

test: check

bench: check $(BUILD)/bench
	@echo auditor_loc=$$(cat $(AUDIT) | wc -l)
	$(BUILD)/bench $(BUILD)/BENCH.elf

clean:
	rm -rf $(BUILD)
