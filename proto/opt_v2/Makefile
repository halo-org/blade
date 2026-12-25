CC = gcc
FLAGS = -std=c11 -Wall -Wextra -Werror
BACKEND = backend.h internal.h mir.c x64.c
SRC = mir.c x64.c kernels.c
BUILD = ../../build/opt_v2/$(notdir $(CC))
T25 = 3cfefd929e1d37ccc8ed493d4e0fa949bf9ae413db9273ad61580c08f1378d43
RENAME = -Dcompile=t25_compile -Ddispose=t25_dispose -Dappend=t25_append \
         -Dinspect=t25_inspect -Doptimize=t25_optimize
REFS = $(foreach k,0 1 2 3 4 5 6 7,$(BUILD)/ref-$(k).o)

.PHONY: test bench sanitize clean

test: $(BUILD)/test
	$<

bench: test $(BUILD)/bench
	@echo backend_loc,$$(cat $(BACKEND) | wc -l)
	@$(BUILD)/bench

sanitize: $(BUILD)/sanitize
	$<

$(BUILD)/test: test.c $(BACKEND) $(SRC) reference.c kernels.h
	mkdir -p $(BUILD)
	$(CC) $(FLAGS) -O3 $(SRC) reference.c $< -o $@

# Only the benchmark needs the local T25 git object. No fetching or editing
# baseline sources. Rename exports to link both compilers into one process.
$(BUILD)/t25/ready: Makefile
	mkdir -p $(@D)
	git -C ../.. archive $(T25):proto/backend_two_tier | tar -x -C $(@D)
	touch $@

$(BUILD)/base.o: $(BUILD)/t25/ready baseline.c
	$(CC) $(FLAGS) -O3 $(RENAME) -I$(BUILD) -r $(BUILD)/t25/mir.c $(BUILD)/t25/x64.c baseline.c -o $@

$(BUILD)/ref-%.o: reference.c kernels.h backend.h
	mkdir -p $(BUILD)
	gcc -std=c11 -O3 -DONLY=$* -c reference.c -o $@

$(BUILD)/bench: bench.c $(BACKEND) $(SRC) kernels.h $(BUILD)/base.o $(REFS)
	$(CC) $(FLAGS) -O3 $(SRC) $< $(BUILD)/base.o $(REFS) -o $@

$(BUILD)/sanitize: test.c $(BACKEND) $(SRC) reference.c kernels.h
	mkdir -p $(BUILD)
	$(CC) $(FLAGS) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all $(SRC) reference.c $< -o $@

clean:
	rm -rf $(BUILD)
