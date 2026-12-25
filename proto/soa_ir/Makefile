BUILD ?= ../../build/soa_ir
CFLAGS ?= -O3 -std=c11 -Wall -Wextra -Werror -pedantic
SRC = pipeline.c workload.c

.PHONY: test bench sanitize

test: $(BUILD)/test
	$<

bench: $(BUILD)/bench
	@awk 'NF {n++} END {print "pipeline_loc=" n}' pipeline.h pipeline.c
	$<

sanitize: | $(BUILD)
	$(CC) $(CFLAGS) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -o $(BUILD)/san $(SRC) test.c
	$(BUILD)/san

$(BUILD)/%: %.c $(SRC) pipeline.h | $(BUILD)
	$(CC) $(CFLAGS) -o $@ $(SRC) $<

$(BUILD):
	mkdir -p $@
