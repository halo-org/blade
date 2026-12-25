CFLAGS ?= -O3 -std=c11 -Wall -Wextra -Werror
CPPFLAGS += -D_POSIX_C_SOURCE=200809L
CORE = mir.c generate.c reference.c backend.c shrink.c

.PHONY: check test bench clean
check: tests.bin fuzz.bin
	./tests.bin
	./fuzz.bin audit 10000 0

test: check

bench: tests.bin fuzz.bin
	./tests.bin
	@awk 'END { print "fuzzer_loc=" NR }' mir.h $(CORE) main.c
	./fuzz.bin campaign 10000 0

fuzz.bin: main.c $(CORE) mir.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE) $< $(LDFLAGS) -o $@

tests.bin: tests.c $(CORE) mir.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CORE) $< $(LDFLAGS) -o $@

clean:
	rm -f fuzz.bin tests.bin
