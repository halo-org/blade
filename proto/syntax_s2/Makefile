OUT = ../../build/s2
BIN = $(OUT)/s2
GEN = $(OUT)/predict.inc $(OUT)/tags.h $(OUT)/names.inc
SRC = parser.c format.c main.c
CFLAGS = -std=c11 -Wall -Wextra -Werror -O3

all: $(BIN)

$(GEN) &: grammar.py blade.ebnf
	mkdir -p $(OUT)
	python3 grammar.py $(OUT)

$(BIN): $(GEN) $(SRC) syntax.h
	$(CC) $(CFLAGS) -I$(OUT) $(SRC) -o $@

test: $(BIN)
	$(BIN) --check examples/*.blade
	python3 test.py $(BIN)

bench: test
	python3 grammar.py
	awk 'NF {n++} END {print "parser_loc", n}' parser.c syntax.h
	awk 'NF {n++} END {print "formatter_loc", n}' format.c
	awk 'NF {n++} END {print "generator_loc", n}' grammar.py
	awk 'NF {n++} END {print "parser_and_generator_loc", n}' parser.c syntax.h grammar.py
	awk 'NF {n++} END {print "generated_loc", n}' $(GEN)
	$(BIN) --bench examples/*.blade

.PHONY: all test bench
