CC ?= cc
CFLAGS ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror $(CFLAGS)
PROGRAMS = build/test build/bench build/replay
COMMON = blade.h vc.c check.c

.PHONY: all check bench clean
all: $(PROGRAMS)

build:
	mkdir -p $@

build/test: test.c solve.c $(COMMON) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/bench: bench.c suite.c solve.c $(COMMON) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/replay: replay.c suite.c $(COMMON) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

check: build/test bench
	./build/test

bench: build/bench build/replay
	wc -l solve.c vc.c blade.h check.c
	./build/bench build/certificates.bin
	./build/replay < build/certificates.bin

clean:
	rm -rf build
