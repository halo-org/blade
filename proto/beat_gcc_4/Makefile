CC ?= cc
CFLAGS ?= -O2
# Prefer the in-tree encoder after integration. Until then, use the exact
# headers from the T51 task branch, without modifying the working tree.
ENC ?= ../enc_elf64
T51 ?= 5ab664c593a8a756af3b1dd93d37f2b3f7c42b27562d2b160de95b82406d885d
HEADERS = build/x64.h build/elf64.h build/simd.h

.PHONY: all bench check clean tune
all: build/emit
	./build/emit

build:
	mkdir -p $@

build/%.h: | build
	@if test -f $(ENC)/$*.h; then cp $(ENC)/$*.h $@; else \
	  git show $(T51):proto/enc_elf64/$*.h > $@.tmp && mv $@.tmp $@; fi

build/emit: emit.c vectors.h parse.h tree.h $(HEADERS)
	$(CC) -Ibuild -std=c11 -Wall -Wextra -Werror -Wpedantic $(CFLAGS) $< -o $@

check: bench
	python3 test.py

bench: all
	python3 bench.py

tune: build/emit
	python3 tune.py
	./build/emit

clean:
	rm -rf build
