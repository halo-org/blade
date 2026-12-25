CFLAGS ?= -O3 -Wall -Wextra -Werror -pedantic -std=c11
CORE = sim.c wal.c cache.c checks.c

.PHONY: test check bench sanitize clean
check: test

test: test.bin dst.bin
	./test.bin
	./dst.bin discover > /dev/null
	./dst.bin replay wal 32 > /dev/null
	./dst.bin replay cache 4 > /dev/null
	./dst.bin replay cache -1 2> /dev/null; test $$? -eq 2

bench: test
	@awk 'END { print "harness_loc=" NR }' dst.h $(CORE) main.c
	./dst.bin bench

sanitize:
	$(MAKE) clean
	$(MAKE) test CFLAGS="$(CFLAGS) -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
	$(MAKE) clean

dst.bin: main.c $(CORE) dst.h
	$(CC) $(CFLAGS) $(CORE) $< $(LDFLAGS) -o $@

test.bin: test.c $(CORE) dst.h
	$(CC) $(CFLAGS) $(CORE) $< $(LDFLAGS) -o $@

clean:
	rm -f test.bin dst.bin
