CC ?= cc
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
OUT ?= ../../build/trans_val/$(notdir $(CC))
# The native corpus is GCC scalar SysV code at two optimization levels.
# Compile the proposer and independent checker with the requested host CC.
KCC ?= gcc
KFLAGS = -mtune=generic -mno-red-zone -fno-if-conversion -fno-if-conversion2 \
         -fno-stack-protector -fcf-protection=none -fno-optimize-sibling-calls \
         -fno-tree-vectorize -fno-tree-loop-distribute-patterns -fno-unroll-loops
COMMON = checker.c internal.h tv.h corpus.h
BINS = $(OUT)/validate-O2 $(OUT)/validate-O3 $(OUT)/replay-O2 $(OUT)/replay-O3

.PHONY: check test bench sanitize clean
check: $(BINS)
	@set -eu; for opt in O2 O3; do \
	    echo "$(KCC) -$$opt corpus, $(CC) checker"; \
	    stream=$(OUT)/$$opt.tvc; \
	    $(OUT)/validate-$$opt $$stream $(BENCH); \
	    $(OUT)/replay-$$opt <$$stream; \
	    printf x >>$$stream; rc=0; \
	    $(OUT)/replay-$$opt <$$stream || rc=$$?; test $$rc = 2; \
	    rm -f $$stream; \
	done
	@echo validator_loc=$$(cat validator.c checker.c internal.h tv.h | wc -l) \
	      checker_loc=$$(cat checker.c internal.h tv.h | wc -l)

test: check
bench:
	$(MAKE) check BENCH=--bench

sanitize:
	$(MAKE) check CC=gcc OUT=$(OUT)/sanitize CFLAGS='-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all'

$(OUT)/validate-%: test.c validator.c $(COMMON) $(OUT)/kernels-%.o
	$(CC) $(CFLAGS) $(WARN) test.c validator.c checker.c $(OUT)/kernels-$*.o -o $@

$(OUT)/replay-%: replay.c $(COMMON) $(OUT)/kernels-%.o
	$(CC) $(CFLAGS) $(WARN) replay.c checker.c $(OUT)/kernels-$*.o -o $@

$(OUT)/kernels-%.o: kernels.c
	mkdir -p $(OUT)
	$(KCC) -std=c11 -$* $(KFLAGS) -c $< -o $@

clean:
	rm -rf ../../build/trans_val
