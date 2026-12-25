CC ?= cc
BUILD ?= ../../build/mach_verify
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
FIXFLAGS = -O2 -ffreestanding -nostdlib -static -no-pie -fno-pie -fno-stack-protector \
           -fcf-protection=none -fno-asynchronous-unwind-tables -Wl,--build-id=none,-Tdata=0x600000
CASES = FRAME NESTED PATHS CLEAR PUBLIC_MEM PUBLIC_INDIRECT PUBLIC_DIV DATA_FLOW \
        SECRET_MEM OVERLAP SPILL CROSS_CALL ADDRESS BASE_ADDRESS INDIRECT_CALL INDIRECT_JMP \
        DIVISOR DIVIDEND CARRY BRANCH_FAR SELECT_SAFE SELECT_BRANCH DYNAMIC CYCLE MUTUAL \
        INVALID_POP UNBALANCED_PATH RETURN_WRITE LOOP UNMODELED INEXACT_PATH BENCH
FIXTURES = $(CASES:%=$(BUILD)/%.elf)

.PHONY: all test bench sanitize clean fixtures
.DELETE_ON_ERROR:
all: test bench
fixtures: $(FIXTURES)

test: fixtures $(BUILD)/check $(BUILD)/verify.o
	cd $(BUILD) && ./check

bench: test
	@echo verifier_loc=$$(cat verify.h decode.h verify.c | wc -l)
	cd $(BUILD) && ./check bench

$(BUILD):
	mkdir -p $@

$(BUILD)/SELECT_SAFE.elf: fixture.S select.c | $(BUILD)
	gcc $(FIXFLAGS) -DSELECT $^ -o $@

$(BUILD)/SELECT_BRANCH.elf: fixture.S select.c | $(BUILD)
	gcc $(FIXFLAGS) -DSELECT -fno-if-conversion -fno-if-conversion2 $^ -o $@

$(BUILD)/%.elf: fixture.S | $(BUILD)
	gcc $(FIXFLAGS) -D$* $< -o $@

$(BUILD)/verify.o: verify.c verify.h decode.h | $(BUILD)
	$(CC) $(WARN) -O3 -ffreestanding -fno-stack-protector -c $< -o $@
	@nm -u $@ >$(BUILD)/undefined && test ! -s $(BUILD)/undefined

$(BUILD)/check: verify.c verify.h decode.h check.c | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) verify.c check.c -o $@

sanitize:
	$(MAKE) test BUILD=$(BUILD)/san CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all'

clean:
	rm -rf $(BUILD)
