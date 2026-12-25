CC ?= cc
CFLAGS ?= -O2
ENC = ../../test/isa_x86_64/enc
HEADERS = mini.h sat.h $(ENC)/x64.h $(ENC)/elf64.h

.PHONY: all check bench clean
all: build/emit
	cd build && ./emit

build/emit: emit.c $(HEADERS)
	mkdir -p build
	$(CC) -std=c11 -Wall -Wextra -Werror -Wpedantic $(CFLAGS) -I$(ENC) $< -o $@

bench: all
	python3 bench.py

check: all
	python3 test.py

clean:
	rm -rf build
