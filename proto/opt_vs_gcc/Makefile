CFLAGS ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Werror -pedantic $(CFLAGS)
CORE = mir.c scalar.c loops.c quick.c sha.c release.c
HEADERS = backend.h compiler.h internal.h x64.h elf64.h simd.h
REF = ../../bench/ref_c

.PHONY: all check bench clean
all: build/release

build:
	mkdir -p $@

build/release: main.c $(CORE) $(HEADERS) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/check: check.c $(CORE) $(HEADERS) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/time: $(REF)/compile.c $(REF)/timer.h | build
	$(CC) $(FLAGS) $< -o $@

check: build/release build/check
	./build/check
	python3 bench.py check

bench: check build/time
	python3 bench.py bench

clean:
	rm -rf build
