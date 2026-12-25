#!/bin/sh
# Linux x86-64. Run a cold bootstrap and the native correctness suites.
set -efu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}" ;; esac
full=0
case $#:${1:-} in
    0:) ;;
    1:--full) full=1 ;;
    *) echo "usage: ./test.sh [--full]" >&2; exit 1 ;;
esac

# /proc/uptime supplies monotonic centiseconds without an external date or
# time command. Prefix the fraction with 1 so 08 and 09 are not octal.
now_ms() {
    IFS=' .' read -r sec frac rest </proc/uptime
    printf '%s\n' "$((sec * 1000 + (1$frac - 100) * 10))"
}

# Count only explicit assertions and negative controls, not compiler
# invocations, timing samples or the number of lines in the source.
run() {
    name=$1 keys=$2
    shift 2
    output=$("$@") || {
        status=$?
        printf '%s\nFAIL %s (exit %d)\n' "$output" "$name" "$status" >&2
        exit "$status"
    }
    count=0
    for key in $keys; do
        value=
        for field in $output; do
            case $field in "$key"=*) value=${field#*=} ;; esac
        done
        case $value in
            ''|*[!0-9]*|0?*) printf 'Bad %s count in %s: %s\n' "$key" "$name" "$output" >&2; exit 1 ;;
        esac
        count=$((count + value))
    done
    if [ "$count" -le 0 ]; then
        printf 'FAIL %s: missing check count: %s\n' "$name" "$output" >&2
        exit 1
    fi
    total=$((total + count))
    printf 'ok  %-24s %6d\n' "$name" "$count"
}

start=$(now_ms)
./bootstrap.sh build
boot=$(now_ms)
total=2
printf 'ok  %-24s %6d\n' 'dev/release fixed points' "$total"
run 'CLI' 'checks controls' ./test/test_cli_native.sh build
run 'hex0/asm0' seed_checks ./test/blade/check_seed.sh
run 'Lisp0/boot' 'lisp_checks identical_erased native_runs' ./test/blade/check_lisp_boot.sh build/lisp0
run 'native dev/release' 'checks controls' ./test_native.sh build
run 'nonfunctional gates' nonfunc_checks ./test/nonfunc_native.sh build
run 'multi-module proofs' 'checks controls cert_flips' ./test/multimodule/check.sh build
run 'x86-64 ISA' 'checks negative_controls' ./test/blade/check_isa.sh --check
run 'Multiboot2 image' checks ./examples/unikernel/check.sh build
if [ -f test/blade/check_std.sh ]; then
    run 'standard library' 'sha_vectors slab_cycles ring_states permutations trace_pairs negative_controls' \
        ./test/blade/check_std.sh --built
fi
if [ "$full" -eq 1 ]; then
    run 'compiler contracts' 'exported_contracts stage0_stack_checks contract_negative_controls' \
        ./test/blade/check_contracts.sh
    run 'release intrinsics' 'fast_checks fast_controls' ./test/blade/check_fast.sh build/blade_rel
    run 'release loops' 'loop_checks loop_controls' ./test/blade/check_loops.sh build/blade_rel
    run 'proof cache' 'cache_checks cache_controls' ./test/proof_cache.sh --check build
    run 'native ELF audit' native_audit_checks ./test/native_elf_audit.sh build
    run 'grammar tables' 'grammar_bytes grammar_controls' ./test/blade/check_grammar_table.sh build
    run 'DST replay' 'replay_deterministic replayed' ./test/blade/dst.sh --check
    run 'seed simulator' 'undefined_flag_controls' ./test/blade/check_verify_seed.sh
    run 'kernel self-check' 'replayed_sequents rejected_controls source_mutants_rejected linked_kernel_mutants_rejected' \
        ./test/blade/check_kernel_self.sh build
    run 'ARM64' arm64_rejections ./test/arm64/check.sh
fi

# One complete input per benchmark. --check stops after checking the first
# result instead of running five more passes for a timing median.
tmp=$(mktemp -d build/checksums.XXXXXXXX)
trap 'rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM
passed=0
set +f
while read -r workload expected; do
    build/blade_rel --mode=release "bench/blade/$workload.blade" \
        "bench/blade/native/$workload.blade" bench/blade/lib/*.blade -o "$tmp/$workload"
    actual=$("$tmp/$workload" --check) || {
        printf 'FAIL %s: checksum run failed\n' "$workload" >&2
        exit 1
    }
    if [ "$actual" != "$expected" ]; then
        printf 'FAIL %s: expected %s, got %s\n' "$workload" "$expected" "$actual" >&2
        exit 1
    fi
    passed=$((passed + 1))
done <bench/blade/checksums.txt
[ "$passed" -eq 8 ]
printf 'ok  %-24s %6d\n' 'bench checksums (8/8)' "$passed"
total=$((total + passed))
end=$(now_ms)
printf 'PASS assertions=%d bootstrap_ms=%d suite_ms=%d\n' \
    "$total" "$((boot - start))" "$((end - boot))"
