CC ?= cc
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Wpedantic -Werror
SRC = scalar.c swar.c simd.c tables.c main.c
OUT = ../../build/lexer_fast/$(notdir $(CC))

.PHONY: test bench bench-sse2 loc sanitize clean
test: $(OUT)/avx2 $(OUT)/sse2
	$(OUT)/avx2
	$(OUT)/sse2

$(OUT)/avx2: $(SRC) lex.h Makefile
	mkdir -p $(OUT)
	$(CC) $(WARN) $(CFLAGS) -mavx2 -mbmi $(SRC) -o $@

$(OUT)/sse2: $(SRC) lex.h Makefile
	mkdir -p $(OUT)
	$(CC) $(WARN) $(CFLAGS) -msse2 -mno-avx $(SRC) -o $@

bench: $(OUT)/avx2 loc
	$(OUT)/avx2 bench

bench-sse2: $(OUT)/sse2 loc
	$(OUT)/sse2 bench

# Scanner LOC, excluding shared token definitions, tables and tests.
loc:
	@for src in scalar.c swar.c simd.c; do awk 'NF && $$1 != "//" {n++} END {print FILENAME,n}' $$src; done

sanitize:
	mkdir -p $(OUT)
	$(CC) $(WARN) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -mavx2 -mbmi $(SRC) -o $(OUT)/san
	$(OUT)/san

clean:
	rm -f $(OUT)/avx2 $(OUT)/sse2 $(OUT)/san
