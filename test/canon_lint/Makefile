.PHONY: check bench formatter clean

check: formatter
	python3 -B check.py

bench: formatter
	python3 -B check.py --bench

formatter:
	$(MAKE) -C ../../grammar/tool s1

clean:
	$(MAKE) -C ../../grammar/tool clean
