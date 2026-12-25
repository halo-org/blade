CC ?= cc
OPT ?= -O3
OUT := ../../build/lisp0_isa_verify
ISA := ../../test/isa_x86_64/model
FLAGS := -I$(ISA) -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Wpedantic $(OPT)
COMMON := extra.c $(ISA)/linux.c $(ISA)/binary32.c
DEPS := $(COMMON) extra.h $(ISA)/x86.h $(ISA)/x86.c Makefile

.PHONY: check bench clean
check: $(OUT)/diff $(OUT)/run
	$(OUT)/diff
	python3 test.py $(OUT)/run

bench: check

$(OUT):
	mkdir -p $@

$(OUT)/diff: diff.c native.S $(DEPS) | $(OUT)
	$(CC) $(FLAGS) diff.c native.S $(COMMON) -o $@

$(OUT)/run: run.c $(DEPS) | $(OUT)
	$(CC) $(FLAGS) run.c $(COMMON) -o $@

clean:
	rm -rf $(OUT)
