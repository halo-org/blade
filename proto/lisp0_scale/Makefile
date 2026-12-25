OUT ?= ../../build/lisp0_scale
T06 = 624e6fb509dc32e80106c6098656270b4f3f89392d7a6436b25c24aca53925a4
T33 = fcde9fd38d7feba0bf8ae3f470fa534c3ffd11c06cc5bd3e6eb859c837344a04
.PHONY: test bench clean

test: $(OUT)/sources
	python3 run.py $(OUT) test

bench: $(OUT)/sources
	python3 run.py $(OUT) bench

$(OUT)/sources:
	mkdir -p $(OUT)
	git -C ../.. archive $(T06) lisp/lisp0_b >$(OUT)/sources.tar
	tar -xf $(OUT)/sources.tar -C $(OUT)
	git -C ../.. archive $(T33) proto/lockstep_core >$(OUT)/sources.tar
	tar -xf $(OUT)/sources.tar -C $(OUT)
	rm $(OUT)/sources.tar
	touch $@

clean:
	rm -rf $(OUT)
