CC ?= cc
LINK ?= $(CC)
CFLAGS ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror $(CFLAGS)
OBJ = ../../build/s1-fast
PARSER = $(OBJ)/scalar.o $(OBJ)/sse2.o $(OBJ)/avx2.o
HEADERS = fast.h grammar.h parse.h

.PHONY: check bench clean sanitize
check: $(OBJ)/test
	$(OBJ)/test

bench: check $(OBJ)/bench
	@echo scalar_loc=$$(cat $(HEADERS) scalar.c | wc -l)
	@echo simd_loc=$$(cat $(HEADERS) scalar.c simd.c | wc -l)
	$(OBJ)/bench

$(OBJ):
	mkdir -p $@

$(OBJ)/%.o: %.c $(HEADERS) | $(OBJ)
	$(CC) $(FLAGS) -c $< -o $@

$(OBJ)/sse2.o: simd.c $(HEADERS) | $(OBJ)
	$(CC) $(FLAGS) -march=x86-64 -msse2 -mno-avx -c $< -o $@

$(OBJ)/avx2.o: simd.c $(HEADERS) | $(OBJ)
	$(CC) $(FLAGS) -mavx2 -c $< -o $@

$(OBJ)/test: $(OBJ)/test.o $(PARSER)
	$(LINK) $(FLAGS) $^ -o $@

$(OBJ)/bench: $(OBJ)/bench.o $(PARSER)
	$(LINK) $(FLAGS) $^ -o $@

sanitize:
	$(MAKE) -B bench OBJ=$(OBJ)-san CFLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all'

clean:
	rm -f $(PARSER) $(OBJ)/test.o $(OBJ)/bench.o $(OBJ)/test $(OBJ)/bench
