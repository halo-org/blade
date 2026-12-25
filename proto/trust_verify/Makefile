CC ?= cc
CFLAGS ?= -O3
BUILD ?= ../../build/trust_verify
WARN = -std=c11 -pedantic -Wall -Wextra -Werror
CORE = trust.c model.c digest.c root.S
HEADERS = trust.h model.h digest.h
FREE = -ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables
LINK = -nostdlib -static -s -Wl,--build-id=none,-z,noseparate-code
ifneq ($(findstring clang,$(CC)),)
SANLIBS ?= -fno-sanitize-link-runtime -lasan -lubsan
endif
.PHONY: all test bench sanitize clean
all: trust_verify

trust_verify: main.c $(CORE) $(HEADERS)
	$(CC) $(WARN) $(CFLAGS) $(FREE) $(LINK) main.c $(CORE) -o $@

$(BUILD):
	mkdir -p $@

$(BUILD)/san: main.c $(CORE) $(HEADERS) | $(BUILD)
	$(CC) $(WARN) -DHOSTED -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all main.c $(CORE) $(SANLIBS) -o $@

$(BUILD)/bench: bench.c $(CORE) $(HEADERS) | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) bench.c $(CORE) -o $@

test: trust_verify | $(BUILD)
	python3 test.py ./trust_verify $(BUILD)

sanitize: $(BUILD)/san
	python3 test.py $(BUILD)/san $(BUILD)

bench: test $(BUILD)/bench
	@echo verifier_loc=$$(cat main.c $(CORE) $(HEADERS) | wc -l)
	$(BUILD)/bench $(BUILD)/bulk.elf $(BUILD)/bulk.tm $(BUILD)/bulk.proof

clean:
	rm -rf $(BUILD) trust_verify
