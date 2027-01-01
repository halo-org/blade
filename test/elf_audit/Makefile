CC ?= cc
CFLAGS ?= -O3
BUILD := ../../build/elf_audit
TEST := ../reference/test_elf_audit.py
WARN := -std=c11 -Wall -Wextra -Werror -pedantic
FREE := -ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables
LINK := -s -nostdlib -static -Wl,--build-id=none,-z,noseparate-code
SAN := -DHOSTED -O1 -g -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all \
       -fno-omit-frame-pointer
FIXFLAGS := -O2 $(FREE) -nostdlib -static -no-pie -fno-pie -fcf-protection=none \
            -Wl,--build-id=none,-Tdata=0x600000
CASES := FRAME DEEP NESTED PATHS CLEAR PUBLIC_MEM PUBLIC_INDIRECT PUBLIC_DIV DATA_FLOW \
         SPILL_CLEAR SPILL_PARTIAL REGISTER_CLEAR REGISTER_PARTIAL SET_BRANCH TAKEN_BRANCH \
         CMOV_ADDRESS DIVIDEND_HIGH SECRET_MEM OVERLAP SPILL CROSS_CALL ADDRESS BASE_ADDRESS \
         INDIRECT_CALL INDIRECT_JMP \
         DIVISOR DIVIDEND CARRY BRANCH_FAR SELECT_SAFE SELECT_BRANCH DYNAMIC CYCLE MUTUAL \
         INVALID_POP UNBALANCED_PATH RETURN_WRITE LOOP UNMODELED INEXACT_PATH BENCH
FIXTURES := $(CASES:%=$(BUILD)/%.elf)
CORE := image.c verify.c digest.c seed.c manifest.c
HEADERS := verify.h decode.h digest.h manifest.h
CLI := main.c native.c $(CORE)
AUDIT := $(CLI) native.h $(HEADERS)
TUNED := tuned.c $(CORE)
PROGRAMS := byte_scan simd_dot quicksort sha256
IMAGES := $(PROGRAMS:%=$(BUILD)/tuned-%.elf)
BENCH := ../../bench/blade
MODULES := ../../compiler/syntax/lex.blade ../../compiler/syntax/parse.blade ../../compiler/analysis/check.blade ../../compiler/optimization/mir.blade ../../compiler/optimization/opt.blade ../../compiler/targets/x64.blade ../../compiler/targets/elf64.blade ../../compiler/verification/tval.blade

.DELETE_ON_ERROR:
.PHONY: all check test bench sanitize clean tuned-images
all: $(BUILD)/elf_audit

$(BUILD):
	mkdir -p $@

$(BUILD)/elf_audit: $(AUDIT) | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $(FREE) $(LINK) $(CLI) -o $@

# Identical C source, with and without GCC if-conversion.
$(BUILD)/SELECT_SAFE.elf: fixture.S select.c | $(BUILD)
	gcc $(FIXFLAGS) -DSELECT $^ -o $@

$(BUILD)/SELECT_BRANCH.elf: fixture.S select.c | $(BUILD)
	gcc $(FIXFLAGS) -DSELECT -fno-if-conversion -fno-if-conversion2 $^ -o $@

$(BUILD)/%.elf: fixture.S | $(BUILD)
	gcc $(FIXFLAGS) -D$* $< -o $@

$(BUILD)/peak: peak.c | $(BUILD)
	$(CC) $(WARN) -O2 $< -o $@

$(BUILD)/bench: bench.c $(CORE) $(HEADERS) | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) bench.c $(CORE) -o $@

$(BUILD)/gcc $(BUILD)/clang: $(AUDIT) | $(BUILD)
	$(@F) $(WARN) $(CFLAGS) $(FREE) $(LINK) $(CLI) -o $@

$(BUILD)/san: $(AUDIT) | $(BUILD)
	gcc $(WARN) $(SAN) $(CLI) -o $@

$(BUILD)/tuned-gcc $(BUILD)/tuned-clang: $(TUNED) $(HEADERS) | $(BUILD)
	$(@F:tuned-%=%) $(WARN) $(CFLAGS) $(TUNED) -o $@

$(BUILD)/tuned-san: $(TUNED) $(HEADERS) | $(BUILD)
	gcc $(WARN) $(SAN) $(TUNED) -o $@

