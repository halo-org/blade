CC ?= cc
CFLAGS ?= -O3
OUT = ../../build/solver_hard/$(notdir $(CC))
BASE = $(OUT)/base
UNIFIED = 460d2ebd9ce2bf3b8f7ff27786ef004e7ef985209230af9982adce6c398a64bb
QUANT = fa35cd02aa1dab57e4e4ea3f79daf1097cac14be120f43c5a34a0df4612ca084
FLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror -I$(BASE) $(CFLAGS)
CHECKER = check.c $(BASE)/check.c $(BASE)/kernel.c
TRUSTED = suite.c $(BASE)/vc.c $(CHECKER)
SOLVER = proof.c $(BASE)/match.c $(BASE)/solve.c

.PHONY: check bench clean sanitize models cross
check: bench
	$(OUT)/bench --tamper
	@if nm $(OUT)/replay | grep -E ' (prove|solve|discharge)$$'; then exit 1; fi
	@head -c -1 $(OUT)/proofs.bin | $(OUT)/replay >/dev/null 2>&1 && exit 1 || test $$? = 1
	@(cat $(OUT)/proofs.bin; printf x) | $(OUT)/replay >/dev/null 2>&1 && exit 1 || test $$? = 1

bench: $(OUT)/bench $(OUT)/replay
	$(OUT)/bench $(OUT)/proofs.bin
	$(OUT)/replay <$(OUT)/proofs.bin
	@awk 'END{print "solver_loc="NR}' $(SOLVER) $(BASE)/vc.c $(BASE)/blade.h $(BASE)/quant.h hard.h
	@awk 'END{print "checker_loc="NR}' $(CHECKER)

# Build against the original local git objects. T52's private predicate
# helper is renamed to avoid P1_13's newly public word predicate symbol.
$(BASE)/ready: Makefile
	mkdir -p $(BASE)
	git -C ../.. archive $(UNIFIED):proto/solver_unified blade.h vc.c solve.c check.c | tar xC $(BASE)
	git -C ../.. archive $(QUANT):proto/solver_quant quant.h kernel.c match.c | tar xC $(BASE)
	sed -i 's/predicate(/cell_predicate(/g' $(BASE)/kernel.c
	touch $@

$(OUT)/bench: bench.c proof.c hard.h suite.c check.c $(BASE)/ready
	$(CC) $(FLAGS) $< $(TRUSTED) $(SOLVER) -o $@

$(OUT)/replay: replay.c hard.h suite.c check.c $(BASE)/ready
	$(CC) $(FLAGS) $< $(TRUSTED) -o $@

models: bench
	$(OUT)/replay --models <$(OUT)/proofs.bin

cross:
	$(MAKE) CC=gcc check
	$(MAKE) CC=clang check
	../../build/solver_hard/gcc/replay <../../build/solver_hard/clang/proofs.bin
	../../build/solver_hard/clang/replay <../../build/solver_hard/gcc/proofs.bin
	cmp ../../build/solver_hard/gcc/proofs.bin ../../build/solver_hard/clang/proofs.bin

sanitize:
	$(MAKE) OUT=$(OUT)/san CFLAGS='-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all' check

clean:
	rm -rf $(OUT)
