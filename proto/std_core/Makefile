MODULES = linux.blade arena.blade ct.blade sha256.blade sort.blade
TOOL = ../../grammar/tool

.PHONY: test audit bench tool
tool:
	$(MAKE) -C $(TOOL) s1

test bench: tool
	python3 test.py $(MODULES)

audit: tool
	$(TOOL)/s1 audit $(MODULES)
