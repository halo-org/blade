CC ?= cc
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
SRC = solver.c checker.c test.c
LOC = awk '!/^[[:space:]]*($$|\/\*|\* )/ {n++} END {print n}'

.PHONY: test bench sanitize clean

test: test.elf
	./test.elf

test.elf: $(SRC) bv.h cases.h
	$(CC) $(WARN) $(CFLAGS) $(SRC) -o $@

bench: test.elf
	@echo "solver_loc=$$($(LOC) solver.c) checker_loc=$$($(LOC) checker.c) shared_loc=$$($(LOC) bv.h)"
	./test.elf bench

sanitize:
	$(CC) $(WARN) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all $(SRC) -o sanitize.elf
	./sanitize.elf

clean:
	rm -f test.elf sanitize.elf
