#!/bin/sh
# Linux x86-64. Run a cold bootstrap and the native correctness suites.
set -efu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}" ;; esac
mutation_groups='mutations mutate_core mutate_map mutate_config mutate_json mutate_cbor mutate_resp mutate_uri
                 mutate_http1 mutate_h2frame mutate_websocket mutate_mux mutate_dns mutate_compress mutate_netaddr
                 mutate_utf8 mutate_csv mutate_sexpr mutate_bytes mutate_token-1 mutate_token-2 mutate_html-1 mutate_html-2
                 mutate_checksum mutate_blake2s mutate_sha256 mutate_chacha20 mutate_trace mutate_fd_io'
case $#:${1:-} in
    0:) groups='common cli_checks resources checksums' ;;
    1:--parity-cold) groups=parity_cold ;;
    1:--dst) groups=dst_keep ;;
    1:--isa-bench) groups=isa_bench ;;
    1:--cli) groups='cli_checks' ;;
    1:--proof-cache-bench) groups='proof_benchmark' ;;
    1:--mutations) groups=$mutation_groups ;;
    *:--witness) groups= ;;
    1:--full) groups="core cli_checks resources platform ct x25519 streams formats signatures tokens kdf examples library collections system state_models
                     audits caches replay schedules compiler $mutation_groups parity targets checksums" ;;
    *) echo "usage: ./test.sh [--full|--cli|--proof-cache-bench|--dst|--isa-bench|--parity-cold|--mutations|--witness [bytering|btree INDEX [--replay HEX]]]" >&2; exit 1 ;;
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
        # The RFC suites report the same vectors in both tiers. Require
        # both reports to agree and count the shared vectors only once.
        case $key in
            both:*) key=${key#both:} expect=dev ;;
            *) expect=once ;;
        esac
        value= tier=
        for field in $output; do
            case $field in
                dev|release) tier=$field ;;
                "$key"=*)
                    case $expect:$tier in
                        dev:dev) first=$field expect=release; continue ;;
                        release:release) [ "$first" = "$field" ] || break ;;
                        once:*) ;;
                        *) value=; break ;;
                    esac
                    value=${field#*=} expect=done ;;
            esac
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

check() {
    case $1 in
        portable|effects_demo) run "$2" "$3" "$tmp/matrix" "$1" "$tmp/$1" "$(command -v node || :)" ;;
        *) run "$2" "$3" "$tmp/matrix" "$1" "$tmp/$1" ;;
    esac
    : >"$tmp/$1.ran"
}

parity_cold() {
    check cold 'boot/grammar parity' 'parity_checks parity_controls'
    printf '%s\n' "$output"
}

dst_keep() {
    check dst_keep 'DST replay' 'replay_deterministic replayed replay_controls'
    printf '%s\n' "$output"
}

isa_bench() {
    check isa_bench 'x86-64 ISA' 'checks negative_controls'
    printf '%s\n' "$output"
}

# Native tables share a verified runner, not a workspace or output image.
native() {
    run "$2" "$3" "$tmp/runner" "$1" "$tmp/$1"
    : >"$tmp/$1.ran"
}

proof_benchmark() {
    native proof_bench 'proof cache' 'cache_checks cache_controls'
    printf '%s\n' "$output"
}

cli_checks() {
    native cli_native 'CLI' 'checks controls'
    if [ "$groups" = cli_checks ]; then printf '%s\n' "$output"; fi
}

resources() {
    native nonfunc 'nonfunctional gates' nonfunc_checks
}

common() {
    native seed 'hex0/asm0' seed_checks
    native lisp_boot 'Lisp0/boot' 'lisp_checks identical_erased native_runs'
    run 'native dev/release' 'checks controls' ./test_native.sh build
    check multimodule 'multi-module proofs' 'checks controls cert_flips'
    native generics_fn 'generic functions' 'generic_image_comparisons generic_controls'
    native generic_types 'generic data types' 'datatype_comparisons datatype_controls'
    native ergonomics 'layouts and n-ary ops' 'ergonomics_checks ergonomics_controls'
    check conditional 'conditional compilation' 'manifest_checks manifest_controls'
    native sans_io 'sans-I/O closure' 'sans_io_schedules sans_io_checks sans_io_controls'
    check isa 'x86-64 ISA' 'checks negative_controls'
    run 'Multiboot2 image' checks ./examples/unikernel/check.sh build
    native "${1:-std}" 'standard library' 'sha_vectors slab_cycles ring_states permutations trace_pairs negative_controls
        hmac_rfc4231 hmac_extra_vectors hmac_tag_mutations hmac_trace_pairs
        hkdf_rfc5869 hkdf_prk_mutations hkdf_rejected_lengths hkdf_prefixes hkdf_trace_pairs
        native_ct_scalar_verified native_ct_full_verified'
}

