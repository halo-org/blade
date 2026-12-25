CC ?= cc
CFLAGS ?= -O2
STRICT = -std=c11 -Wall -Wextra -Werror -pedantic
OUT = ../../build/wasm32_model

.PHONY: test clean

test: $(OUT)/runner $(OUT)/translate
	$(OUT)/translate
	node diff.mjs $(OUT)/runner
	@awk 'NF { n++ } END { print "model_loc=" n }' model.h decode.c step.c

$(OUT)/runner: runner.c decode.c step.c model.h | $(OUT)
	$(CC) $(STRICT) $(CFLAGS) -o $@ runner.c decode.c step.c

$(OUT)/translate: translate.c decode.c model.h | $(OUT)
	$(CC) $(STRICT) $(CFLAGS) -o $@ translate.c decode.c

$(OUT):
	mkdir -p $@

clean:
	rm -f $(OUT)/runner $(OUT)/translate
