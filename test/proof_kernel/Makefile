BUILD := ../../build/proof_kernel
CONFIG ?= local
OUT := $(BUILD)/$(CONFIG)
OPT ?= -O3
WARN := -std=c11 -Wall -Wextra -Wpedantic -Werror
FREE := -ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables
LINK := -static -nostdlib -s -Wl,--build-id=none,-z,noseparate-code,-z,nosectionheader
TCB := kernel.h kernel.c replay.c main.c
OBJ := $(OUT)/kernel.o $(OUT)/replay.o
FIXTURES := fixtures.h traces.h kernel.h
BIN := $(OUT)/kernel
TEST := $(OUT)/test
PROJECT := $(OUT)/projections
MODULES := $(addprefix ../../src/,lex.blade parse.blade check.blade mir.blade vcgen.blade kernel.blade)
GCC := CONFIG=gcc CC=gcc OPT=-O3
CLANG := CONFIG=clang CC=clang OPT=-O3
SAN := CONFIG=sanitize CC=gcc OPT='-O1 -g1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'

# The default compact build spends its size budget on the hot proof loop.
COMPACT := CONFIG=compact CC=gcc
ifeq ($(CONFIG),compact)
$(OUT)/kernel.o: override OPT := -O2
$(OUT)/replay.o $(OUT)/main.o: override OPT := -Os
PREFIX :=
else
PREFIX := $(CONFIG)_
endif

.DELETE_ON_ERROR:
.PHONY: check bench clean sanitize run static measure

check:
	@awk 'NF {n++} END {print "tcb_loc=" n; exit (n>500)}' $(TCB)
	$(MAKE) static $(COMPACT)
	$(MAKE) static $(GCC)
	$(MAKE) static $(CLANG)
	$(MAKE) sanitize
	../../bootstrap.sh "$(abspath $(BUILD))/compiler"
	$(BUILD)/compiler/blade1 --internal-dev $(MODULES) query.blade -o $(BUILD)/query-dev
	$(BUILD)/compiler/blade_rel build $(MODULES) query.blade -o $(BUILD)/query-release
	$(MAKE) -C ../elf_audit native-check BUILD=$(BUILD)/native COMPILER=$(BUILD)/compiler \
	    QUERY_IMAGES="$(BUILD)/query-dev $(BUILD)/query-release"
	$(BUILD)/query-dev <$(BUILD)/gcc/queries >$(BUILD)/dev.answers
	$(BUILD)/query-release <$(BUILD)/clang/queries >$(BUILD)/release.answers
	cmp $(BUILD)/gcc/queries $(BUILD)/clang/queries
	cmp $(BUILD)/gcc/answers $(BUILD)/dev.answers
	cmp $(BUILD)/clang/answers $(BUILD)/release.answers
	cmp $(BUILD)/sanitize/answers $(BUILD)/dev.answers
	cmp $(BUILD)/compact/answers $(BUILD)/release.answers
	head -c -1 $(BUILD)/gcc/queries | $(BUILD)/query-release >/dev/null; test $$? -eq 1
	@echo projection_replay=2

sanitize:
	ASAN_OPTIONS=detect_leaks=1 $(MAKE) run $(SAN)
	@echo sanitizer_clean=1

bench: check
	$(MAKE) measure $(COMPACT)
	$(MAKE) measure $(GCC)
	$(MAKE) measure $(CLANG)

$(OUT):
	mkdir -p $@

$(OUT)/%.o: %.c kernel.h Makefile | $(OUT)
	$(CC) $(WARN) $(OPT) $(FREE) -c $< -o $@

$(BIN): $(OBJ) $(OUT)/main.o
	$(CC) $(LINK) $^ -o $@

$(TEST): test.c lea.S $(FIXTURES) $(OBJ)
	$(CC) $(WARN) $(OPT) test.c lea.S $(OBJ) -o $@

$(OUT)/bench: bench.c $(FIXTURES) $(OBJ)
	$(CC) $(WARN) $(OPT) bench.c $(OBJ) -o $@

$(PROJECT): projections.c Makefile | $(OUT)
	$(CC) $(WARN) $(OPT) $< -o $@

run: $(TEST) $(PROJECT)
	$(TEST)
	$(PROJECT) $(OUT)/queries $(OUT)/answers

# The theorem is separate from the certificate. Exit 1 rejects a proof;
# exit 2 rejects malformed theorem files or inputs beyond the byte limit.
static: run $(BIN)
	@size=$$(stat -c%s $(BIN)); echo $(PREFIX)static_elf_bytes=$$size; \
	    test $(CONFIG) != compact || test $$size -lt 10000
	@for obj in $(OBJ); do \
	    symbols=$$(nm -u $$obj) && test -z "$$symbols" || exit 1; done
	$(TEST) $(OUT)/goal > $(OUT)/proof
	$(BIN) 3<$(OUT)/goal <$(OUT)/proof
	$(BIN) 3<$(OUT)/goal </dev/null; test $$? -eq 1
	$(BIN) 3<$(OUT)/proof <$(OUT)/proof; test $$? -eq 2
	(cat $(OUT)/proof; echo x) | $(BIN) 3<$(OUT)/goal; test $$? -eq 1
	head -c 262145 /dev/zero | $(BIN) 3<$(OUT)/goal; test $$? -eq 2
	$(TEST) $(OUT)/circuit wide > $(OUT)/trace
	$(BIN) wide 3<$(OUT)/circuit <$(OUT)/trace
	head -c -1 $(OUT)/trace | $(BIN) wide 3<$(OUT)/circuit; test $$? -eq 1
	head -c -4 $(OUT)/trace | $(BIN) wide 3<$(OUT)/circuit; test $$? -eq 1

measure: $(OUT)/bench
	$(OUT)/bench "$(PREFIX)"

clean:
	rm -rf $(BUILD)