core() {
    common std_full
    for field in $output; do
        case $field in native_ct_full_verified=*) printf '    standalone Dev subset: %s\n' "$field";; esac
    done
}

platform() {
    native std_cli 'std module discovery' std_cli_checks
    native cli_errors 'CLI exit contracts' cli_exit_controls
    native effects 'effect specialization' 'effects_checks effects_controls'
    if command -v node >/dev/null 2>&1; then
        node test/effects/validate.js "$tmp/effects"
    fi
    check std_stress 'standard library stress' stress_cases
    printf '%s\n' "$output"
}

ct() {
    native ct_verify 'native CT verification' 'ct_verified_images ct_rejected_images ct_rejected_builds'
    printf '    %s\n' "$output"
    native chacha20 'ChaCha20-Poly1305' 'both:rfc8439_vectors both:edge_lengths both:tamper_bits ct_trace_pairs'
    for field in $output; do
        case $field in
            chacha20_*_rfc_verify_exit=8) printf '    RFC vector harness: %s (expected refusal)\n' "$field";;
            chacha20_*_verify_exit=0) printf '    closed CT harness: %s (certified)\n' "$field";;
        esac
    done
}

x25519() {
    native x25519 'X25519' 'both:rfc7748_vectors both:x25519_edges x25519_step_controls
        x25519_ct_checks x25519_trace_pairs'
}

streams() {
    native encoding 'RFC 4648 Hex and Base64' \
        'encoding_rfc_vectors encoding_alphabet_bytes encoding_ct_verified encoding_trace_pairs'
    native aead_stream 'framed AEAD stream' 'stream_vectors stream_sizes stream_bit_flips stream_trace_pairs
        stream_verifications stream_step_controls'
    native noise 'Noise KK transport' 'noise_vectors noise_flips noise_truncations noise_ct_images
        noise_dst_images noise_step_controls noise_stack_controls'
    native io 'number formatting and I/O' 'io_outputs io_controls'
}

formats() {
    native stream_properties 'stream and CIDR checks' 'property_checks property_replays property_rejected'
    native checksum 'streaming checksums' \
        'checksum_vectors checksum_prefixes checksum_splits checksum_controls'
    native json 'streaming JSON' 'json_images json_step_controls json_stack_controls'
    native h2frame 'HTTP/2 binary framing' 'h2frame_splits h2frame_schedules h2frame_preface_errors
        h2frame_invalid h2frame_verifications h2frame_controls'
    native sexpr 'streaming S-expressions' 'sexpr_images sexpr_step_controls sexpr_stack_controls'
    native html 'HTML fragments' 'html_images html_step_controls html_stack_controls html_controls'
    native bytes 'byte slices' 'bytes_runs bytes_controls'
    native blake2s 'BLAKE2s-256' 'blake2s_vectors blake2s_digest_mutations blake2s_trace_pairs
        blake2s_ct_images blake2s_step_controls blake2s_invalid_lengths'
}

signatures() {
    native ed25519 'Ed25519' 'ed25519_vectors ed25519_mutations ed25519_malformed ed25519_lengths
        ed25519_ct_images ed25519_controls'
}

tokens() {
    native token 'signed capability tokens' 'token_vectors token_tampers token_signed_rejections
        token_ct_images token_controls'
}

