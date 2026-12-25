CC ?= cc
CFLAGS ?= -std=c11 -O3 -Wall -Wextra -Werror -Wpedantic
B := ../../build/compile_scale
S1 := ../../grammar/tool
X64 := ../../test/isa_x86_64/enc
SOURCES := main.c simd.c generate.c lower.c prove.c emit.c $(S1)/parse.c $(S1)/format.c

.PHONY: all test bench clean
all: $(B)/scale

$(B)/scale: $(SOURCES) scale.h $(S1)/s1.h $(S1)/table.h $(X64)/x64.h $(X64)/elf64.h
	mkdir -p $(B)
	$(CC) $(CFLAGS) $(SOURCES) -o $@

test: $(B)/scale
	sh test.sh $<

bench: $(B)/scale
	cd $(B) && ./scale generate 10000 filters.blade expected
	cd $(B) && ./scale format filters.blade | cmp filters.blade -
	cd $(B) && ./scale parity filters.blade
	cd $(B) && ./scale bench filters.blade baseline.elf baseline
	cd $(B) && ./scale bench filters.blade scalar.elf scalar
	cd $(B) && ./scale bench filters.blade fast.elf
	cd $(B) && cmp baseline.elf scalar.elf && cmp baseline.elf fast.elf && ./fast.elf > actual && cmp actual expected

clean:
	rm -rf $(B)
