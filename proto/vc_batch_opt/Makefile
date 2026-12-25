S := ../../test/solver
K := ../../test/proof_kernel
D := ../../test/agent_cli
OUT ?= ../../build/vc_batch_opt
OPT ?= -O3
FLAGS = -std=c11 -Wall -Wextra -Wpedantic -Werror $(OPT) -I$(K) -I$(D)
COMMON = corpus.c goals.c verify.c $(K)/replay.c $(D)/digest.c
HEADERS = bundle.h corpus.h goals.h $(S)/blade.h $(K)/kernel.h $(D)/digest.h
TLS = $(OUT)/solve.o $(OUT)/check.o

.PHONY: test bench sanitize
.DELETE_ON_ERROR:
test bench: $(OUT)/batch $(OUT)/replay
	cd $(OUT) && ./batch && cmp single.bvc parallel.bvc
	cd $(OUT) && ./replay base < single.bvc && ./replay base < parallel.bvc && ./replay edited < edited.bvc
	cd $(OUT) && sh $(CURDIR)/reject.sh

sanitize:
	$(MAKE) test OUT=$(OUT)/san OPT='-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all'

$(OUT):
	mkdir -p $@

# Give each worker a private solver arena. Match capacities to the main
# proof kernel's replay limits instead of copying 9 MB of TLS per worker.
# Only the producer uses these derived sources; replay uses stock vc.c.
$(OUT)/blade.h: $(S)/blade.h Makefile | $(OUT)
	sed '/^enum { N = /c enum { N=768, H=64, Z=48, T=48, C=2304, L=16384, P=65536 };' $< > $@

$(OUT)/%.c: $(S)/%.c Makefile | $(OUT)
	sed -E 's/^static (struct \{|[^(]*;)$$/static _Thread_local \1/' $< > $@

$(OUT)/%.o: $(OUT)/%.c $(OUT)/blade.h
	test "$$(grep -c '^static _Thread_local' $<)" = $(if $(filter solve,$*),6,4)
	$(CC) $(FLAGS) -c $< -o $@

$(OUT)/batch: batch.c $(COMMON) $(HEADERS) $(TLS) $(OUT)/vc.c
	$(CC) $(FLAGS) -I$(OUT) -DPROVER -pthread batch.c $(COMMON) $(OUT)/vc.c $(TLS) -o $@

# No solve.c or solver check.c in the independent executable.
$(OUT)/replay: replay.c $(COMMON) $(HEADERS) $(S)/vc.c | $(OUT)
	$(CC) $(FLAGS) -I$(S) replay.c $(COMMON) $(S)/vc.c -o $@