kdf() {
    native packet_properties 'signed packet logs' 'property_checks property_replays'
    native sha512 'SHA-512 and SHA-384' 'sha512_vectors sha512_mutations sha512_splits sha512_invalid_lengths
        sha512_trace_pairs sha512_ct_images sha512_controls'
    native kdf 'PBKDF2, HMAC and HKDF' 'kdf_pb_vectors kdf_mac_vectors kdf_hk_vectors kdf_max_outputs
        kdf_invalid kdf_trace_pairs kdf_ct_images kdf_controls'
}

examples() {
    native host 'host effects' 'host_checks host_replays host_controls'
    native examples 'verified CLI examples' example_checks
    check html_template 'staged HTML' 'html_template_trials html_template_rejections html_template_budgets'
    check portable 'portable filters' 'portable_checks portable_runs portable_v8_runs'
    printf '    %s\n' "$output"
}

library() {
    native utf8 'RFC 3629 UTF-8' 'utf8_code_points utf8_checks utf8_controls'
    native http1 'sans-IO HTTP/1.1' 'http1_images http1_audits http1_controls'
    native dns 'DNS wire codec' 'dns_wire_cases dns_posts dns_audits dns_controls'
    native cbor 'RFC 8949 CBOR' 'cbor_appendix cbor_mutations cbor_bound_controls'
    native websocket 'RFC 6455 WebSocket' 'ws_splits ws_roundtrips ws_rejections ws_controls'
    native resp 'RESP2 and RESP3' \
        'resp_splits resp_schedules resp_truncations resp_octets resp_audits resp_controls'
    native csv 'RFC 4180 CSV' 'csv_values csv_splits csv_controls'
    native uri 'URI references' 'uri_runs uri_controls'
    native config 'bounded configuration' 'config_runs config_audits config_raw_bytes config_controls'
    native compress 'LZ77 blocks' 'compress_runs compress_audits compress_controls'
    native sort_u64 'bounded u64 sort' 'sort_u64_permutations sort_u64_audits sort_u64_controls'
}

collections() {
    native collections 'bounded collections' 'collection_runs collection_audits collection_controls'
    native timer 'virtual clock and timers' 'timer_images timer_audits timer_controls'
    native opaque 'opaque state' 'opaque_controls opaque_images'
    native trace 'structured trace ring' 'trace_positions trace_bit_flips trace_truncations trace_controls'
    native btree 'ordered B-tree' 'btree_ops btree_audits btree_controls'
    native mux 'sans-IO stream mux' 'mux_splits mux_transfers mux_bad_frames mux_audits mux_controls'
    native property 'property testing' 'property_checks property_replays property_rejected'
    native bytering 'byte ring invariants' 'bytering_states bytering_audits bytering_controls'
}

state_models() {
    native system_properties 'system model checks' 'property_checks property_replays property_rejected'
}

system() {
    native ceilings 'stdlib ceilings' 'step_cuts stack_cuts proof_cuts'
    native async_io 'sans-IO frames and epoll' 'async_replays async_audits async_controls async_live_bytes'
    native io_uring 'io_uring slot ownership' 'uring_orders uring_controls uring_verified uring_live'
    native netaddr 'IP, CIDR and routing' 'netaddr_vectors netaddr_malformed netaddr_roundtrips
        netaddr_containment netaddr_lpm netaddr_audits netaddr_controls'
}

audits() {
    native proving 'implementation contracts' 'hint_audits frame_checks swaps witness_checks'
    native projections 'kernel projections' 'projection_checks projection_controls'
    native strict_corpus 'strict proof corpus' \
        'strict_exports strict_loops strict_images strict_runs strict_controls'
    native contracts 'compiler contracts' 'exported_contracts stage0_stack_checks contract_negative_controls'
    native fast 'release intrinsics' 'fast_checks fast_controls'
    native loops 'release loops' 'loop_checks loop_controls'
    native opt_edges 'optimizer edges' 'opt_edge_checks opt_edge_controls'
}

caches() {
    native proof_cache 'proof cache' 'cache_checks cache_controls'
    check cache 'cache invalidation' 'cache_checks cache_controls'
    native cache_dag 'cache diamond DAG' 'dag_matches dag_vc_controls dag_bit_flips'
    native scoreboard 'scoreboard schema' scoreboard_rows
}