# The proof-kernel gate supplies its own freshly bootstrapped compiler and
# two query executables. Standalone native-check bootstraps independently.
ifeq ($(origin COMPILER),undefined)
COMPILER := $(BUILD)/compiler
native-images: native-compiler
endif
NATIVE := native_test.c native.c image.c digest.c
SAMPLES := specialize meter json status meter-dev meter-tuned status-dev status-tuned
PKG := ../../examples/status_app
PKG_IMAGES := $(foreach app,linux replay,$(addprefix $(BUILD)/pkg-$(app)-,dev.elf build.elf tuned.elf))
PROFILES := constants copy_edges counted_loops index_guards register_homes
PROFILE_IMAGES := $(foreach p,$(PROFILES),$(addprefix $(BUILD)/tier-$(p)-,dev.elf build.elf tuned.elf wide-dev.elf wide-build.elf wide-tuned.elf))
CT := ../blade/ct/ct_verify
CT_CORE := ../../std/core/ct.blade
CRYPTO := ../../std/crypto
CT_MODULES := $(addprefix ../../,$(shell cut -d'|' -f1 ../runner/ct.modules))
CT_CASES := public core sha hmac hkdf chacha crypto
CT_IMAGES := $(foreach c,$(CT_CASES),$(addprefix $(BUILD)/ct-$(c)-,dev.elf rel.elf dev-build.elf rel-build.elf))
CHECKED := btree_ops byte_scan mini_compile quicksort sat_tiny sexpr_parse sha256 simd_dot
OPT_IMAGES := $(CHECKED:%=$(BUILD)/opt-%.elf)
CODEGEN := $(BUILD)/indices.elf $(BUILD)/loops.elf $(BUILD)/loops-wide.elf \
           $(BUILD)/homes.elf $(BUILD)/homes-wide.elf $(BUILD)/guards.elf $(BUILD)/routes.elf
NATIVE_IMAGES := $(COMPILER)/blade_rel $(COMPILER)/blade1 $(SAMPLES:%=$(BUILD)/%.elf) \
                 $(QUERY_IMAGES) $(CT_IMAGES) $(CHECKED:%=$(BUILD)/bench-%.elf) $(CODEGEN) $(PROFILE_IMAGES) $(OPT_IMAGES) $(PKG_IMAGES)
APP := ../../examples/status_app
STD := --std --std-dir ../../std

.PHONY: native-check native-images native-compiler
native-compiler: | $(BUILD)
	../../bootstrap.sh "$(abspath $(COMPILER))"

