CC ?= cc
CFLAGS ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror $(CFLAGS)
COMMON = examples.c examples.h link.c link.h

.PHONY: all check bench clean
all: build/test build/bench

build:
	mkdir -p $@

build/%: %.c $(COMMON) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

check: build/test bench
	./build/test

bench: build/bench
	wc -l link.c link.h
	./build/bench

clean:
	rm -rf build
