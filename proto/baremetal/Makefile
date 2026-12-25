CC ?= cc
CFLAGS ?= -O2
FLAGS = -std=c11 -Wall -Wextra -Werror -pedantic
DIR = build.tmp

.PHONY: test bench clean
test: $(DIR)/emit
	cd $(DIR) && ./emit && chmod +x startup.elf && LC_ALL=C python3 ../verify.py
bench: test $(DIR)/bench
	cd $(DIR) && ./bench
$(DIR)/%: %.c
	@mkdir -p $(DIR)
	$(CC) $(CFLAGS) $(FLAGS) $< -o $@
clean:
	rm -rf $(DIR)
