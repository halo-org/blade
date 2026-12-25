CC ?= cc
CFLAGS ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror $(CFLAGS)
OUT ?= build
COMMON = blade.h vc.c check.c
CORPUS = suite.c corpus.h cases.h

.PHONY: all check bench clean sloc gcc clang sanitize matrix
all: $(OUT)/test $(OUT)/bench $(OUT)/replay

$(OUT):
	mkdir -p $@

$(OUT)/test: test.c solve.c $(COMMON) cases.h | $(OUT)
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

$(OUT)/bench: bench.c solve.c $(COMMON) $(CORPUS) | $(OUT)
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

# The verifier gets its VC definitions from suite.c. No solver linkage.
$(OUT)/replay: replay.c $(COMMON) $(CORPUS) | $(OUT)
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

sloc:
	@for file in solve.c vc.c blade.h check.c replay.c; do \
	  n=$$(awk 'in_comment { if (/[*]\//) in_comment=0; next } \
	    /^[[:space:]]*\/[*]/ { if (!/[*]\//) in_comment=1; next } \
	    NF { n++ } END { print n }' $$file); echo "$$file $$n SLOC"; \
	  if [ "$$file" = check.c ]; then test $$n -le 300 || exit 1; fi; done

bench: $(OUT)/bench $(OUT)/replay sloc
	$(OUT)/bench > $(OUT)/certs.bin
	$(OUT)/replay < $(OUT)/certs.bin

check: $(OUT)/test bench
	$(OUT)/test
	$(OUT)/bench --proofs > $(OUT)/proofs.bin
	$(OUT)/replay --proofs < $(OUT)/proofs.bin
	@set -e; cd $(OUT); \
	  reject() { status=0; ./replay "$$@" || status=$$?; test $$status -eq 1; }; \
	  reject < proofs.bin; \
	  reject --proofs < certs.bin; \
	  head -c -1 certs.bin | reject; \
	  (cat certs.bin; echo x) | reject; \
	  (printf '\377\377\377\377'; tail -c +5 certs.bin) | reject; \
	  (head -c 4 certs.bin; printf '\0\0\0\0'; tail -c +9 certs.bin) | reject; \
	  echo 'Rejected wrong stream modes, truncation, suffix, forged length and invalid opcode'

gcc clang:
	$(MAKE) check OUT=build/$@ CC=$@ CFLAGS=-O3

sanitize:
	ASAN_OPTIONS=exitcode=99 UBSAN_OPTIONS=exitcode=99 $(MAKE) check OUT=build/sanitize CC=gcc \
	  CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all'

matrix: gcc clang sanitize
	build/clang/replay < build/gcc/certs.bin
	build/gcc/replay < build/clang/certs.bin

clean:
	rm -rf build
