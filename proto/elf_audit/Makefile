CC ?= cc
BUILD ?= ../../build/elf_audit
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
FIXFLAGS = -O2 -ffreestanding -nostdlib -static -no-pie -fno-pie -fno-stack-protector \
           -fcf-protection=none -fno-asynchronous-unwind-tables -Wl,--build-id=none,-Tdata=0x600000
CASES = FRAME NESTED PATHS CLEAR PUBLIC_MEM PUBLIC_INDIRECT PUBLIC_DIV DATA_FLOW \
        SECRET_MEM OVERLAP SPILL CROSS_CALL ADDRESS BASE_ADDRESS INDIRECT_CALL INDIRECT_JMP \
        DIVISOR DIVIDEND CARRY BRANCH_FAR SELECT_SAFE SELECT_BRANCH DYNAMIC CYCLE MUTUAL \
        INVALID_POP UNBALANCED_PATH RETURN_WRITE LOOP UNMODELED INEXACT_PATH BENCH
FIXTURES = $(CASES:%=$(BUILD)/%.elf)

CORE = image.c verify.c digest.c seed.c manifest.c
HEADERS = verify.h decode.h digest.h manifest.h
FREE = -ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables
# Use the GCC sanitizer runtimes for Clang installations without compiler-rt.
ifneq ($(findstring clang,$(CC)),)
SANLIBS ?= -fno-sanitize-link-runtime -lasan -lubsan
endif
LINK = -s -nostdlib -static -Wl,--build-id=none,-z,noseparate-code
.PHONY: all test bench sanitize clean fixtures
.DELETE_ON_ERROR:
all: elf_audit

elf_audit: main.c $(CORE) $(HEADERS)
	$(CC) $(WARN) $(CFLAGS) $(FREE) $(LINK) main.c $(CORE) -o $@

fixtures: $(FIXTURES)

$(BUILD):
	mkdir -p $@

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

$(BUILD)/san: main.c $(CORE) $(HEADERS) | $(BUILD)
	$(CC) $(WARN) -DHOSTED -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all main.c $(CORE) $(SANLIBS) -o $@

test: elf_audit fixtures $(BUILD)/peak
	python3 test.py ./elf_audit $(BUILD)

sanitize: $(BUILD)/san fixtures $(BUILD)/peak
	python3 test.py $(BUILD)/san $(BUILD)

bench: test $(BUILD)/bench
	@echo auditor_loc=$$(cat main.c $(CORE) $(HEADERS) | wc -l)
	$(BUILD)/bench $(BUILD)/BENCH.elf

clean:
	rm -rf $(BUILD) elf_audit
