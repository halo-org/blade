CC = gcc
CFLAGS = -std=c11 -O3 -Wall -Wextra -Werror
BUILD = ../../build/proof_loop_opt

.PHONY: test bench sanitize clean
test: $(BUILD)/run
	$<
bench: $(BUILD)/run
	$< bench
sanitize:
	$(MAKE) BUILD=$(BUILD)/sanitize CFLAGS="$(CFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=all" test

$(BUILD):
	mkdir -p $@
$(BUILD)/plain.o: gcc_loops.c loop.h | $(BUILD)
	$(CC) $(CFLAGS) -DQ= -DTABLE=plain -c $< -o $@
$(BUILD)/native.o: gcc_loops.c loop.h | $(BUILD)
	$(CC) $(CFLAGS) -march=native -DQ=restrict -DTABLE=native -c $< -o $@
$(BUILD)/run: opt.c x86.c run.c loop.h $(BUILD)/plain.o $(BUILD)/native.o
	$(CC) $(CFLAGS) $(filter %.c %.o,$^) -o $@
clean:
	rm -rf $(BUILD)
