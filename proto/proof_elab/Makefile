CFLAGS ?= -std=c11 -O3 -Wall -Wextra -Werror -pedantic
B := ../../build/proof_elab
K := kernel.c theorems.c

.PHONY: all test bench clean
all: $(B)/elab $(B)/check

$(B):
	mkdir -p $@

$(B)/elab: $(K) elab.c compile.c elab.h kernel.h | $(B)
	$(CC) $(CFLAGS) $(filter %.c,$^) -o $@

$(B)/check: $(K) check.c kernel.h | $(B)
	$(CC) $(CFLAGS) $(filter %.c,$^) -o $@

$(B)/statements.o: theorems.c kernel.h | $(B)
	$(CC) $(CFLAGS) -Dstatement=original -c $< -o $@

$(B)/test: kernel.c elab.c test.c $(B)/statements.o elab.h kernel.h | $(B)
	$(CC) $(CFLAGS) $(filter %.c %.o,$^) -o $@

$(B)/bench: $(K) elab.c bench.c elab.h kernel.h | $(B)
	$(CC) $(CFLAGS) $(filter %.c,$^) -o $@

test: all $(B)/test
	$(B)/elab < proofs > $(B)/proof.bin
	$(B)/check < $(B)/proof.bin
	$(B)/test < proofs

bench: $(B)/bench
	@awk 'NF{n++} END{print "elab_loc="n}' elab.c elab.h compile.c
	@awk 'NF{n++} END{print "kernel_loc="n}' kernel.c kernel.h check.c
	$(B)/bench < proofs

clean:
	rm -rf $(B)
