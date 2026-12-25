CC ?= cc
KCC ?= gcc
CFLAGS ?= -O2
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
# Keep the fixture compiler in the validator's integer-only ISA subset.
KFLAGS = -mtune=generic -mno-red-zone -fno-if-conversion -fno-if-conversion2 \
         -fno-stack-protector -fcf-protection=none -fno-optimize-sibling-calls \
         -fno-tree-vectorize -fno-tree-loop-distribute-patterns -fno-unroll-loops

.PHONY: test bench clean
test: O2.bin O3.bin
	./O2.bin
	./O3.bin
bench: O2.bin O3.bin
	@echo validator_loc=$$(cat validator.c checker.c internal.h tv.h | wc -l) \
	      checker_loc=$$(cat checker.c internal.h tv.h | wc -l) \
	      search_loc=$$(wc -l <validator.c)
	./O2.bin --bench
	./O3.bin --bench

O%.bin: test.c corpus.h validator.c checker.c internal.h tv.h kernels-O%.o
	$(CC) $(CFLAGS) $(WARN) test.c validator.c checker.c kernels-O$*.o -o $@

kernels-O%.o: kernels.c
	$(KCC) -O$* $(KFLAGS) -c $< -o $@

clean:
	rm -f O2.bin O3.bin kernels-O2.o kernels-O3.o
