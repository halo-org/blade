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
run 'generic functions' 'generic_image_comparisons generic_controls' ./test/blade/check_generics_fn.sh build
run 'generic data types' 'datatype_comparisons datatype_controls' ./test/blade/check_generic_types.sh build
run 'conditional compilation' 'manifest_checks manifest_controls' ./test/conditional/check.sh build
run 'sans-I/O closure' 'sans_io_schedules sans_io_checks sans_io_controls' ./test/sans_io/check.sh build
run 'x86-64 ISA' 'checks negative_controls' ./test/blade/check_isa.sh --check
run 'Multiboot2 image' checks ./examples/unikernel/check.sh build
set -- --built
if [ "$full" -eq 1 ]; then set -- "$@" --require-ct; fi
run 'standard library' 'sha_vectors slab_cycles ring_states permutations trace_pairs negative_controls
    hmac_rfc4231 hmac_extra_vectors hmac_tag_mutations hmac_trace_pairs
    hkdf_rfc5869 hkdf_prk_mutations hkdf_rejected_lengths hkdf_prefixes hkdf_trace_pairs
    native_ct_scalar_verified native_ct_full_verified' ./test/blade/check_std.sh "$@"
if [ "$full" -eq 1 ]; then
    for field in $output; do
        case $field in native_ct_full_verified=*) printf '    standalone Dev subset: %s\n' "$field";; esac
    done
    run 'CLI exit contracts' cli_exit_controls ./test/blade/check_cli_errors.sh build
    run 'standard library stress' stress_cases ./test/blade/check_std_stress.sh --built build
    printf '%s\n' "$output"
    run 'native CT verification' 'ct_verified_images ct_rejected_images ct_rejected_builds' ./test/blade/check_ct_verify.sh build
    printf '    %s\n' "$output"
    run 'ChaCha20-Poly1305' 'rfc8439_vectors edge_lengths tamper_bits ct_trace_pairs' \
        ./test/blade/check_chacha20.sh --built build
    for field in $output; do
        case $field in
            chacha20_*_rfc_verify_exit=8) printf '    RFC vector harness: %s (expected refusal)\n' "$field";;
            chacha20_*_verify_exit=0) printf '    closed CT harness: %s (certified)\n' "$field";;
        esac
    done
    run 'X25519' 'rfc7748_vectors x25519_edges x25519_step_controls
        x25519_ct_checks x25519_trace_pairs' \
        ./test/blade/check_x25519.sh --built build
    run 'RFC 4648 Hex and Base64' 'encoding_rfc_vectors encoding_alphabet_bytes encoding_ct_verified encoding_trace_pairs' \
        ./test/blade/check_encoding.sh build
    run 'framed AEAD stream' 'stream_vectors stream_sizes stream_bit_flips stream_trace_pairs
        stream_verifications stream_step_controls' ./test/blade/check_aead_stream.sh build
    run 'Noise KK transport' 'noise_vectors noise_flips noise_truncations noise_ct_images
        noise_dst_images noise_step_controls noise_stack_controls' ./test/blade/check_noise.sh build
    run 'number formatting and I/O' 'io_outputs io_controls' ./test/blade/check_io.sh build
    run 'streaming checksums' 'checksum_vectors checksum_prefixes checksum_splits checksum_controls' \
        ./test/blade/check_checksum.sh build
    run 'streaming JSON' 'json_images json_step_controls json_stack_controls' ./test/blade/check_json.sh build
    run 'HTTP/2 binary framing' 'h2frame_splits h2frame_schedules h2frame_preface_errors
        h2frame_invalid h2frame_verifications h2frame_controls' ./test/blade/check_h2frame.sh build
    run 'streaming S-expressions' 'sexpr_images sexpr_step_controls sexpr_stack_controls' \
        ./test/blade/check_sexpr.sh build
    run 'byte slices' 'bytes_runs bytes_controls' ./test/blade/check_bytes.sh build
    run 'BLAKE2s-256' 'blake2s_vectors blake2s_digest_mutations blake2s_trace_pairs
        blake2s_ct_images blake2s_step_controls blake2s_invalid_lengths' ./test/blade/check_blake2s.sh build
    run 'Ed25519' 'ed25519_vectors ed25519_mutations ed25519_malformed ed25519_lengths
        ed25519_ct_images ed25519_controls' ./test/blade/check_ed25519.sh build
    run 'signed capability tokens' 'token_vectors token_tampers token_signed_rejections
        token_ct_images token_controls' ./test/blade/check_token.sh build
    run 'SHA-512 and SHA-384' 'sha512_vectors sha512_mutations sha512_splits sha512_invalid_lengths
        sha512_trace_pairs sha512_ct_images sha512_controls' ./test/blade/check_sha512.sh build
    run 'PBKDF2, HMAC and HKDF' 'kdf_pb_vectors kdf_mac_vectors kdf_hk_vectors kdf_max_outputs
        kdf_invalid kdf_trace_pairs kdf_ct_images kdf_controls' ./test/blade/check_kdf.sh build
    run 'verified CLI examples' example_checks ./test/blade/check_examples.sh build
    run 'portable filters' 'portable_checks portable_runs portable_v8_runs' ./test/blade/check_portable.sh build
    printf '    %s\n' "$output"
    run 'RFC 3629 UTF-8' 'utf8_code_points utf8_checks utf8_controls' ./test/blade/check_utf8.sh build
    run 'sans-IO HTTP/1.1' 'http1_images http1_audits http1_controls' ./test/blade/check_http1.sh build
    run 'DNS wire codec' 'dns_wire_cases dns_posts dns_audits dns_controls' ./test/blade/check_dns.sh build
    run 'RFC 8949 CBOR' 'cbor_appendix cbor_mutations cbor_bound_controls' \
        ./test/blade/check_cbor.sh build
    run 'RFC 6455 WebSocket' 'ws_splits ws_roundtrips ws_rejections ws_controls' \
        ./test/blade/check_websocket.sh build
    run 'RESP2 and RESP3' 'resp_splits resp_schedules resp_truncations resp_octets resp_audits resp_controls' \
        ./test/blade/check_resp.sh build
    run 'RFC 4180 CSV' 'csv_values csv_splits csv_controls' ./test/blade/check_csv.sh build
    run 'URI references' 'uri_runs uri_controls' ./test/blade/check_uri.sh build
    run 'bounded configuration' 'config_runs config_audits config_raw_bytes config_controls' ./test/blade/check_config.sh build
    run 'LZ77 blocks' 'compress_runs compress_audits compress_controls' \
        ./test/blade/check_compress.sh build
    run 'bounded u64 sort' 'sort_u64_permutations sort_u64_audits sort_u64_controls' \
        ./test/blade/check_sort_u64.sh build
    run 'bounded collections' 'collection_runs collection_audits collection_controls' \
        ./test/blade/check_collections.sh build
    run 'virtual clock and timers' 'timer_images timer_audits timer_controls' \
        ./test/blade/check_timer.sh build
    run 'structured trace ring' 'trace_positions trace_bit_flips trace_truncations trace_controls' \
        ./test/blade/check_trace.sh build
    run 'ordered B-tree' 'btree_ops btree_audits btree_controls' \
        ./test/blade/check_btree.sh build
    run 'sans-IO stream mux' 'mux_splits mux_transfers mux_bad_frames mux_audits mux_controls' \
        ./test/blade/check_mux.sh build
    run 'byte ring invariants' 'bytering_states bytering_audits bytering_controls' \
        ./test/blade/check_bytering.sh build
    run 'sans-IO frames and epoll' 'async_replays async_audits async_controls async_live_bytes' \
        ./test/blade/check_async_io.sh build
    run 'io_uring slot ownership' 'uring_orders uring_controls uring_verified uring_live' \
        ./test/blade/check_io_uring.sh build
    run 'IP, CIDR and routing' 'netaddr_vectors netaddr_malformed netaddr_roundtrips
        netaddr_containment netaddr_lpm netaddr_audits netaddr_controls' \
        ./test/blade/check_netaddr.sh build
    run 'strict proof corpus' 'strict_exports strict_loops strict_images strict_runs strict_controls' \
        ./test/blade/check_strict_corpus.sh build
    run 'compiler contracts' 'exported_contracts stage0_stack_checks contract_negative_controls' \
        ./test/blade/check_contracts.sh
    run 'release intrinsics' 'fast_checks fast_controls' ./test/blade/check_fast.sh build/blade_rel
    run 'release loops' 'loop_checks loop_controls' ./test/blade/check_loops.sh build/blade_rel
    run 'optimizer edges' 'opt_edge_checks opt_edge_controls' ./test/blade/check_opt_edges.sh build/blade_rel
    run 'proof cache' 'cache_checks cache_controls' ./test/proof_cache.sh --check build
    run 'cache invalidation' 'cache_checks cache_controls' ./test/blade/check_cache.sh
    run 'cache diamond DAG' 'dag_matches dag_vc_controls dag_bit_flips' ./test/blade/check_cache_dag.sh build
    run 'scoreboard schema' scoreboard_rows ./test/blade/check_scoreboard.sh build
    run 'compiler size and audit' 'report_rows report_controls' ./bench/check_report.sh --check build
    run 'native ELF audit' native_audit_checks ./test/native_elf_audit.sh build
    run 'native audit units' tval_unit_checks ./test/blade/check_tval_units.sh build
    run 'native audit sweep' 'certified_images gap_cases tampered_images' \
        ./test/blade/check_verify_sweep.sh build
    run 'grammar tables' 'grammar_bytes grammar_controls' ./test/blade/check_grammar_table.sh build
    run 'consensus DST' 'consensus_ticks consensus_audits consensus_controls' \
        ./test/blade/check_consensus.sh build
    run 'DST replay' 'replay_deterministic replayed replay_controls' ./test/blade/check_dst.sh build
    run 'DST DAG/cache/trust' 'dst_dag_checks dst_dag_controls dst_dag_trace_matches dst_dag_cli_controls' \
        ./test/blade/check_dst_dag.sh --built build
    run 'seed simulator' undefined_flag_controls ./test/blade/check_verify_seed.sh build
    run 'seed ELF audit' 'seed_elf_checks seed_elf_controls' ./test/blade/check_seed_elf_audit.sh build
    run 'frontend controls' 'table_and_arena_checks frontend_rejections frontend_positives
        depth_controls frontend_roundtrips erasure_checks' ./test/blade/check_frontend_controls.sh build
    run 'frontend properties' 'frontend_valid frontend_invalid frontend_fuzz_controls' \
        ./test/blade/check_frontend_fuzz.sh build
    run 'differential fuzzer' 'diff_batches diff_functions diff_runs diff_verifications' \
        ./test/blade/check_diff_fuzz.sh build
    run 'compiler units' 'arithmetic_checks middle_pipelines middle_rejections boot_middle_matches
        proof_checks boot_proof_matches backend_checks boot_cli_cases boot_backend_runs
        backend_interface_checks library_checks digest_pairs byte_comparisons
        library_checked_replays library_precondition_rejections' ./test/blade/check_compiler_units.sh build
    run 'boot/grammar parity' 'parity_checks parity_controls' ./test/blade/check_boot_grammar_parity.sh --built build
    run 'rich enum payloads' 'enum_runs enum_audits enum_controls' ./test/blade/check_rich_enums.sh build
    run 'boot erasure parity' 'erased_images erasure_runs erasure_controls' ./test/blade/check_boot_erasure.sh build
    run "cond and match" "decision_checks decision_controls" ./test/blade/check_decisions.sh build
    run 'kernel self-check' 'replayed_sequents rejected_controls source_mutants_rejected linked_kernel_mutants_rejected' \
        ./test/blade/check_kernel_self.sh build
    run 'kernel property tests' 'fuzz_proofs fuzz_words fuzz_false_goals' ./test/blade/check_kernel_fuzz.sh build
    run 'ARM64' 'arm64_checksums arm64_rejections' ./test/arm64/check.sh build
    run 'Wasm32 validation' 'wasm_pure_checks wasm_pure_controls' ./test/wasm32_native/check_pure.sh build
    run 'diagnostics' 'diag_checks diag_controls' ./test/blade/check_diagnostics.sh build
fi

# Use one full-scale input per benchmark without collecting timing samples.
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
