S1 = ../../grammar/tool

.PHONY: test audit

test:
	$(MAKE) -C $(S1) s1
	$(S1)/s1 check std_*.blade
	python3 validate.py

audit:
	python3 validate.py --audit
