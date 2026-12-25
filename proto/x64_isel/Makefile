BUILD ?= ../../build/x64_isel
# Until T24 lands on main, read its exact header blobs from local git.
ENC ?= $(if $(wildcard ../enc_elf64/x64.h),../enc_elf64,$(BUILD)/enc)
T24 = 1051181f80da97b2aeac689da77f346df5dfb3cc
CC = gcc
CFLAGS ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Werror -I$(ENC)
HEADERS = isel.h kernels.h $(ENC)/x64.h $(ENC)/elf64.h $(ENC)/simd.h

.DELETE_ON_ERROR:
.PHONY: test bench sanitize clean

test: $(BUILD)/run $(BUILD)/isel.o
	cd $(BUILD) && ./run test

bench: $(BUILD)/run
	@echo isel_loc=$$(cat isel.h isel.c | wc -l)
	cd $(BUILD) && ./run bench

$(BUILD)/enc/%.h:
	mkdir -p $(BUILD)/enc
	git show $(T24):proto/enc_elf64/$*.h > $@

$(BUILD)/isel.o: isel.c $(HEADERS)
	mkdir -p $(BUILD)
	$(CC) $(FLAGS) -O3 -ffreestanding -fno-stack-protector -c $< -o $@
	@nm -u $@ >$(BUILD)/undefined && test ! -s $(BUILD)/undefined

$(BUILD)/run: run.c kernels.c isel.c $(HEADERS)
	mkdir -p $(BUILD)
	$(CC) $(FLAGS) $(CFLAGS) -march=x86-64-v3 isel.c kernels.c run.c -o $@

sanitize:
	$(MAKE) test BUILD=$(BUILD)/san CFLAGS='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all'

clean:
	rm -rf $(BUILD)