replay() {
    run 'compiler size and audit' 'report_rows report_controls' ./bench/check_report.sh --check build
    check elf_profile 'ELF profile' 'profile_rows profile_controls'
    check native_elf 'native ELF audit' native_audit_checks
    native width_guard 'integer widths' width_checks
    check tval_units 'native audit units' tval_unit_checks
    check verify_sweep 'native audit sweep' 'certified_images gap_cases tampered_images'
    native grammar_table 'grammar tables' 'grammar_bytes grammar_controls'
}

schedules() {
    check consensus 'consensus DST' 'consensus_ticks consensus_audits consensus_controls'
    check dst 'DST replay' 'replay_deterministic replayed replay_controls'
    check dst_dag 'DST DAG/cache/trust' 'dst_dag_checks dst_dag_controls dst_dag_trace_matches dst_dag_cli_controls'
    native status_app 'status board' 'status_schedules status_controls status_budgets'
}

build_witness() {
    build/blade_rel build src/lex.blade src/parse.blade src/mutate.blade src/std/encoding/io.blade src/std/system/fd_io.blade \
        src/std/testing/property_cli.blade test/blade/support.blade test/runner/process.blade test/runner/fixtures.blade \
        test/mutation/witness.blade -o "$tmp/witness"
}

mutations() {
    run 'AST mutation testing' mutation_cases ./test/mutation/check.sh build
    build_witness
    run 'mutation witnesses' 'mutation_witnesses mutation_controls' "$tmp/witness" "$tmp/witnesses"
}

compiler() {
    native verify_seed 'seed simulator' undefined_flag_controls
    native seed_elf_audit 'seed ELF audit' 'seed_elf_checks seed_elf_controls'
    native frontend_controls 'frontend controls' 'table_and_arena_checks attribute_controls frontend_rejections frontend_positives
        depth_controls frontend_roundtrips erasure_checks pure_frontend_checks'
    check frontend_fuzz 'frontend properties' 'frontend_valid frontend_invalid frontend_fuzz_controls'
    check diff_fuzz 'differential fuzzer' 'diff_batches diff_functions diff_runs diff_verifications'
    native middle 'middle pipelines' 'arithmetic_checks middle_pipelines middle_rejections boot_middle_matches'
    native proof 'proof replay' 'proof_checks boot_proof_matches proof_adapter_matches'
    native compiler_units 'compiler units' \
        'backend_checks boot_cli_cases boot_backend_runs
        backend_interface_checks library_checks digest_pairs byte_comparisons
        library_checked_replays library_precondition_rejections'
}

parity() {
    check effects_demo 'portable color handlers' 'effects_demo_checks effects_demo_controls'
    check boot_grammar 'boot/grammar parity' 'parity_checks parity_controls'
    native rich_enums 'rich enum payloads' 'enum_runs enum_audits enum_controls'
    native boot_erasure 'boot erasure parity' 'erased_images erasure_runs erasure_controls'
    native decisions 'cond and match' 'decision_checks decision_controls'
    native kernel_self 'kernel self-check' \
        'replayed_sequents rejected_controls source_mutants_rejected linked_kernel_mutants_rejected'
    check kernel_fuzz 'kernel property tests' 'fuzz_proofs fuzz_words fuzz_false_goals'
}

targets() {
    native arm64 'ARM64' 'arm64_checksums arm64_rejections'
    native wasm_pure 'Wasm32 validation' 'wasm_pure_checks wasm_pure_controls'
    native diagnostics 'diagnostics' 'diag_checks diag_controls'
}

