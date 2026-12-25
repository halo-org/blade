CONFIG ?= gcc
OPT ?= -O3
LINK ?= $(CC)
OUT := ../../build/wpo/$(CONFIG)
FLAGS := -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wpedantic
SAN := -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
# Fixed scalar GCC target for freestanding images. The noipa attribute
# prevents host inlining/cloning from changing the measured policy.
NATIVE := -O3 -fno-tree-vectorize -fno-pie -no-pie
PROFILES := 0 1 2 3 4 5
GEN := $(foreach i,$(PROFILES),$(OUT)/p$(i).inc)
ELF := $(foreach i,$(PROFILES),$(OUT)/p$(i).elf)
PASSES := resolve.c verify.c link.c resolver.h wpo.c wpo.h cross.c

.DELETE_ON_ERROR:
.PHONY: check run bench measure clean
check:
	$(MAKE) run CONFIG=gcc CC=gcc
	$(MAKE) run CONFIG=clang CC=clang
	$(MAKE) run CONFIG=gcc-san CC=gcc OPT='$(SAN)'
	$(MAKE) run CONFIG=clang-san CC=clang LINK=gcc OPT='$(SAN)'

run: $(OUT)/resolver $(OUT)/runner $(ELF)
	sh opacity.sh $(abspath $(OUT)/resolver) check
	@set -e; for x in $(ELF); do $$x > $$x.out; \
	  test $$(wc -c < $$x.out) = 24; cmp $(OUT)/p0.elf.out $$x.out; done
	@test $$(wc -c < $(OUT)/p5.elf) -lt $$(wc -c < $(OUT)/p0.elf)
	$(OUT)/runner

bench:
	@awk 'NF { n++ } END { print "total_loc=" n }' $(PASSES)
	$(MAKE) measure CONFIG=gcc CC=gcc

measure: $(OUT)/resolver $(OUT)/runner $(ELF)
	sh opacity.sh $(abspath $(OUT)/resolver) bench
	$(OUT)/driver
	@$(OUT)/runner $$(for x in $(ELF); do wc -c < $$x; done)

$(OUT):
	mkdir -p $@

$(OUT)/%.o: %.c wpo.h resolver.h | $(OUT)
	$(CC) $(FLAGS) $(OPT) -c $< -o $@

$(OUT)/resolver: $(addprefix $(OUT)/,resolve.o verify.o link.o cross.o wpo.o)
	$(LINK) $(OPT) $^ -o $@

$(OUT)/driver: $(addprefix $(OUT)/,wpo.o driver.o work.o)
	$(LINK) $(OPT) $^ -o $@

$(OUT)/p%.inc: $(OUT)/driver
	@$< $* > $@.tmp && mv $@.tmp $@

$(OUT)/runner.o: runner.c native.h $(GEN)
	$(CC) $(FLAGS) $(OPT) -fno-tree-vectorize -fno-pie -I$(OUT) -c $< -o $@

$(OUT)/runner: $(OUT)/runner.o
	$(LINK) $(OPT) -no-pie $< -o $@

$(OUT)/p%.elf: image.c native.h $(OUT)/p%.inc
	@gcc $(FLAGS) $(NATIVE) -I$(OUT) -ffreestanding -fno-stack-protector -fno-builtin \
	  -fno-asynchronous-unwind-tables -static -nostdlib -Wl,--build-id=none,-z,noseparate-code,-s \
	  -DMIR='"p$*.inc"' -DROOTS=kernels$* image.c -o $@

clean:
	rm -rf ../../build/wpo
