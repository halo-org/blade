CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
SOURCES = parse.c format.c main.c
SAMPLES = $(wildcard examples/*.blade)

.PHONY: test bench clean

s1: $(SOURCES) s1.h
	$(CC) $(WARN) $(CFLAGS) $(SOURCES) -o $@

test: s1
	./s1 check $(SAMPLES)
	python3 test.py
	python3 run_examples.py

bench: test
	@awk '/::=/{n++} END{print "grammar_productions="n}' blade.ebnf
	@awk 'NF{n++} END{print "parser_loc="n}' parse.c s1.h
	@awk 'NF{n++} END{print "formatter_loc="n}' format.c
	@./s1 spec $(SAMPLES) | awk 'NF{n++} END{print "spec_audit_lines="n}'
	./s1 bench $(SAMPLES)

clean:
	rm -f s1
