CC ?= cc
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -Wpedantic
SRC = vcgen.c replay.c feedback.c
BIN = ../../build/vcgen

.PHONY: check bench sanitize clean
check: $(BIN)
	$(BIN)

$(BIN): $(SRC) suite.c vcgen.h
	mkdir -p $(@D)
	$(CC) $(WARN) $(CFLAGS) $(SRC) suite.c -o $@

bench: check
	@echo vcgen_loc=$$(cat vcgen.h $(SRC) | wc -l)
	$(BIN) bench

sanitize:
	mkdir -p $(dir $(BIN))
	$(CC) $(WARN) -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all $(SRC) suite.c -o $(BIN)-san
	$(BIN)-san

clean:
	rm -f $(BIN) $(BIN)-san
