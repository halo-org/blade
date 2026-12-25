CC ?= cc
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
SOURCES = parse.c format.c main.c
TEST = ../../test/test_grammar.py

s1: $(SOURCES) table.h s1.h scan.h
	$(CC) $(WARN) $(CFLAGS) $(SOURCES) -o $@

.PHONY: test bench sanitize regenerate clean
test:
	CC=$(CC) python3 $(TEST)

bench:
	CC=$(CC) python3 $(TEST) --bench

sanitize:
	CC=$(CC) python3 $(TEST) --sanitize

regenerate:
	python3 predict.py

clean:
	rm -f s1
