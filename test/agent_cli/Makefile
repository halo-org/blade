CC ?= cc
LINK ?= $(CC)
OPT ?= -O3
CONFIG ?= local
OUT := ../../build/agent_cli/$(CONFIG)
FLAGS := -std=c11 -Wall -Wextra -Werror -Wpedantic $(OPT)
HEAD := agent.h digest.h proof.h
SRC := source.c graph.c emit.c proof.c digest.c
OBJS := $(SRC:%.c=$(OUT)/%.o)
LIB := $(OUT)/libblade_agent.a
SAN := -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer

.DELETE_ON_ERROR:
.PHONY: check test bench measure clean

check:
	$(MAKE) test CONFIG=gcc CC=gcc
	$(MAKE) test CONFIG=clang CC=clang
	$(MAKE) test CONFIG=gcc-san CC=gcc OPT='$(SAN)'
	$(MAKE) test CONFIG=clang-san CC=clang LINK=gcc OPT='$(SAN)'

test: $(OUT)/check $(OUT)/dag $(OUT)/blade-agent
	$(OUT)/check
	$(OUT)/dag
	sh test_driver.sh $(OUT)/blade-agent
	nm -u $(LIB) >$(OUT)/symbols
	@if grep -Eq '[[:space:]](malloc|calloc|realloc|free)$$' $(OUT)/symbols; then exit 1; fi

bench: check
	@awk 'NF { n++ } END { print "total_loc=" n }' $(SRC) $(HEAD) driver.c
	$(MAKE) measure CONFIG=gcc CC=gcc
	$(MAKE) measure CONFIG=clang CC=clang

measure: $(OUT)/check $(OUT)/dag
	$(OUT)/check bench
	$(OUT)/dag

$(OUT):
	mkdir -p $@

$(OUT)/%.o: %.c $(HEAD) | $(OUT)
	$(CC) $(FLAGS) -c $< -o $@

$(LIB): $(OBJS)
	$(AR) rcs $@ $(OBJS)

$(OUT)/check.o: fixtures.h
$(OUT)/check: $(OUT)/check.o $(LIB)
	$(LINK) $(FLAGS) $^ -o $@

$(OUT)/dag: $(OUT)/dag.o $(LIB)
	$(LINK) $(FLAGS) $^ -o $@

$(OUT)/blade-agent: $(OUT)/driver.o $(LIB)
	$(LINK) $(FLAGS) $^ -o $@

clean:
	rm -rf ../../build/agent_cli
