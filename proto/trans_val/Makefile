CC ?= cc
KCC ?= gcc
CFLAGS ?= -O2
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
# Keep the fixture compiler in the validator's integer-only ISA subset.
KFLAGS = -O2 -mtune=generic -mno-red-zone -fno-if-conversion -fno-if-conversion2 \
         -fno-stack-protector -fcf-protection=none -fno-optimize-sibling-calls \
         -fno-tree-vectorize -fno-unroll-loops

.PHONY: test bench clean
test: test.bin
	./test.bin
bench: test.bin
	@echo validator_loc=$$(cat tv.c tv.h | wc -l)
	./test.bin --bench

test.bin: test.c tv.c tv.h kernels.o
	$(CC) $(CFLAGS) $(WARN) test.c tv.c kernels.o -o $@

kernels.o: kernels.c
	$(KCC) $(KFLAGS) -c $< -o $@

clean:
	rm -f test.bin kernels.o
