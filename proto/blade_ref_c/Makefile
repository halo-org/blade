CC ?= gcc
OUT = ../../build/blade_ref_c
FLAGS = -std=gnu11 -Wall -Wextra -Werror -ffunction-sections -fdata-sections -I$(OUT)
CFLAGS ?= -O3
SRC = main.c syntax.c lower.c verify.c prove.c elf.c validate.c symbolic.c digest.c
LIB = parse.c mir.c x64.c vc.c solve.c check.c k3.c x86.c linux.c binary32.c tv.c

.PHONY: check test bench clean
blade: $(SRC) common.h ir.h Makefile deps.sh ../../bench/ref_c/sha256.c
	sh deps.sh $(OUT)
	$(CC) $(FLAGS) $(CFLAGS) $(SRC) $(addprefix $(OUT)/,$(LIB)) -Wl,--gc-sections -o $@

$(OUT)/mutation: blade validator_test.c
	$(CC) $(FLAGS) $(CFLAGS) validator_test.c elf.c validate.c symbolic.c \
		$(addprefix $(OUT)/,tv.c x86.c linux.c binary32.c) -o $@

check test: $(OUT)/mutation
	$(OUT)/mutation
	python3 test.py

bench: $(OUT)/mutation
	$(OUT)/mutation
	@awk 'NF {n++} END {print "compiler_total_loc=" n}' $(SRC) common.h ir.h $(OUT)/*.[ch] ../../bench/ref_c/sha256.c ../../bench/ref_c/bench.h
	python3 test.py --bench

clean:
	rm -rf $(OUT) blade
