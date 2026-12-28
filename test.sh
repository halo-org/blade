#!/bin/sh
# Linux x86-64. Run a cold bootstrap and the native correctness suites.
set -efu
export LC_ALL=C CDPATH=
case $0 in */*) cd "${0%/*}" ;; esac
mutation_groups='mutations self6_constants self6_ct-layout self6_ct-input self6_ct-arms self6_ct-nodes
                 self6_limits-layout self6_limits-bounds self6_limits-loops
                 self6_limits-calls self6_limits-costs self6_limits-contracts
                 self2_lex-1 self2_lex-2 self2_lex-3 self2_lex-4 self2_parse-1 self2_parse-2
                 self2_parse-3 self2_parse-4 self2_parse-5 self2_parse-6 self2_parse-7 self2_check-1
                 self2_check-2 self2_check-3 self2_check-4 self2_check-5 self2_check-6 self2_check-7
                 self2_check-8 self2_check-9 self2_mir-1 self2_mir-2 self2_mir-3 self2_mir-4
                 self2_mir-5 self2_vcgen-1 self2_vcgen-2 self2_vcgen-3 self2_vcgen-4 self2_vcgen-5
                 self2_vcgen-6 self2_x64-1 self2_x64-2
                 self3_relopt self3_elf64 self3_session self3_manifest self3_patterns self3_mutate
                 self3_comptime self3_comptime-limits
                 self4_diag-format self4_diag self4_cache-files self4_cache self4_cache-search
                 self7_generics-1 self7_generics-2 self7_generics-3 self7_generics-4
                 self7_static-1 self7_static-2 self7_static-3 self7_static-4
                 self8_cli-core self8_cli-files self8_cli-mutations
                 self8_cli-inspect self8_cli-dispatch self8_cli-targets
                 self9_audit-cli self9_audit-metrics self9_audit-truth self9_audit-compact
                 self9_audit-trust self9_audit-clauses self9_audit-status self9_audit-reports
                 self10_query-edges self10_query-effects self10_query-gaps
                 self10_providers-load self10_providers-rows self10_image-frames self10_image-relax
                 self11_normalize-bindings self11_normalize-plans self11_normalize-tree
                 self11_normalize-control self11_sources self11_visibility
                 self12_effects-1 self12_effects-2 self12_effects-3 self12_effects-4
                 self12_effects-5 self12_effects-6 self12_effects-7 self12_effects-8
                 self12_effects-9 self12_effects-10 self12_effects-11 self12_effects-12
                 self13_loans-shapes self13_loans-paths self13_loans-calls
                 self13_loans-access self13_loans-check
                 self14_ctx-diagnostics self14_ctx-failures self14_ctx-symbols self14_ctx-resolve
                 self14_ctx-layout self14_ctx-types self14_ctx-fields self14_ctx-constants
                 mutate_core mutate_map mutate_config mutate_json mutate_cbor mutate_resp mutate_uri
                 mutate_http1 mutate_h2frame mutate_websocket mutate_mux mutate_dns mutate_compress mutate_netaddr
                 mutate_utf8 mutate_csv mutate_sexpr mutate_bytes mutate_token-1 mutate_token-2 mutate_html-1 mutate_html-2
                 mutate_checksum mutate_blake2s mutate_sha256 mutate_chacha20 mutate_trace mutate_fd_io
                 mutate_sha512 mutate_hmac mutate_hkdf mutate_kdf mutate_aead_stream mutate_ed25519-1
                 mutate_ed25519-2 mutate_x25519 mutate_noise-1 mutate_noise-2 mutate_noise-3 mutate_noise-4
                 mutate_reactor mutate_consensus mutate_host_mem mutate_host_data
                 mutate_io mutate_buffered mutate_generators mutate_console'
case $#:${1:-} in
    0:) groups='common cli_checks resources checksums' ;;
    1:--parity-cold) groups=parity_cold ;;
    1:--dst) groups=dst_keep ;;
    1:--isa-bench) groups=isa_bench ;;
    1:--cli) groups='cli_checks' ;;
    1:--proof-cache-bench) groups='proof_benchmark' ;;
    1:--mutations) groups=$mutation_groups ;;
    *:--witness) groups= ;;
    1:--full) groups="common cli_checks resources platform ct x25519 streams formats signatures tokens kdf examples library collections system state_models
                     audits caches replay schedules compiler $mutation_groups parity targets checksums" ;;
    *) echo "usage: ./test.sh [--full|--cli|--proof-cache-bench|--dst|--isa-bench|--parity-cold|--mutations|--witness [bytering|btree INDEX [--replay HEX]]]" >&2; exit 1 ;;
esac

# /proc/uptime supplies monotonic centiseconds without an external date or
# time command. Prefix the fraction with 1 so 08 and 09 are not octal.
now_ms() {
    IFS=' .' read -r sec frac rest </proc/uptime
    printf '%s\n' "$((sec * 1000 + (1$frac - 100) * 10))"
}

build_witness() {
    build/blade_rel build src/lex.blade src/parse.blade src/mutate.blade src/std/encoding/io.blade src/std/system/fd_io.blade \
        src/std/testing/property_cli.blade test/blade/support.blade test/runner/process.blade test/runner/fixtures.blade \
        test/mutation/witness.blade -o "$tmp/witness"
}

build_compiler_campaign() {
    build/blade_rel build src/lex.blade src/parse.blade src/mutate.blade src/std/encoding/io.blade src/std/system/fd_io.blade \
        test/blade/support.blade test/runner/process.blade test/mutation/compiler/watch.blade test/mutation/compiler/campaign.blade \
        "test/mutation/compiler/$1.blade" -o "$tmp/$1"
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
    build_witness
    build_compiler_campaign wave6
    build_compiler_campaign wave3
    build_compiler_campaign wave2
    build_compiler_campaign wave4
    build_compiler_campaign wave7
    build_compiler_campaign wave8
    build_compiler_campaign wave9
    build_compiler_campaign wave10
    build_compiler_campaign wave11
    build_compiler_campaign wave12
    build_compiler_campaign wave13
    build_compiler_campaign wave14
    build/blade_rel build src/lex.blade src/parse.blade src/mutate.blade src/std/encoding/io.blade src/std/system/fd_io.blade \
        test/blade/support.blade test/runner/process.blade test/mutation/models.blade test/mutation/campaign.blade -o "$tmp/campaign"
fi
. ./test/blade/check_common.sh
build_entry build "$tmp/entry"
node=$(command -v node || :)
jobs=
for group in $groups; do
    "$tmp/entry" group "$tmp" "$group" "${1:-}" "$node" >"$tmp/$group.out" 2>"$tmp/$group.err" &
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
