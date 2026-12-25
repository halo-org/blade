CC = gcc
FLAGS = -std=c11 -Wall -Wextra -Werror
FORMAT = proof.h proof.c
HASH = digest.h digest.c
CORE = proof.c digest.c
OUT = ../../build/proof_cache

.PHONY: test bench sanitize clean

test: $(OUT)/bverify $(OUT)/check
	sh check.sh $(OUT)

$(OUT)/bverify: verify.c $(FORMAT) $(HASH)
	mkdir -p $(OUT)
	$(CC) $(FLAGS) -O3 $(CORE) $< -o $@

$(OUT)/check: check.c $(FORMAT) $(HASH)
	mkdir -p $(OUT)
	$(CC) $(FLAGS) -O3 $(CORE) $< -o $@

bench: test
	$(OUT)/check bench
	@echo format_loc=$$(cat $(FORMAT) | wc -l)
	@echo sha256_loc=$$(cat $(HASH) | wc -l)

sanitize: $(OUT)/sanitize
	$(OUT)/sanitize bench

$(OUT)/sanitize: check.c $(FORMAT) $(HASH)
	mkdir -p $(OUT)
	$(CC) $(FLAGS) -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all $(CORE) $< -o $@

clean:
	rm -rf $(OUT)
