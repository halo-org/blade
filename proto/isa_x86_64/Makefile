CFLAGS ?= -O3 -std=gnu11 -Wall -Wextra -Werror
MODEL = x86.c linux.c binary32.c
TESTS = test.bin diff.bin

.PHONY: check test bench clean
check: $(TESTS)
	./test.bin
	./diff.bin 262144

test: check

bench: check bench.bin
	@awk 'END { print "model_loc=" NR }' $(MODEL) x86.h decode.h
	./bench.bin

%.bin: %.c $(MODEL) x86.h decode.h
	$(CC) $(CFLAGS) $(MODEL) $< $(filter %.S,$^) $(LDFLAGS) -o $@

diff.bin: native.S

clean:
	rm -f $(TESTS) bench.bin
