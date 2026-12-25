CFLAGS ?= -O3 -std=c11 -Wall -Wextra -Wpedantic -Werror
src = main.c mir.c kernels.c linear.c color.c tree.c lower.c

.PHONY: check bench clean
check: shootout.bin
	./shootout.bin check
bench: shootout.bin
	./shootout.bin
	wc -l linear.c color.c tree.c
shootout.bin: $(src) mir.h
	$(CC) $(CFLAGS) $(src) -o $@
clean:
	$(RM) shootout.bin
