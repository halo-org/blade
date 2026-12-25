CC ?= cc
# noipa on each MIR function prevents the host doing interprocedural work.
BACKEND ?= gcc
FLAGS = -std=c11 -O2 -Wall -Wextra -Werror
# Scalar target to isolate WPO from auto-vectorization on small loops.
ISA ?= -fno-tree-vectorize
NATIVE = $(FLAGS) $(ISA) -fno-pie -no-pie
DIR = build.tmp
PROFILES = 0 1 2 3 4 5
GEN = $(foreach i,$(PROFILES),$(DIR)/p$(i).inc)
ELF = $(foreach i,$(PROFILES),$(DIR)/p$(i).elf)

.PHONY: test bench clean
test: runner.bin $(ELF)
	@set -e; for x in $(ELF); do ./$$x > $$x.out; \
	  test $$(wc -c < $$x.out) = 24; cmp $(DIR)/p0.elf.out $$x.out; done
	./runner.bin

bench: test
	@echo pass_loc=$$(cat wpo.c wpo.h | wc -l)
	./driver.bin
	@./runner.bin $$(for x in $(ELF); do wc -c < $$x; done)

driver.bin: wpo.c wpo.h work.c driver.c
	$(CC) $(FLAGS) $(CFLAGS) wpo.c work.c driver.c -o $@
$(DIR)/p%.inc: driver.bin
	@mkdir -p $(DIR)
	@./driver.bin $* > $@.tmp && mv $@.tmp $@
runner.bin: runner.c native.h $(GEN)
	$(BACKEND) $(NATIVE) runner.c -o $@
$(DIR)/p%.elf: image.c native.h $(DIR)/p%.inc
	@$(BACKEND) $(NATIVE) -ffreestanding -fno-stack-protector -fno-builtin \
	  -fno-asynchronous-unwind-tables -static -nostdlib -Wl,--build-id=none,-z,noseparate-code,-s \
	  -DMIR='"$(DIR)/p$*.inc"' -DROOTS=kernels$* image.c -o $@
clean:
	rm -rf $(DIR) runner.bin driver.bin
