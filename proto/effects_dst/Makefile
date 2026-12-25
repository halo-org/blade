CC ?= cc
CFLAGS ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Werror -pedantic
OUT = ../../build/effects_dst
RUNTIME = effects.c sim.c wal.c
HEADERS = effects.h sim.h wal.h

.PHONY: all test bench demo clean
all: $(OUT)/dst

$(OUT)/dst: $(RUNTIME) $(HEADERS) main.c
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(FLAGS) $(RUNTIME) main.c -o $@

$(OUT)/test: $(RUNTIME) $(HEADERS) test.c
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(FLAGS) $(RUNTIME) test.c -o $@

test: $(OUT)/test $(OUT)/dst
	$(OUT)/test
	$(OUT)/dst replay 4 > $(OUT)/a
	$(OUT)/dst replay 4 > $(OUT)/b
	cmp $(OUT)/a $(OUT)/b
	$(OUT)/dst replay 18446744073709551615 > /dev/null
	$(OUT)/dst replay 18446744073709551616 2>/dev/null; test $$? -eq 2

bench: $(OUT)/dst
	@awk 'NF { n++ } END { print "runtime_loc=" n }' $(RUNTIME) $(HEADERS)
	$(OUT)/dst bench

demo: $(OUT)/dst
	$(OUT)/dst discover

clean:
	rm -rf $(OUT)
