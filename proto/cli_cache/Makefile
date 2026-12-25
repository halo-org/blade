CC ?= cc
LINK ?= $(CC)
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
OUT ?= ../../build/cli_cache
HEAD = agent.h digest.h proof.h
SRC = source.c graph.c emit.c proof.c digest.c
OBJS = $(SRC:%.c=$(OUT)/%.o)
LIB = $(OUT)/libblade_agent.a

.PHONY: test bench sanitize clean

test: $(OUT)/check $(OUT)/blade-agent
	$(OUT)/check
	sh test_driver.sh $(OUT)/blade-agent
	@if nm -u $(LIB) | grep -Eq '[[:space:]](malloc|calloc|realloc|free)$$'; then exit 1; fi

bench: test
	$(OUT)/check bench
	@awk 'NF { n++ } END { print "total_loc=" n }' $(SRC) $(HEAD) driver.c

$(OUT):
	mkdir -p $@

$(OUT)/%.o: %.c $(HEAD) | $(OUT)
	$(CC) $(CFLAGS) $(WARN) -c $< -o $@

$(LIB): $(OBJS)
	$(AR) rcs $@ $(OBJS)

$(OUT)/check.o: fixtures.h
$(OUT)/check: $(OUT)/check.o $(LIB)
	$(LINK) $(CFLAGS) $< $(LIB) -o $@

$(OUT)/blade-agent: $(OUT)/driver.o $(LIB)
	$(LINK) $(CFLAGS) $< $(LIB) -o $@

sanitize:
	$(MAKE) test OUT=$(OUT)/sanitize CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all'

clean:
	rm -f $(OBJS) $(LIB) $(OUT)/check.o $(OUT)/driver.o $(OUT)/check $(OUT)/blade-agent
