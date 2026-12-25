CC ?= cc
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Wpedantic -Werror
BIN = ../../build/bidir_check

.PHONY: check bench sanitize clean
check: $(BIN)
	$(BIN)

$(BIN): check.h check.c suite.c
	mkdir -p $(@D)
	$(CC) $(WARN) $(CFLAGS) check.c suite.c -o $@

bench: $(BIN)
	@echo checker_loc=$$(cat check.h check.c | wc -l)
	$(BIN) bench

sanitize:
	mkdir -p $(dir $(BIN))
	$(CC) $(WARN) -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all check.c suite.c -o $(BIN)-san
	$(BIN)-san bench

clean:
	rm -f $(BIN) $(BIN)-san
