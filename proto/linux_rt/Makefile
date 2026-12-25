CC ?= cc
CFLAGS ?= -O2
FLAGS = -std=c11 -Wall -Wextra -Werror -ffreestanding -fno-builtin \
        -fno-stack-protector -fno-pie -fno-asynchronous-unwind-tables \
        -fno-unwind-tables -ffunction-sections -fdata-sections
LINK = -nostdlib -static -Wl,-z,noseparate-code,-z,noexecstack \
       -Wl,--gc-sections,--build-id=none,-s
RT = start.S syscall.h rt.h rt.c io.c

.PHONY: all test bench clean
all: hist.bin

%.bin: %.c $(RT) hist.h
	$(CC) $(CFLAGS) $(FLAGS) start.S rt.c io.c $< $(LINK) -o $@

test: hist.bin tests.bin
	sh test.sh

bench: test bench.bin
	@echo rt_loc=$$(cat $(RT) | wc -l)
	@echo static_elf_bytes=$$(wc -c < hist.bin)
	@set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; ./bench.bin "$$dir/data"

clean:
	rm -f hist.bin tests.bin bench.bin
