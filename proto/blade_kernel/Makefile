CC = gcc
OUT = ../../build/blade_kernel
T20 ?= ../auto_solver
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
FREE = -ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables
LINK = -static -nostdlib -s -Wl,--build-id=none,-z,noseparate-code,-z,nosectionheader
TCB = kernel.h kernel.c replay.c main.c
OBJ = $(OUT)/kernel.o $(OUT)/replay.o
BIN = $(OUT)/kernel
TEST = $(OUT)/test
ifneq ($(findstring clang,$(CC)),)
OPT ?= -Oz
else
OPT ?= -Os
$(OUT)/kernel.o: OPT = -O2
endif

.PHONY: all check test bench sanitize solver-check clean
all: bench
$(OUT):
	mkdir -p $@
$(OUT)/%.o: %.c kernel.h | $(OUT)
	$(CC) $(WARN) $(OPT) $(FREE) -c $< -o $@
$(BIN): $(OBJ) $(OUT)/main.o
	$(CC) $(LINK) $^ -o $@
$(TEST): test.c fixtures.h traces.h lea.S $(OBJ)
	$(CC) $(WARN) -O2 test.c lea.S $(OBJ) -o $@
$(OUT)/bench: bench.c fixtures.h traces.h $(OBJ)
	$(CC) $(WARN) -O2 bench.c $(OBJ) -o $@
test: check
check: $(TEST) $(BIN)
	@awk 'NF {n++} END {print "tcb_loc=" n; exit (n>500)}' $(TCB)
	@size=$$(stat -c%s $(BIN)); echo static_elf_bytes=$$size; test $$size -lt 10000
	@test -z "$$(nm -u $(OUT)/kernel.o)$$(nm -u $(OUT)/replay.o)"
	$(TEST)
	$(TEST) $(OUT)/goal > $(OUT)/proof
	$(BIN) 3<$(OUT)/goal <$(OUT)/proof
	$(BIN) 3<$(OUT)/goal </dev/null; test $$? -eq 1
	$(BIN) 3<$(OUT)/proof <$(OUT)/proof; test $$? -eq 2
	(cat $(OUT)/proof; echo x) | $(BIN) 3<$(OUT)/goal; test $$? -eq 1
	head -c 262145 /dev/zero | $(BIN) 3<$(OUT)/goal; test $$? -eq 2
	$(TEST) $(OUT)/circuit wide > $(OUT)/trace
	$(BIN) wide 3<$(OUT)/circuit <$(OUT)/trace
	head -c -1 $(OUT)/trace | $(BIN) wide 3<$(OUT)/circuit; test $$? -eq 1
bench: check $(OUT)/bench
	$(OUT)/bench
sanitize: | $(OUT)
	$(CC) $(WARN) -O1 -g1 -fsanitize=address,undefined -fno-sanitize-recover=all kernel.c replay.c test.c lea.S -o $(OUT)/san
	$(OUT)/san
# External integration: T20 points at proto/auto_solver on exp/T20-auto-solver-zerodep.
solver-check: $(OBJ)
	$(CC) $(WARN) -O2 -I$(T20) solver_test.c $(T20)/vc.c $(T20)/suite.c $(T20)/check.c $(T20)/solve.c $(OBJ) -o $(OUT)/solver
	$(OUT)/solver
clean:
	rm -rf $(OUT)
