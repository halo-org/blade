OUT ?= ../../build/lisp0_b
VM := $(OUT)/lisp0

.PHONY: all test bench
all: $(VM)

$(OUT)/small: ASFLAGS += --defsym HEAP=4096
$(VM) $(OUT)/small: *.s
	mkdir -p $(OUT)
	as --64 $(ASFLAGS) -o $@.o main.s
	ld -s -static -z noexecstack -z noseparate-code -z nosectionheader -o $@ $@.o

test: $(VM) $(OUT)/small
	python3 test.py $(VM) $(OUT)/small

bench: $(VM)
	python3 bench.py $(VM) $(BENCH_ARGS)
