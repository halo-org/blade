CC ?= cc
LINK ?= $(CC)
CFLAGS ?= -O2
PYTHON ?= python3
SOLVER = ../solver
GRAMMAR = ../../grammar
TOOL = $(GRAMMAR)/tool
OUT = build/$(notdir $(CC))
FLAGS = -std=c11 -Wall -Wextra -Werror -pedantic $(CFLAGS) -I$(OUT) -I$(TOOL) -I$(SOLVER)
CORE = $(OUT)/front.o $(OUT)/vc.o $(OUT)/check.o
HEADERS = front.h $(OUT)/dfa.h $(TOOL)/table.h $(TOOL)/s1.h $(SOLVER)/blade.h
vpath %.c $(SOLVER) $(TOOL)

.DELETE_ON_ERROR:
.PHONY: check proofs fuzz sanitize matrix clean
check: proofs fuzz

$(OUT):
	mkdir -p $@

$(OUT)/grammar.json: proof.py $(TOOL)/predict.py $(GRAMMAR)/blade.ebnf | $(OUT)
	$(PYTHON) -B proof.py emit > $@

# Only replayed numeric data reaches the compiler.
$(OUT)/dfa.h: $(OUT)/grammar.json proof.py $(TOOL)/table.h
	$(PYTHON) -B proof.py replay < $< > $@

$(OUT)/%.o: %.c $(HEADERS)
	$(CC) $(FLAGS) -c $< -o $@

$(OUT)/producer.o: proof.c $(HEADERS)
	$(CC) $(FLAGS) -DPRODUCE -c $< -o $@

$(OUT)/emit: $(OUT)/producer.o $(OUT)/solve.o $(CORE)
	$(LINK) $(CFLAGS) $^ -o $@

# Independent replay rebuilds all VCs without linking the solver.
$(OUT)/replay: $(OUT)/proof.o $(CORE)
	$(LINK) $(CFLAGS) $^ -o $@

proofs: $(OUT)/emit $(OUT)/replay
	$(OUT)/emit > $(OUT)/trace
	$(OUT)/replay < $(OUT)/trace
	$(PYTHON) -B negative.py $(OUT)

$(OUT)/fuzz: $(OUT)/fuzz.o $(OUT)/front.o $(OUT)/parse.o $(OUT)/format.o
	$(LINK) $(CFLAGS) $^ -o $@

fuzz: $(OUT)/fuzz
	$(OUT)/fuzz $(GRAMMAR)/examples/*.blade

# Both compilers can use GCC's sanitizer runtime on minimal Linux systems.
sanitize:
	ASAN_OPTIONS=exitcode=99 UBSAN_OPTIONS=exitcode=99 $(MAKE) check OUT=$(OUT)/sanitize LINK=gcc \
	  CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'

matrix:
	$(MAKE) check CC=gcc
	$(MAKE) check CC=clang
	cmp build/gcc/dfa.h build/clang/dfa.h
	build/gcc/replay < build/clang/trace
	build/clang/replay < build/gcc/trace
	$(MAKE) sanitize CC=gcc
	$(MAKE) sanitize CC=clang

clean:
	rm -rf build
