CC ?= cc
LINK ?= $(CC)
CFLAGS ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Werror -pedantic $(CFLAGS)
KERNEL = model.h mir.h decode.c check.c safe.c
COMMON = $(addprefix $(OUT)/,decode.o check.o safe.o examples.o)
OUT ?= ../../build/wasm32_tval/$(notdir $(CC))

.PHONY: check bench sanitize clean
check: $(OUT)/test $(OUT)/replay
	cd $(OUT) && ./test $(BENCH) && ./replay && node $(abspath differential.mjs)
	@echo validator_loc=$$(cat $(KERNEL) prove.c | wc -l) checker_loc=$$(cat $(KERNEL) | wc -l)

bench:
	$(MAKE) check BENCH=--bench

sanitize:
	$(MAKE) check OUT=$(OUT)/sanitize CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all'

$(OUT):
	mkdir -p $@

$(OUT)/%.o: %.c model.h mir.h examples.h | $(OUT)
	$(CC) $(FLAGS) -c $< -o $@

$(OUT)/test: $(OUT)/test.o $(OUT)/prove.o $(OUT)/emit.o $(COMMON)
	$(LINK) $(CFLAGS) $^ -o $@

# Independent verification: no lowering or certificate derivation linked.
$(OUT)/replay: $(OUT)/replay.o $(COMMON)
	$(LINK) $(CFLAGS) $^ -o $@

clean:
	rm -rf ../../build/wasm32_tval
