BUILD ?= ../../build/s3
CFLAGS ?= -O3 -std=c11 -Wall -Wextra -Werror

.PHONY: test bench

test: $(BUILD)/s3
	python3 test.py $(BUILD)

bench: $(BUILD)/s3
	python3 test.py $(BUILD) --bench

$(BUILD)/grammar.h $(BUILD)/grammar.bin &: blade.ebnf generate.py
	python3 generate.py $(BUILD)

$(BUILD)/s3: blade.c parser.h format.h $(BUILD)/grammar.h $(BUILD)/grammar.bin
	$(CC) $(CFLAGS) -I$(BUILD) blade.c -o $@
