OUT ?= ../../build/kernel_k2
CFLAGS ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Werror -pedantic $(CFLAGS)

.PHONY: all test bench sanitize clean
all: $(OUT)/check $(OUT)/bench

$(OUT):
	mkdir -p $@

$(OUT)/k2.o: k2.c k2.h | $(OUT)
	$(CC) $(FLAGS) -ffreestanding -fno-builtin -c k2.c -o $@

$(OUT)/check: check.c $(OUT)/k2.o
	$(CC) $(FLAGS) -ffreestanding -fno-stack-protector -static -nostdlib -s $^ -o $@

$(OUT)/bench: bench.c $(OUT)/k2.o
	$(CC) $(FLAGS) $^ -o $@

bench test: all
	test -z "$$(nm -u $(OUT)/k2.o)"
	awk 'NF && !/^ *(\/\*|\*[ \/])/ {n++} END {print "tcb_loc=" n}' k2.h k2.c
	awk 'NF && !/^ *(\/\*|\*[ \/])/ {n++} END {print "launcher_loc=" n}' check.c
	@echo binary_bytes=$$(wc -c < $(OUT)/check)
	$(OUT)/bench
	$(OUT)/bench $(OUT)/statement.bin $(OUT)/proof.bin
	$(OUT)/check 3< $(OUT)/statement.bin < $(OUT)/proof.bin
	$(OUT)/check 3< $(OUT)/proof.bin < $(OUT)/statement.bin; test $$? = 1

sanitize: | $(OUT)
	$(CC) $(FLAGS) -g -fsanitize=address,undefined -fno-sanitize-recover=all k2.c bench.c -o $(OUT)/asan
	$(OUT)/asan

clean:
	rm -f $(OUT)/check $(OUT)/bench $(OUT)/asan $(OUT)/k2.o \
	      $(OUT)/proof.bin $(OUT)/statement.bin
