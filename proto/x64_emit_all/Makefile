CC ?= cc
SAN_CC ?= $(CC)
CFLAGS ?= -O3
WARN = -Wall -Wextra -Werror -std=c11
BARE = -DBARE -ffreestanding -fno-builtin -fno-stack-protector -fno-pie \
       -nostdlib -static -Wl,-z,noexecstack,--build-id=none
SAN = -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie
LIB = emit.h runtime.c link.c
SRC = examples.c file.c runtime.c link.c
HEADERS = examples.h emit.h

.PHONY: test bench clean
all: generate.bin

generate.bin: generate.c $(SRC) $(HEADERS)
	$(CC) $(WARN) $(CFLAGS) $(BARE) generate.c $(SRC) -o $@

san.bin: generate.c $(SRC) $(HEADERS)
	$(SAN_CC) $(WARN) $(SAN) generate.c $(SRC) -o $@

unit.bin: unit.c $(SRC) $(HEADERS)
	$(SAN_CC) $(WARN) $(SAN) unit.c $(SRC) -o $@

bench.bin: bench.c $(SRC) $(HEADERS)
	$(CC) $(WARN) $(CFLAGS) bench.c $(SRC) -o $@

test: generate.bin san.bin unit.bin
	./unit.bin
	python3 test.py

bench: test bench.bin
	@echo total_loc=$$(cat $(LIB) | wc -l)
	./bench.bin

clean:
	rm -f generate.bin san.bin unit.bin bench.bin
