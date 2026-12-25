CC ?= cc
CFLAGS ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror $(CFLAGS)
COMMON = blade.h vc.c check.c
CORPUS = suite.c corpus.h cases.h

.PHONY: all check bench clean sloc
all: build/test build/bench build/replay

build:
	mkdir -p $@

build/test: test.c solve.c $(COMMON) cases.h | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/bench: bench.c solve.c $(COMMON) $(CORPUS) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

build/replay: replay.c $(COMMON) $(CORPUS) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@

sloc:
	@for file in solve.c vc.c blade.h check.c replay.c; do \
	  n=$$(awk 'in_comment { if (/[*]\//) in_comment=0; next } \
	    /^[[:space:]]*\/[*]/ { if (!/[*]\//) in_comment=1; next } \
	    NF { n++ } END { print n }' $$file); echo "$$file $$n SLOC"; \
	  if [ "$$file" = check.c ]; then test $$n -le 300 || exit 1; fi; done

bench: build/bench build/replay sloc
	./build/bench > build/certs.bin
	./build/replay < build/certs.bin

check: build/test bench
	./build/test
	! head -c -1 build/certs.bin | ./build/replay
	! (cat build/certs.bin; echo x) | ./build/replay
	! (printf '\377\377\377\377'; tail -c +5 build/certs.bin) | ./build/replay

clean:
	rm -rf build

# Cross-branch interop with T19, in addition to full native replay.
K3_DIR ?= ../kernel_k3
.PHONY: k3-check
k3-check: k3_test.c export_k3.c solve.c $(COMMON) $(CORPUS) $(K3_DIR)/k3.c | build
	$(CC) $(FLAGS) -I$(K3_DIR) $(filter %.c,$^) -o build/k3_test
	./build/k3_test
