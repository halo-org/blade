.DEFAULT_GOAL := test
S1 = ../../grammar/tool
.PHONY: test bench audit grammar

grammar:
	$(MAKE) -C $(S1) s1

test bench: grammar
	python3 test.py

audit: grammar
	$(S1)/s1 audit *.blade
