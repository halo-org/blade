BUILD ?= ../../build/wasm32_full
SAMPLES ?= 5
.PHONY: all build test bench clean
all: bench

# Build dependencies for the independent baselines: clang with wasm32,
# rustc with wasm32-unknown-unknown installed, and the bundled rust-lld.
build:
	node build.mjs $(BUILD)

test: build
	node suite.mjs $(BUILD) 1

bench: build
	node suite.mjs $(BUILD) $(SAMPLES)

clean:
	rm -rf $(BUILD)