# Use one full-scale input per benchmark without collecting timing samples.
checksums() {
    mkdir "$tmp/bench"
    passed=0
    set +f
    while read -r workload expected; do
        build/blade_rel --internal-release "bench/blade/$workload.blade" \
            "bench/blade/native/$workload.blade" bench/blade/lib/*.blade -o "$tmp/bench/$workload"
        actual=$("$tmp/bench/$workload" --check) || {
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
}

start=$(now_ms)
./bootstrap.sh build
boot=$(now_ms)
total=2
printf 'ok  %-24s %6d\n' 'dev/release fixed points' "$total"

# The bootstrapped compilers are read-only from here on. Run fixed groups
# of independent suites, each using its own scratch files. Wait for every
# group before cleanup, even when one fails or a signal interrupts wait.
tmp=
trap 'wait; rm -rf "$tmp"' 0
trap 'exit 1' HUP INT TERM
tmp=$(mktemp -d build/suite.XXXXXXXX)
if [ "${1:-}" = --witness ]; then
    shift
    build_witness
    "$tmp/witness" "$tmp/witnesses" "$@"
    exit 0
fi
set +f
build/blade_rel build src/lex.blade src/parse.blade src/std/encoding/io.blade src/std/system/fd_io.blade \
    test/blade/support.blade test/runner/*.blade -o "$tmp/runner"
build/blade_rel build src/lex.blade src/parse.blade src/std/encoding/io.blade src/std/system/fd_io.blade test/blade/support.blade \
    test/runner/process.blade test/runner/boot_files.blade test/runner/workspace.blade \
    test/runner/fixtures.blade test/runner/tree.blade test/runner/syntax.blade \
    test/runner/library.blade test/runner/trials.blade test/runner/check/*.blade test/runner/parity/*.blade -o "$tmp/matrix"
set -f
if [ "${1:-}" = --full ] || [ "${1:-}" = --mutations ]; then
    build/blade_rel build src/lex.blade src/parse.blade src/mutate.blade src/std/encoding/io.blade src/std/system/fd_io.blade \
        test/blade/support.blade test/runner/process.blade test/mutation/campaign.blade -o "$tmp/campaign"
fi
jobs=
for group in $groups; do
    (
        total=0
        case $group in
            mutate_*)
                suite=${group#mutate_}
                run "$suite mutation kills" 'stdlib_test_kills stdlib_proof_kills' "$tmp/campaign" "$tmp/$group" "$suite"
                if [ "$groups" = "$mutation_groups" ]; then printf '%s\n' "$output"; fi ;;
            *) "$group" ;;
        esac
        printf '%s\n' "$total" >"$tmp/$group.count"
    ) >"$tmp/$group.out" 2>"$tmp/$group.err" &
    jobs="$jobs $!:$group"
done

# Replay both streams in declaration order and count only successful groups.
for job in $jobs; do
    group=${job#*:}
    status=0
    wait "${job%:*}" || status=$?
    cat "$tmp/$group.out"
    cat "$tmp/$group.err" >&2
    if [ "$status" -ne 0 ]; then exit "$status"; fi
    read -r count <"$tmp/$group.count"
    [ "$count" -gt 0 ]
    total=$((total + count))
done
# Every executable Blade check belongs in the full run.
if [ "${1:-}" = --full ]; then
    for suite in projections multimodule conditional native_elf diagnostics cli_native cli_errors arm64 wasm_pure ct_verify proof_cache nonfunc seed lisp_boot contracts strict_corpus verify_seed \
        dst dst_dag consensus cache elf_profile tval_units verify_sweep portable html_template effects_demo \
        ceilings boot_grammar isa std_stress frontend_fuzz diff_fuzz kernel_fuzz \
        loops examples std_cli host cache_dag status_app sans_io \
        seed_elf_audit grammar_table frontend_controls boot_erasure middle proof kernel_self \
        std_full bytes sort_u64 timer opaque btree property stream_properties packet_properties system_properties bytering scoreboard compiler_units; do
        [ -f "$tmp/$suite.ran" ] || { echo "FAIL omitted $suite" >&2; exit 1; }
    done
    for table in test/runner/library.cases test/runner/crypto.cases test/runner/system.cases test/runner/optimizer.cases test/runner/language.cases; do
        while IFS='|' read -r suite fields; do
            case $suite in ''|'#'*) continue ;; esac
            if [ ! -f "$tmp/$suite.ran" ]; then
                echo "FAIL omitted native suite: $suite" >&2
                exit 1
            fi
        done <"$table"
    done
    set +f
    for suite in test/blade/check_*.sh test/blade/*/check_*.sh; do
        if [ -x "$suite" ]; then
            echo "FAIL omitted suite: $suite" >&2
            exit 1
        fi
    done
fi
end=$(now_ms)
printf 'PASS assertions=%d bootstrap_ms=%d suite_ms=%d\n' \
    "$total" "$((boot - start))" "$((end - boot))"