native-images: | $(BUILD)
	$(COMPILER)/blade_rel build --nonfunc ../runner/fixtures/specialize.blade -o $(BUILD)/specialize.elf
	$(COMPILER)/blade_rel build --nonfunc $(STD) ../blade/stdlib/std_json.blade -o $(BUILD)/json.elf
	@set -e; example() { dest=$(BUILD)/$$1; shift; \
	    $(COMPILER)/blade1 --internal-dev "$$@" -o $$dest-dev.elf; \
	    $(COMPILER)/blade_rel build "$$@" -o $$dest.elf; \
	    $(COMPILER)/blade_rel --internal-release "$$@" -o $$dest-tuned.elf; }; \
	example meter --nonfunc ../../examples/meter/*.blade; \
	example status --nonfunc $(STD) $(APP)/page.blade $(APP)/status.blade \
	    $(APP)/driver.blade $(APP)/replay.blade
	@set -e; pkg_build() { name=$$1; shift; \
	    $(COMPILER)/blade1 --internal-dev "$$@" -o $(BUILD)/pkg-$$name-dev.elf; \
	    $(COMPILER)/blade_rel build "$$@" -o $(BUILD)/pkg-$$name-build.elf; \
	    $(COMPILER)/blade_rel --internal-release "$$@" -o $(BUILD)/pkg-$$name-tuned.elf; }; \
	pkg_build linux --nonfunc --std=LinuxHost --std-dir ../../std $(PKG)/app.blade $(PKG)/driver.blade $(PKG)/page.blade $(PKG)/status.blade; \
	pkg_build replay --nonfunc $(STD) $(PKG)/replay.blade $(PKG)/driver.blade $(PKG)/page.blade $(PKG)/status.blade
	# Keep the sentinel in a register: immediate half-word stores are outside
	# the structural subset. The Python check uses the unmodified fixture.
	sed 's/(set! (at short i) 0xffff)/(set! (at short i) (u16 0xffff))/' \
	    ../blade/codegen/compact_indices.blade >$(BUILD)/indices.blade
	$(COMPILER)/blade_rel build --nonfunc $(BUILD)/indices.blade -o $(BUILD)/indices.elf
	$(COMPILER)/blade_rel build --nonfunc ../blade/codegen/counted_loops.blade -o $(BUILD)/loops.elf
	echo '(module Wide (export) (import) (contract unused (params) (returns u64) (uses) (bounds (stack 32) (steps 8)) (stack-fuel 1)) (fn unused () (return 0)))' >$(BUILD)/wide.blade
	$(COMPILER)/blade_rel build --nonfunc ../blade/codegen/counted_loops.blade $(BUILD)/wide.blade -o $(BUILD)/loops-wide.elf
	$(COMPILER)/blade_rel build ../blade/codegen/register_homes.blade -o $(BUILD)/homes.elf
	$(COMPILER)/blade_rel build ../blade/codegen/register_homes.blade $(BUILD)/wide.blade -o $(BUILD)/homes-wide.elf
	$(COMPILER)/blade_rel build --nonfunc ../blade/codegen/index_guards.blade -o $(BUILD)/guards.elf
	sed 's/(export run)/(export run Meter)/' ../blade/fuzz/routes.blade >$(BUILD)/routes.blade
	$(COMPILER)/blade_rel build --nonfunc $(BUILD)/routes.blade ../blade/fuzz/run_routes.blade -o $(BUILD)/routes.elf
	@set -e; ct() { name=$(BUILD)/ct-$$1; shift; \
	    $(COMPILER)/blade1 --internal-dev "$$@" -o $$name-dev.elf; \
	    $(COMPILER)/blade_rel --internal-release "$$@" -o $$name-rel.elf; \
	    $(COMPILER)/blade1 build "$$@" -o $$name-dev-build.elf; \
	    $(COMPILER)/blade_rel build "$$@" -o $$name-rel-build.elf; }; \
	ct public $(CT)_public.blade $(CT)_entry.blade; \
	ct core --nonfunc $(CT_CORE) $(CT)_entry.blade; \
	ct sha --nonfunc $(CRYPTO)/sha256.blade $(CT)_entry.blade; \
	ct hmac --nonfunc $(CRYPTO)/hmac.blade $(CT_CORE) $(CRYPTO)/sha256.blade $(CT)_entry.blade; \
	ct hkdf --nonfunc $(CT_CORE) $(CRYPTO)/sha256.blade $(CRYPTO)/hmac.blade \
	    $(CRYPTO)/hkdf.blade $(CT)_hkdf.blade; \
	ct chacha --nonfunc $(CRYPTO)/chacha20.blade $(CT)_chacha20.blade; \
	ct crypto --nonfunc $(CT_MODULES) $(CT)_crypto.blade
	# Preserve source order for transfers between the six products.
	@set -e; profile() { dest=$$1; shift; \
	    $(COMPILER)/blade1 --internal-dev "$$@" -o $$dest-dev.elf; \
	    $(COMPILER)/blade_rel build "$$@" -o $$dest-build.elf; \
	    $(COMPILER)/blade_rel --internal-release "$$@" -o $$dest-tuned.elf; }; \
	for p in $(PROFILES); do \
	    src=../blade/codegen/$$p.blade; \
	    profile $(BUILD)/tier-$$p $$src; \
	    profile $(BUILD)/tier-$$p-wide $$src $(BUILD)/wide.blade; \
	done
	@set -e; for p in $(CHECKED); do \
	    $(COMPILER)/blade_rel build $(BENCH)/$$p.blade $(BENCH)/native/$$p.blade \
	        $(BENCH)/lib/*.blade -o $(BUILD)/bench-$$p.elf; \
	    $(COMPILER)/blade_rel --internal-release $(BENCH)/$$p.blade $(BENCH)/native/$$p.blade \
	        $(BENCH)/lib/*.blade -o $(BUILD)/opt-$$p.elf; \
	done
	@set -e; for image in $(NATIVE_IMAGES); do \
	    $(COMPILER)/blade1 verify $$image; $(COMPILER)/blade_rel verify $$image; \
	done

$(BUILD)/native-gcc $(BUILD)/native-clang: $(NATIVE) native.h $(HEADERS) | $(BUILD)
	$(@F:native-%=%) $(WARN) $(CFLAGS) $(NATIVE) -o $@

$(BUILD)/native-san: $(NATIVE) native.h $(HEADERS) | $(BUILD)
	gcc $(WARN) $(SAN) $(NATIVE) -o $@

native-check: native-images $(BUILD)/elf_audit $(BUILD)/native-gcc $(BUILD)/native-clang $(BUILD)/native-san
	@set -e; audit=$(BUILD)/elf_audit; image=$(COMPILER)/blade_rel; \
	    dir=$$(mktemp -d $(BUILD)/negative.XXXXXX); trap 'rm -rf "$$dir"' EXIT; \
	    reject() { reason=$$1; shift; rc=0; \
	        report=$$($$audit "$$@") || rc=$$?; \
	        test $$rc = 1 && echo "$$report" | grep -q "rejected $$reason$$" || \
	            { echo "expected $$reason for $$*: $$rc $$report"; exit 1; }; }; \
	    report=$$($$audit $$image --native); echo "$$report" | grep '^accepted native structural-only '; \
	    reject back-edge $$image; \
	    reject options $$image --native --secrets=rdi; \
	    reject options $$image --native --emit=$$dir/manifest; \
	    for good in $(CT_IMAGES) $(CHECKED:%=$(BUILD)/bench-%.elf) $(CODEGEN) $(PROFILE_IMAGES) $(OPT_IMAGES) $(PKG_IMAGES); do \
	        $$audit $$good --native | grep -q '^accepted native structural-only '; \
	    done; \
	    $(BUILD)/native-gcc $$dir $(NATIVE_IMAGES) >$(BUILD)/native-gcc.log; \
	    $(BUILD)/native-clang - $(NATIVE_IMAGES) >$(BUILD)/native-clang.log; \
	    $(BUILD)/native-san - $(NATIVE_IMAGES) >$(BUILD)/native-san.log; \
	    cmp $(BUILD)/native-gcc.log $(BUILD)/native-clang.log; \
	    cmp $(BUILD)/native-gcc.log $(BUILD)/native-san.log; \
	    cat $(BUILD)/native-gcc.log $(BUILD)/native-clang.log $(BUILD)/native-san.log; \
	    for bad in $$dir/*; do \
	        case $$bad in */exact-*) \
	            $$audit $$bad --native | grep -q '^accepted native structural-only '; \
	            $(COMPILER)/blade1 verify $$bad; $(COMPILER)/blade_rel verify $$bad; continue;; \
	            */incomplete-*) reason=elf;; *) reason=native-structure;; esac; \
	        reject $$reason $$bad --native; \
	        for c in blade1 blade_rel; do \
	            rc=0; $(COMPILER)/$$c verify $$bad >/dev/null 2>&1 || rc=$$?; \
	            test $$rc = 8 || { echo "unexpected $$c verify for $$bad: $$rc"; exit 1; }; \
	        done; \
	    done; echo native_replay=2

