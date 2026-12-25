CFLAGS ?= -O2
ENC = ../../test/isa_x86_64/enc

.PHONY: check clean
check: build/emit
	./build/emit build/kernel.elf build/trust.sexpr
	python3 verify.py
	@awk 'END{print "emitter_loc="NR}' emit.c

build/emit: emit.c $(ENC)/elf64.h $(ENC)/x64.h
	mkdir -p build
	$(CC) -std=c11 -Wall -Wextra -Werror -pedantic $(CFLAGS) $< -o $@

clean:
	rm -rf build
