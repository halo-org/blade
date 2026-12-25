CC ?= cc
CFLAGS ?= -O2
WARN = -std=c11 -Wall -Wextra -Werror -pedantic

.PHONY: test bench clean
test: simd.bin
	./simd.bin
bench: simd.bin
	@echo validator_loc=$$(cat validator.c checker.c simd.h | wc -l) \
	      checker_loc=$$(cat checker.c simd.h | wc -l) emitter_loc=$$(wc -l <emit.c)
	./simd.bin --bench

simd.bin: test.c validator.c checker.c emit.c simd.h
	$(CC) $(CFLAGS) $(WARN) -mfma -ffp-contract=off -fno-tree-vectorize test.c validator.c checker.c emit.c -o $@
clean:
	rm -f simd.bin
