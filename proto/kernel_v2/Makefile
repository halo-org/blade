BUILD := ../../build/kernel_v2
CONFIG ?= compact
OUT := $(BUILD)/$(CONFIG)
CC = gcc
OPT ?= -Os
WARN := -std=c11 -Wall -Wextra -Werror -pedantic
FREE := -ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables
LINK := -static -nostdlib -s -Wl,--build-id=none,-z,noseparate-code,-z,nosectionheader
TCB := kernel.h kernel.c replay.c main.c
OBJ := $(OUT)/kernel.o $(OUT)/replay.o
BIN := $(OUT)/kernel
TEST := $(OUT)/test
FIXTURES := kernel.h fixtures.h traces.h
GCC := CONFIG=gcc CC=gcc OPT=-O3
CLANG := CONFIG=clang CC=clang OPT=-O3
SAN := CONFIG=san CC=gcc OPT='-O1 -g1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'
# Only the speed profile requires BMI2. Override TARGET= on older machines.
TARGET ?= -mbmi2
FAST := CONFIG=fast CC=gcc OPT='-O3 $(TARGET)'
ifeq ($(CONFIG),fast)
PGO := -fprofile-use
$(OBJ): $(OUT)/trained
endif

.DELETE_ON_ERROR:
.PHONY: all check test run static bench measure sanitize solver-check solve clean
all: check
check: static
	@awk 'NF {n++} END {print "tcb_loc=" n; exit (n>450)}' $(TCB)
	@test $$(stat -c%s $(BIN)) -le 8500
	$(MAKE) static $(GCC)
	$(MAKE) static $(CLANG)
	$(MAKE) static $(FAST)
	$(MAKE) sanitize

test: check
sanitize:
	ASAN_OPTIONS=detect_leaks=1 $(MAKE) run $(SAN)
	@echo sanitizer_clean=1

$(OUT):
	mkdir -p $@

# Train exclusively on the existing correctness tests, never bench.c.
$(OUT)/trained: $(TCB) test.c lea.S $(FIXTURES) Makefile | $(OUT)
	rm -f $(OUT)/*.gcda
	$(CC) $(WARN) $(OPT) $(FREE) -fprofile-generate -c kernel.c -o $(OUT)/kernel.o
	$(CC) $(WARN) $(OPT) $(FREE) -fprofile-generate -c replay.c -o $(OUT)/replay.o
	$(CC) $(WARN) $(OPT) -fprofile-generate test.c lea.S $(OBJ) -o $(OUT)/train
	$(OUT)/train
	rm -f $(OBJ)
	touch $@

$(OUT)/%.o: %.c kernel.h Makefile | $(OUT)
	$(CC) $(WARN) $(OPT) $(FREE) $(if $(filter main.c,$<),,$(PGO)) -c $< -o $@

$(BIN): $(OBJ) $(OUT)/main.o
	$(CC) $(LINK) $^ -o $@

$(TEST): test.c $(FIXTURES) lea.S $(OBJ)
	$(CC) $(WARN) $(OPT) test.c lea.S $(OBJ) -o $@

$(OUT)/property: property.c kernel.h $(OBJ)
	$(CC) $(WARN) $(OPT) property.c $(OBJ) -o $@

$(OUT)/bench: bench.c $(FIXTURES) $(OBJ)
	$(CC) $(WARN) -O3 bench.c $(OBJ) -o $@

run: $(TEST) $(OUT)/property
	$(TEST)
	$(OUT)/property

static: run $(BIN)
	@echo profile=$(CONFIG) static_elf_bytes=$$(stat -c%s $(BIN))
	@for obj in $(OBJ); do symbols=$$(nm -u $$obj) && test -z "$$symbols" || exit 1; done
	$(TEST) $(OUT)/goal > $(OUT)/proof
	$(BIN) 3<$(OUT)/goal <$(OUT)/proof
	$(BIN) 3<$(OUT)/goal </dev/null; test $$? -eq 1
	$(BIN) 3<$(OUT)/proof <$(OUT)/proof; test $$? -eq 2
	(cat $(OUT)/proof; echo x) | $(BIN) 3<$(OUT)/goal; test $$? -eq 1
	head -c 262145 /dev/zero | $(BIN) 3<$(OUT)/goal; test $$? -eq 2
	$(TEST) $(OUT)/circuit wide > $(OUT)/trace
	$(BIN) wide 3<$(OUT)/circuit <$(OUT)/trace
	head -c -1 $(OUT)/trace | $(BIN) wide 3<$(OUT)/circuit; test $$? -eq 1

bench: check
	$(MAKE) measure
	$(MAKE) measure $(GCC)
	$(MAKE) measure $(CLANG)
	$(MAKE) measure $(FAST)

measure: $(OUT)/bench $(BIN)
	@echo profile=$(CONFIG) static_elf_bytes=$$(stat -c%s $(BIN))
	$(OUT)/bench

# Set T20 to proto/auto_solver from origin/exp/T20-auto-solver-zerodep.
# The external producer is not part of the freestanding checker or its TCB.
T20 ?= ../auto_solver
solver-check: solve
	$(MAKE) solve $(GCC)
	$(MAKE) solve $(FAST)
	$(MAKE) solve $(CLANG)
solve: $(OBJ)
	$(CC) $(WARN) -O2 -I$(T20) solver_test.c $(T20)/vc.c $(T20)/suite.c $(T20)/check.c $(T20)/solve.c $(OBJ) -o $(OUT)/solver
	$(OUT)/solver

clean:
	rm -rf $(BUILD)