# Compile fresh images, but never execute the optional ISA paths on the host.
tuned-images: | $(BUILD)
	../../bootstrap.sh "$(abspath $(BUILD))/compiler"
	@set -e; for p in $(PROGRAMS); do \
	    $(BUILD)/compiler/blade_rel --internal-release $(BENCH)/$$p.blade \
	        $(BENCH)/native/$$p.blade $(BENCH)/lib/*.blade -o $(BUILD)/tuned-$$p.elf; \
	    $(BUILD)/compiler/blade1 verify $(BUILD)/tuned-$$p.elf; \
	done

sanitize: $(BUILD)/san $(FIXTURES) $(BUILD)/peak $(BUILD)/tuned-san tuned-images
	$(BUILD)/tuned-san $(IMAGES) $(BUILD)/san.cases
	python3 $(TEST) $(BUILD)/san $(BUILD)

# Every reference pass has private fixtures and consumes the same read-only
# compiler. Let parallel builds overlap the three CLI passes with replay.
.PHONY: reference-gcc reference-clang native-replay
reference-gcc reference-clang: reference-%: $(BUILD)/% $(FIXTURES) $(BUILD)/peak tuned-images
	python3 $(TEST) $(BUILD)/$* $(BUILD)

native-replay: tuned-images
	$(MAKE) native-check COMPILER=$(BUILD)/compiler

check: sanitize native-replay reference-gcc reference-clang $(BUILD)/tuned-gcc $(BUILD)/tuned-clang
	$(BUILD)/tuned-gcc $(IMAGES) $(BUILD)/gcc.cases
	$(BUILD)/tuned-clang $(IMAGES) $(BUILD)/clang.cases
	cmp $(BUILD)/gcc.cases $(BUILD)/clang.cases
	cmp $(BUILD)/gcc.cases $(BUILD)/san.cases
	$(BUILD)/compiler/blade1 --internal-dev $(MODULES) replay.blade -o $(BUILD)/replay-dev
	$(BUILD)/compiler/blade_rel --internal-release $(MODULES) replay.blade -o $(BUILD)/replay-release
	$(BUILD)/replay-dev <$(BUILD)/gcc.cases
	$(BUILD)/replay-release <$(BUILD)/clang.cases
	@echo tuned_replay=2

test: check

bench: check $(BUILD)/bench
	@echo auditor_loc=$$(cat $(AUDIT) | wc -l)
	$(BUILD)/bench $(BUILD)/BENCH.elf

clean:
	rm -rf $(BUILD)
