CC ?= cc
OPT ?= -O3
WARN = -std=c11 -pedantic -Wall -Wextra -Werror
FREE = -ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables
LINK = -static -nostdlib -s -Wl,--build-id=none,-z,noseparate-code
OUT = ../../build/kernel_k3
KERNEL = k3.c k3.h
CLI = $(OUT)/k3

.PHONY: all check test bench sanitize clean
all: check bench

$(OUT):
	mkdir -p $@

$(CLI): main.c $(OUT)/kernel.o
	$(CC) $(WARN) $(OPT) $(FREE) $(LINK) $^ -o $@

$(OUT)/kernel.o: $(KERNEL) | $(OUT)
	$(CC) $(WARN) $(OPT) $(FREE) -c k3.c -o $@

$(OUT)/test: test.c fixtures.h lea.S $(OUT)/kernel.o
	$(CC) $(WARN) $(OPT) test.c lea.S $(OUT)/kernel.o -o $@

$(OUT)/san: test.c fixtures.h lea.S $(KERNEL) | $(OUT)
	$(CC) $(WARN) -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all k3.c test.c lea.S -o $@

sanitize: $(OUT)/san
	$<

test: check
check: $(OUT)/test $(CLI)
	test -z "$$(nm -u $(OUT)/kernel.o)"
	$<
	$< $(OUT)/invariant.vc > $(OUT)/proof
	$(CLI) 3< $(OUT)/invariant.vc < $(OUT)/proof
	$(CLI) 3< $(OUT)/invariant.vc < /dev/null; test $$? -eq 1
	$(CLI) 3< $(OUT)/proof < $(OUT)/proof; test $$? -eq 2
	(cat $(OUT)/proof; echo x) | $(CLI) 3< $(OUT)/invariant.vc; test $$? -eq 1
	head -c 65537 /dev/zero | $(CLI) 3< $(OUT)/invariant.vc; test $$? -eq 2

$(OUT)/bench: bench.c fixtures.h $(OUT)/kernel.o
	$(CC) $(WARN) $(OPT) bench.c $(OUT)/kernel.o -o $@

bench: $(OUT)/bench check
	@awk '!/^[[:space:]]*($$|[/][*]|[*])/ {n++} END {print "tcb_loc=" n}' $(KERNEL)
	@awk '!/^[[:space:]]*($$|[/][*]|[*])/ {n++} END {print "launcher_loc=" n}' main.c
	@echo binary_bytes=$$(stat -c%s $(CLI))
	size $(OUT)/kernel.o
	$<

clean:
	rm -rf $(OUT)
