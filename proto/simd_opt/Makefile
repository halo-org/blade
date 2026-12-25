CC = gcc
FLAGS = -std=gnu11 -O3 -march=native -Wall -Wextra -Werror
OUT = ../../build/simd_opt

.PHONY: test bench clean

test: $(OUT)/check
	python3 test_lower.py
	$(OUT)/check

bench: test $(OUT)/bench
	$(OUT)/bench

$(OUT)/kernels.S: lower.py
	mkdir -p $(OUT)
	python3 $< > $@.tmp && mv $@.tmp $@

$(OUT)/%: %.c reference.c $(OUT)/kernels.S kernels.h
	$(CC) $(FLAGS) $< reference.c $(OUT)/kernels.S -o $@

clean:
	rm -rf $(OUT)
