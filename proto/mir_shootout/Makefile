CC ?= cc
CFLAGS ?= -O3
WARN = -std=c11 -Wall -Wextra -Wpedantic -Werror
DESIGNS = cfg.c anf.c sea.c
SRC = shootout.c common.c proof.c target.c $(DESIGNS)
OUT = ../../build/mir_shootout

.PHONY: all test dump bench loc sanitize clean
all: $(OUT)/shootout

$(OUT)/shootout: $(SRC) mir.h Makefile
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(WARN) $(SRC) -o $@

test: all
	$(OUT)/shootout

dump: all
	$(OUT)/shootout dump

bench: all loc
	$(OUT)/shootout bench

# Design-specific nonblank, noncomment lines. Shared services, harness and
# tests live in other files and do not contribute to any design's count.
loc:
	@echo ir,total_loc,vcgen_loc,lower_loc
	@for src in $(DESIGNS); do awk '\
		/^static .* vc(gen|_term)\(/ {vc=1} \
		/^static .* lower(_term)?\(/ {lower=1} \
		!/^([[:space:]]*|[[:space:]]*\/\/.*)$$/ {n++; v+=vc; l+=lower} \
		/^}/ {vc=0; lower=0} \
		END {printf "%s,%d,%d,%d\n", substr(FILENAME,1,3),n,v,l}' $$src; done

sanitize:
	mkdir -p $(OUT)
	$(CC) $(WARN) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer $(SRC) -o $(OUT)/san
	$(OUT)/san

clean:
	rm -f $(OUT)/shootout $(OUT)/san
