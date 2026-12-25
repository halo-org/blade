BUILD := ../../build/nonfunc
PASSES := termination.c taint.c resources.c decode.c wal.c
SOURCES := $(PASSES) suite.c
INPUTS := $(SOURCES) fixture.S nf.h
WARN := -std=c11 -Wall -Wextra -Wpedantic -Werror
SAN := -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer

.DELETE_ON_ERROR:
.PHONY: check bench clean

check: $(BUILD)/gcc $(BUILD)/clang $(BUILD)/gcc-san $(BUILD)/clang-san
	$(BUILD)/gcc
	$(BUILD)/clang
	$(BUILD)/gcc-san
	$(BUILD)/clang-san

bench: $(BUILD)/gcc $(BUILD)/clang
	@awk 'NF { n++ } END { print "total_loc=" n }' nf.h $(PASSES)
	$(BUILD)/gcc bench
	$(BUILD)/clang bench

$(BUILD):
	mkdir -p $@

$(BUILD)/gcc: $(INPUTS) | $(BUILD)
	gcc $(WARN) -O3 $(SOURCES) fixture.S -o $@

$(BUILD)/clang: $(INPUTS) | $(BUILD)
	clang $(WARN) -O3 $(SOURCES) fixture.S -o $@

$(BUILD)/gcc-san: $(INPUTS) | $(BUILD)
	gcc $(WARN) $(SAN) $(SOURCES) fixture.S -o $@

# Use GCC's sanitizer runtime for both frontends on minimal Linux images.
$(BUILD)/clang-%.o: %.c nf.h | $(BUILD)
	clang $(WARN) $(SAN) -c $< -o $@

$(BUILD)/clang-san: $(SOURCES:%.c=$(BUILD)/clang-%.o) fixture.S
	gcc $(SAN) $^ -o $@

clean:
	rm -rf ../../build/nonfunc
