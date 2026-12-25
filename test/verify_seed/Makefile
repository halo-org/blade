MODEL := ../isa_x86_64/model
SOURCES := verify.c $(MODEL)/x86.c $(MODEL)/binary32.c $(MODEL)/linux.c
OUT := ../../build/verify_seed
FLAGS := -std=c11 -Wall -Wextra -Wpedantic -Werror -D_DEFAULT_SOURCE -DX86_FILE_CAPACITY=65536 -I$(MODEL)

.PHONY: check bench clean
check: $(OUT)/gcc $(OUT)/clang $(OUT)/sanitize
	$(OUT)/gcc
	$(OUT)/clang
	$(OUT)/sanitize

bench: $(OUT)/gcc
	$(OUT)/gcc

$(OUT):
	mkdir -p $@

$(OUT)/gcc: $(SOURCES) $(MODEL)/x86.h | $(OUT)
	gcc $(FLAGS) -O3 $(SOURCES) -o $@

$(OUT)/clang: $(SOURCES) $(MODEL)/x86.h | $(OUT)
	clang $(FLAGS) -O3 $(SOURCES) -o $@

$(OUT)/sanitize: $(SOURCES) $(MODEL)/x86.h | $(OUT)
	gcc $(FLAGS) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all $(SOURCES) -o $@

clean:
	rm -rf $(OUT)
