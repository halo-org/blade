CC ?= cc
OPT ?= -O3
WARN = -std=c11 -Wall -Wextra -Werror -pedantic
FREESTANDING = -ffreestanding -U_FORTIFY_SOURCE -fno-stack-protector -fno-asynchronous-unwind-tables
LINK = -static -nostdlib -s -Wl,--build-id=none,-z,noseparate-code

.PHONY: all clean test bench sanitize
all: k1.elf

k1.o: k1.c k1.h
	$(CC) $(WARN) $(OPT) $(FREESTANDING) -c $< -o $@

k1.elf: check.c k1.o
	$(CC) $(WARN) $(OPT) $(FREESTANDING) $(LINK) $^ -o $@

test.elf: test.c proofs.h k1.o
	$(CC) $(WARN) $(OPT) test.c k1.o -o $@

test: k1.elf test.elf
	./test.elf
	@set -e; for p in prop pred sym assoc length_append overflow rax carry; do \
		./test.elf emit $$p | ./k1.elf; done
	@./test.elf reject | ./k1.elf; test $$? = 1
	@head -c 65537 /dev/zero | ./k1.elf; test $$? = 2

bench: test
	@awk '!/^[[:space:]]*($$|\/\*|\*)/ {n++} END {print "tcb_loc=" n}' k1.h k1.c
	@echo "binary_bytes=$$(wc -c < k1.elf)"
	./test.elf bench

sanitize: test.c proofs.h k1.c k1.h
	$(CC) $(WARN) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all test.c k1.c -o sanitize.elf
	./sanitize.elf

clean:
	rm -f k1.o k1.elf test.elf sanitize.elf
