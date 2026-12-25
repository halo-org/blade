CC ?= cc
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -Wpedantic
BIN = ../../build/kernel_self_verify

.PHONY: check bench sanitize clean
check: $(BIN)-proof $(BIN)-test
	$(BIN)-proof
	$(BIN)-test
	@echo Testing rejection of four kernel mutations:
	@CC='$(CC)' FLAGS='$(WARN) $(CFLAGS)' sh mutations.sh

$(BIN)-proof: proof.c kernel.c kernel.h
	mkdir -p $(@D)
	$(CC) $(WARN) $(CFLAGS) kernel.c proof.c -o $@

$(BIN)-test: test.c kernel.c kernel.h
	mkdir -p $(@D)
	$(CC) $(WARN) $(CFLAGS) kernel.c test.c -o $@

bench: check
	@echo kernel_loc=$$(cat kernel.c kernel.h | wc -l)
	@echo proof_loc=$$(wc -l < proof.c)

sanitize:
	$(MAKE) -B check BIN=$(BIN)-san CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'

clean:
	rm -f $(BIN)-proof $(BIN)-test $(BIN)-san-proof $(BIN)-san-test
