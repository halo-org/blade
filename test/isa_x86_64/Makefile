CONFIG ?= local
OPT ?= -O3
OBJDUMP ?= objdump
BUILD := ../../build/isa_x86_64
OUT := $(BUILD)/$(CONFIG)
INPUT := $(BUILD)/inputs
BENCH := ../../bench/blade
PKG := ../../examples/signed_pkg
CODEGEN := register_homes compact_indices index_guards
PROFILES := $(foreach p,$(CODEGEN) pkg-linux pkg-replay,$(addprefix $(INPUT)/$(p)-,dev build tuned))
PROGRAMS := btree_ops byte_scan mini_compile quicksort sat_tiny sexpr_parse sha256 simd_dot
ELFS := $(foreach p,$(PROGRAMS),$(INPUT)/checked-$(p) $(INPUT)/tuned-$(p))
CFLAGS := -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Wpedantic -Werror $(OPT)
MODEL := $(addprefix $(OUT)/,x86.o binary32.o linux.o)
ENC := enc/x64.h enc/simd.h enc/elf64.h
GCC := CONFIG=gcc CC=gcc OPT=-O3
CLANG := CONFIG=clang CC=clang OPT=-O3
SAN := CONFIG=sanitize CC=gcc OPT='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer'

.DELETE_ON_ERROR:
.PHONY: check test run images census inspect bench measure clean check-gcc check-clang check-sanitize

check: check-gcc check-clang check-sanitize

# Build once for the three independent model binaries, outside any other
# compiler workspace. Keep both tiers even where the output bytes agree.
images:
	../../bootstrap.sh "$(abspath $(INPUT))"
	@set -e; for p in $(PROGRAMS); do \
	    set -- $(BENCH)/$$p.blade $(BENCH)/native/$$p.blade $(BENCH)/lib/*.blade; \
	    $(INPUT)/blade_rel build "$$@" -o $(INPUT)/checked-$$p; \
	    $(INPUT)/blade_rel --internal-release "$$@" -o $(INPUT)/tuned-$$p; \
	    $(INPUT)/blade1 verify $(INPUT)/checked-$$p; \
	    $(INPUT)/blade1 verify $(INPUT)/tuned-$$p; \
	done
	@set -e; profile() { dest=$(INPUT)/$$1; shift; \
	    $(INPUT)/blade1 --internal-dev "$$@" -o $$dest-dev; \
	    $(INPUT)/blade_rel build "$$@" -o $$dest-build; \
	    $(INPUT)/blade_rel --internal-release "$$@" -o $$dest-tuned; }; \
	for p in $(CODEGEN); do profile $$p ../blade/codegen/$$p.blade; done; \
	for app in linux replay; do \
	    profile pkg-$$app --nonfunc --std --std-dir ../../src/std \
	        $(PKG)/$$app.blade $(PKG)/logic.blade $(PKG)/service.blade; \
	done; \
	for image in $(PROFILES); do \
	    $(INPUT)/blade1 verify $$image; $(INPUT)/blade_rel verify $$image; \
	done

census: images
	$(MAKE) inspect

inspect: $(OUT)/census
	$(OUT)/census --unary $(OUT)/unary.bin > $(OUT)/unary.s
	$(AS) --64 -o $(OUT)/unary.o $(OUT)/unary.s
	objcopy -j .text -O binary $(OUT)/unary.o $(OUT)/unary-as.bin
	cmp $(OUT)/unary.bin $(OUT)/unary-as.bin
	$(OUT)/census --alias $(OUT)/alias.bin > $(OUT)/alias.s
	$(AS) --64 -o $(OUT)/alias.o $(OUT)/alias.s
	objcopy -j .text -O binary $(OUT)/alias.o $(OUT)/alias-as.bin
	cmp $(OUT)/alias.bin $(OUT)/alias-as.bin
	$(OUT)/census --byte-carry $(OUT)/byte-carry.bin > $(OUT)/byte-carry.s
	$(AS) --64 -o $(OUT)/byte-carry.o $(OUT)/byte-carry.s
	objcopy -j .text -O binary $(OUT)/byte-carry.o $(OUT)/byte-carry-as.bin
	cmp $(OUT)/byte-carry.bin $(OUT)/byte-carry-as.bin
	$(OUT)/census --limbs $(OUT)/limbs.bin > $(OUT)/limbs.s
	$(AS) --64 -o $(OUT)/limbs.o $(OUT)/limbs.s
	objcopy -j .text -O binary $(OUT)/limbs.o $(OUT)/limbs-as.bin
	cmp $(OUT)/limbs.bin $(OUT)/limbs-as.bin
	$(OUT)/census --top-byte $(OUT)/top-byte.bin > $(OUT)/top-byte.s
	$(AS) --64 -o $(OUT)/top-byte.o $(OUT)/top-byte.s
	objcopy -j .text -O binary $(OUT)/top-byte.o $(OUT)/top-byte-as.bin
	cmp $(OUT)/top-byte.bin $(OUT)/top-byte-as.bin
	$(OUT)/census $(OUT)/code.bin $(INPUT)/lisp0 $(INPUT)/blade1 $(INPUT)/blade_rel $(ELFS) $(PROFILES)
	LC_ALL=C $(OBJDUMP) -D -z -w --no-show-raw-insn -b binary -m i386:x86-64 -Mintel \
	    $(OUT)/code.bin > $(OUT)/listing
	$(OUT)/census --compare $(OUT)/code.bin $(OUT)/listing

check-gcc check-clang check-sanitize: images

check-gcc:
	$(MAKE) run inspect $(GCC)

check-clang:
	$(MAKE) run inspect $(CLANG)

check-sanitize:
	$(MAKE) run inspect $(SAN)

test: check

bench: check
	@awk 'END { print "total_loc=" NR }' *.c *.S enc/*.[ch] model/*.[ch]
	$(MAKE) measure $(GCC)
	$(MAKE) measure $(CLANG)

run: $(OUT)/model-test $(OUT)/verified $(OUT)/bounds $(OUT)/diff $(OUT)/elf-test
	$(OUT)/model-test
	$(OUT)/verified
	$(OUT)/bounds
	$(OUT)/diff 262144
	cd $(OUT) && ./elf-test

measure: $(OUT)/encode $(OUT)/simulate
	$(OUT)/encode
	$(OUT)/simulate

$(OUT):
	mkdir -p $@

$(OUT)/%.o: model/%.c model/x86.h | $(OUT)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/examples.o: enc/examples.c $(ENC) | $(OUT)
	$(CC) $(CFLAGS) -ffreestanding -fno-stack-protector -c $< -o $@

$(OUT)/model-test: model/test.c $(MODEL)
$(OUT)/simulate: model/bench.c $(MODEL)
$(OUT)/diff: diff.c branch_matrix.h native.S $(MODEL) $(ENC)
$(OUT)/elf-test: elf_test.c $(OUT)/examples.o $(MODEL) $(ENC)
$(OUT)/census: census.c branch_matrix.h enc/x64.h $(MODEL)
$(OUT)/verified: verified.c $(MODEL) $(ENC)
$(OUT)/bounds: enc/bounds.c $(ENC)
$(OUT)/encode: enc/bench.c $(ENC)
$(addprefix $(OUT)/,model-test verified census simulate diff elf-test bounds encode): | $(OUT)
	$(CC) $(CFLAGS) $(filter %.c %.S %.o,$^) -o $@

clean:
	rm -rf $(BUILD)
