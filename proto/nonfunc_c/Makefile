CC ?= cc
CFLAGS ?= -std=c11 -O3 -Wall -Wextra -Wpedantic -Werror
B := ../../build/nonfunc_c
PASSES := termination.c taint.c resources.c decode.c wal.c

.PHONY: all test bench clean
all: $(B)/suite

$(B)/suite: $(PASSES) nf.h suite.c fixture.S
	mkdir -p $(B)
	$(CC) $(CFLAGS) $(PASSES) suite.c fixture.S -o $@

test: $(B)/suite
	$<

bench: $(B)/suite
	@awk 'NF{n++} END{print "total_loc="n}' nf.h $(PASSES)
	$< bench

clean:
	rm -rf $(B)

# Run both frontends even where only GCC's sanitizer runtime is installed.
.PHONY: check
SAN := -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror -fno-omit-frame-pointer \
       -fsanitize=address,undefined -fno-sanitize-recover=all
check:
	@set -e; for compiler in gcc clang; do \
	  $(MAKE) -s test CC=$$compiler B=$(B)/$$compiler; \
	  for source in $(PASSES) suite.c; do \
	    $$compiler $(SAN) -c $$source -o $(B)/$$compiler/$$source.o; \
	  done; \
	  gcc $(SAN) $(B)/$$compiler/*.c.o fixture.S -o $(B)/$$compiler/sanitized; \
	  $(B)/$$compiler/sanitized; \
	done
