CC = gcc
FLAGS = -std=c11 -Wall -Wextra -Werror
BACKEND = backend.h internal.h mir.c x64.c
SRC = mir.c x64.c kernels.c reference.c
BUILD = ../../build/backend_two_tier

.PHONY: test bench sanitize clean

test: $(BUILD)/test
	$<

bench: test $(BUILD)/bench
	$(BUILD)/bench
	@echo backend_loc,$$(cat $(BACKEND) | wc -l)

sanitize: $(BUILD)/sanitize
	$<

$(BUILD)/test $(BUILD)/bench: $(BUILD)/%: %.c $(BACKEND) $(SRC) kernels.h
	mkdir -p $(BUILD)
	$(CC) $(FLAGS) -O3 $(SRC) $< -o $@

$(BUILD)/sanitize: test.c $(BACKEND) $(SRC) kernels.h
	mkdir -p $(BUILD)
	$(CC) $(FLAGS) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all $(SRC) $< -o $@

clean:
	rm -rf $(BUILD)
