CC ?= cc
CFLAGS ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Werror -Wpedantic $(CFLAGS)
KERNEL = model.h mir.h decode.c check.c safe.c
FIXTURES = examples.h examples.c

.PHONY: all check clean differential
all: build/test build/replay
build:
	mkdir -p $@
build/test: test.c prove.c emit.c $(KERNEL) $(FIXTURES) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@
build/replay: replay.c $(KERNEL) $(FIXTURES) | build
	$(CC) $(FLAGS) $(filter %.c,$^) -o $@
check: all
	./build/test
	./build/replay
	wc -l $(KERNEL) prove.c
differential: check
	node differential.mjs
clean:
	rm -rf build
