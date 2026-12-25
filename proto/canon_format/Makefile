CC ?= cc
CFLAGS ?= -O3
TOOL = ../../grammar/tool
WARN = -std=c11 -Wall -Wextra -Werror -pedantic -I$(TOOL)
OUT ?= ../../build/canon_format/$(notdir $(CC))
COMMON = check.c format.c $(TOOL)/parse.c canon.h $(TOOL)/s1.h $(TOOL)/table.h
CORPUS = ../../grammar/examples/*.blade ../../bench/blade/*.blade

.PHONY: test check bench sanitize clean
check: $(OUT)/canon $(OUT)/test
	sh check.sh $(OUT)/canon
	$(OUT)/test $(TIMING) $(CORPUS)
	@echo formatter_loc=$$(cat main.c canon.h format.c | wc -l) checker_loc=$$(wc -l <check.c)

test: check
bench:
	$(MAKE) check TIMING=--bench
sanitize:
	$(MAKE) check CC=gcc OUT=$(OUT)/sanitize CFLAGS='-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all'

$(OUT):
	mkdir -p $@

$(OUT)/canon: main.c $(COMMON) | $(OUT)
	$(CC) $(WARN) $(CFLAGS) $(filter %.c,$^) -o $@

$(OUT)/test: test.c $(COMMON) | $(OUT)
	$(CC) $(WARN) $(CFLAGS) $(filter %.c,$^) -o $@

clean:
	rm -rf ../../build/canon_format
