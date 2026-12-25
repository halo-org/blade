CC ?= cc
OUT = ../../build/proptest_gate
GRAMMAR = ../../grammar/tool
SRC = gate.c specs.c test.c $(GRAMMAR)/parse.c
ENGINE = gate.h gate.c specs.h specs.c
FLAGS = -std=c11 -Wall -Wextra -Werror -pedantic -I$(GRAMMAR) -ffunction-sections -fdata-sections -Wl,--gc-sections

.PHONY: test check bench sanitize clean
test check: $(OUT)/gate
	$<
bench: $(OUT)/gate
	@awk 'NF {n++} END {print "engine_loc=" n}' $(ENGINE)
	$< bench
$(OUT):
	mkdir -p $@
$(OUT)/gate: $(SRC) $(ENGINE) $(GRAMMAR)/s1.h $(GRAMMAR)/table.h ../../bench/ref_c/sha256.c ../../bench/ref_c/bench.h | $(OUT)
	$(CC) $(FLAGS) -O3 $(SRC) -o $@
sanitize: | $(OUT)
	$(CC) $(FLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all $(SRC) -o $(OUT)/san
	$(OUT)/san
clean:
	rm -rf $(OUT)
