T20 = ../auto_solver
CFLAGS ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Werror -Wpedantic -I$(T20) $(CFLAGS)
CHECK = kernel.c suite.c $(T20)/vc.c $(T20)/check.c quant.h stream.h $(T20)/blade.h
SEARCH = match.c $(T20)/solve.c

.PHONY: check bench clean
check: build/test bench
	./build/test

bench: build/bench build/replay
	./build/bench build/proofs.bin
	./build/replay < build/proofs.bin
	@awk 'END{print "solver_loc="NR}' $(T20)/solve.c $(T20)/vc.c $(T20)/blade.h quant.h match.c
	@awk 'END{print "checker_loc="NR}' $(T20)/check.c kernel.c
	@wc -l kernel.c match.c quant.h

build/bench build/test: build/%: %.c $(SEARCH) $(CHECK) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/replay: replay.c $(CHECK) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build:
	mkdir -p build

clean:
	rm -rf build
