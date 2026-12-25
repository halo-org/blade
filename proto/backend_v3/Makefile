CC = gcc
ENC = ../../test/isa_x86_64/enc
FLAGS = -std=c11 -Wall -Wextra -Werror -I$(ENC)
BACKEND = backend.h internal.h mir.c x64.c vector.c elf.c
DEPS = $(BACKEND) kernels.c image.c kernels.h reference.c $(ENC)/x64.h $(ENC)/simd.h $(ENC)/elf64.h
SRC = mir.c x64.c vector.c elf.c kernels.c image.c

.PHONY: check bench sanitize clean
check: build/test
	./build/test
bench: check build/bench
	wc -l $(BACKEND)
	./build/bench
sanitize: build/sanitize
	./build/sanitize
build/test: $(DEPS) test.c
	mkdir -p build
	$(CC) $(FLAGS) -O3 $(SRC) reference.c test.c -o $@
build/sanitize: $(DEPS) test.c
	mkdir -p build
	$(CC) $(FLAGS) -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all $(SRC) reference.c test.c -o $@
build/bench: $(DEPS) bench.c
	mkdir -p build
	gcc -std=c11 -O3 -c reference.c -o build/oracle.o
	$(CC) $(FLAGS) -O3 $(SRC) bench.c build/oracle.o -o $@
clean:
	rm -rf build
