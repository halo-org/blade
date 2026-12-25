# Main's unified T20/T39 proof producer and standalone replay checker.
S = ../../test/solver
G = ../../grammar/tool
FLAGS = -std=c11 -Wall -Wextra -Werror -pedantic -O2 -Ibuild -I$(G) -I$(S)
CORE = proof.c front.c $(S)/vc.c $(S)/check.c
HEADERS = front.h build/dfa.h $(G)/table.h $(G)/s1.h

.PHONY: check proofs clean
check: proofs fuzz
build/grammar.json: proof.py $(G)/predict.py ../../grammar/blade.ebnf
	mkdir -p build
	python3 proof.py emit > $@
build/dfa.h: build/grammar.json proof.py $(G)/table.h
	python3 proof.py replay < $<
build/emit: $(CORE) $(S)/solve.c $(S)/blade.h $(HEADERS)
	$(CC) $(FLAGS) -DPRODUCE $(CORE) $(S)/solve.c -o $@
build/replay: $(CORE) $(S)/blade.h $(HEADERS)
	$(CC) $(FLAGS) $(CORE) -o $@
proofs: build/emit build/replay
	./build/emit > build/trace
	./build/replay < build/trace
	python3 negative.py
clean:
	rm -rf build

.PHONY: fuzz
build/fuzz: fuzz.c front.c $(HEADERS) $(G)/parse.c $(G)/format.c
	$(CC) $(FLAGS) -g -fsanitize=address,undefined -fno-sanitize-recover=all $(filter %.c,$^) -o $@
fuzz: build/fuzz
	./build/fuzz ../../grammar/examples/*.blade
