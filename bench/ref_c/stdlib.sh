#!/bin/sh
set -eu
case $0 in */*) here=${0%/*} ;; *) here=. ;; esac
. "$here/../metrics.sh"
. "$here/../../test/blade/check_common.sh"
check_root ../..
usage() {
    echo 'Usage: bench/ref_c/stdlib.sh [--check | --pairs N] [BUILD]'
    echo 'Compare checked Blade stdlib workloads with gcc -O3.'
    echo '--check runs Dev and Release checksum passes without timing reports or taskset.'
    echo 'For --check only, CC selects the C compiler and SANITIZE=1 enables ASan/UBSan.'
    echo 'Otherwise use CPU 5 (override with CPU), one warmup and N alternating'
    echo 'pairs (1..101, default 21). Speedup = median(GCC ns / Blade ns).'
}

tool=stdlib cpu=${CPU:-5} pairs=21
case ${1:-} in
    --check) pairs=0; shift ;;
    --pairs)
        case ${2:-} in
            [1-9]|[1-9][0-9]|100|101) pairs=$2; shift 2 ;;
            *) die 'expected 1..101 pairs' ;;
        esac ;;
    -h|--help) usage; exit 0 ;;
esac
[ "$#" -le 1 ] || die 'try --help'
bin=${1:-build}
case $bin in -*) die 'try --help' ;; esac
if [ ! -x "$bin/blade_rel" ] || [ ! -x "$bin/blade1" ]; then ./bootstrap.sh "$bin"; fi
[ -d build ] || mkdir -p build
check_workspace 'build/stdlib.XXXXXXXX'
src=bench/ref_c/stdlib
# Keep the driver and kernels separate. Drop the unused 64 MiB canonical
# benchmark input from the translation unit that shares its SHA-256 code.
compiler=gcc
set --
if [ "$pairs" -eq 0 ]; then
    compiler=${CC:-gcc}
    case ${SANITIZE:-0} in
        0) ;;
        1)
            set -- -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
            # Some Linux distributions package Clang without compiler-rt.
            if "$compiler" --version | grep -qi clang &&
               ! printf '%s\n' 'int main(void) { return 0; }' |
                   "$compiler" "$@" -x c - -o "$d/probe" 2>/dev/null; then
                set -- "$@" -fno-sanitize-link-runtime -lasan -lubsan
            fi ;;
        *) die 'expected SANITIZE=0 or 1' ;;
    esac
fi
if ! "$compiler" "$@" -std=c11 -pedantic -Wall -Wextra -Werror -O3 -ffunction-sections -fdata-sections \
    -Wl,--gc-sections "$src/main.c" "$src/codecs.c" "$src/crypto.c" "$src/parsers.c" \
    "$src/bench_wire.c" "$src/frames.c" "$src/routing.c" "$src/text.c" \
    "$src/bench_collections.c" "$src/collections.c" "$src/bench_public.c" \
    "$src/bench_protocols.c" "$src/bench_streams.c" "$src/streams.c" \
    "$src/bench_state.c" "$src/state.c" \
    "$src/bench_access.c" "$src/access.c" "$src/bench_boundaries.c" "$src/boundaries.c" \
    "$src/bench_blocks.c" "$src/bench_messages.c" \
    "$src/bench_profiles.c" \
    "$src/bench_exchange.c" "$src/exchange.c" \
    "$src/bench_pressure.c" \
    "$src/bench_elections.c" \
    "$src/bench_numbers.c" "$src/numbers.c" \
    "$src/bench_draws.c" "$src/draws.c" \
    "$src/bench_sequences.c" "$src/sequences.c" \
    "$src/bench_octets.c" "$src/octets.c" \
    "$src/bench_buffers.c" "$src/buffers.c" \
    "$src/bench_fields.c" "$src/fields.c" \
    "$src/bench_paths.c" "$src/paths.c" \
    "$src/bench_indices.c" "$src/indices.c" \
    "$src/bench_dispatch.c" "$src/dispatch.c" \
    "$src/bench_subnets.c" "$src/subnets.c" \
    "$src/bench_queues.c" "$src/queues.c" \
    "$src/bench_records.c" "$src/records.c" \
    "$src/bench_lzblocks.c" \
    "$src/bench_respout.c" "$src/respout.c" \
    "$src/bench_h2out.c" "$src/h2out.c" \
    "$src/bench_socketout.c" "$src/socketout.c" \
    "$src/bench_journals.c" "$src/journals.c" \
    "$src/bench_branches.c" "$src/branches.c" \
    "$src/bench_alarms.c" "$src/alarms.c" \
    "$src/bench_names.c" "$src/names.c" \
    "$src/bench_addresses.c" "$src/addresses.c" \
    "$src/bench_prefixes.c" "$src/prefixes.c" \
    "$src/bench_markup.c" "$src/markup.c" \
    "$src/bench_pages.c" \
    "$src/bench_atoms.c" "$src/atoms.c" \
    "$src/bench_settings.c" "$src/settings.c" \
    "$src/bench_derivations.c" \
    "$src/bench_emission.c" "$src/emission.c" \
    "$src/bench_ports.c" "$src/ports.c" \
    "$src/bench_hostdata.c" "$src/hostdata.c" \
    "$src/bench_cborout.c" "$src/cborout.c" \
    "$src/bench_snapshots.c" "$src/snapshots.c" \
    "$src/bench_probes.c" "$src/probes.c" \
    "$src/bench_spans.c" "$src/spans.c" \
    "$src/bench_readings.c" "$src/readings.c" \
    "$src/bench_partitions.c" "$src/partitions.c" \
    "$src/bench_pumps.c" "$src/pumps.c" \
    "$src/bench_replies.c" "$src/replies.c" \
    "$src/bench_prefaces.c" "$src/prefaces.c" \
    "$src/bench_csvrows.c" "$src/csvrows.c" \
    "$src/bench_respin.c" "$src/respin.c" \
    "$src/bench_vacancies.c" "$src/vacancies.c" \
    "$src/bench_rangefills.c" "$src/rangefills.c" \
    "$src/bench_renewals.c" "$src/renewals.c" \
    "$src/bench_pointers.c" "$src/pointers.c" \
    "$src/bench_backrefs.c" "$src/backrefs.c" \
    "$src/bench_continuations.c" "$src/continuations.c" \
    "$src/bench_scalarwalk.c" "$src/scalarwalk.c" \
    "$src/bench_recode.c" "$src/recode.c" \
    "$src/bench_ranks.c" "$src/ranks.c" \
    "$src/bench_refills.c" "$src/refills.c" \
    "$src/bench_duplex.c" "$src/duplex.c" \
    "$src/bench_requests.c" "$src/requests.c" \
    "$src/bench_mapkeys.c" "$src/mapkeys.c" \
    "$src/bench_resends.c" "$src/resends.c" \
    "$src/bench_drains.c" "$src/drains.c" \
    "$src/bench_splitcrc.c" "$src/splitcrc.c" \
    "$src/bench_segments.c" "$src/segments.c" \
    "$src/bench_intersect.c" "$src/intersect.c" \
    "$src/bench_overlays.c" "$src/overlays.c" \
    "$src/bench_ballots.c" "$src/ballots.c" \
    "$src/bench_closings.c" "$src/closings.c" \
    "$src/bench_jsoncuts.c" "$src/jsoncuts.c" \
    "$src/bench_credits.c" "$src/credits.c" \
    "$src/bench_wraptrace.c" "$src/wraptrace.c" \
    "$src/bench_turns.c" "$src/turns.c" \
    "$src/bench_streamio.c" "$src/streamio.c" \
    "$src/bench_labelcase.c" "$src/labelcase.c" \
    "$src/bench_linkports.c" "$src/linkports.c" \
    "$src/bench_debits.c" "$src/debits.c" \
    "$src/bench_muxfaults.c" "$src/muxfaults.c" \
    "$src/bench_encpads.c" "$src/encpads.c" \
    "$src/bench_widekeys.c" "$src/widekeys.c" \
    "$src/bench_treeupdates.c" "$src/treeupdates.c" \
    "$src/bench_deadlines.c" "$src/deadlines.c" \
    "$src/bench_v6format.c" "$src/v6format.c" \
    "$src/bench_querybytes.c" "$src/querybytes.c" \
    "$src/bench_adlercuts.c" "$src/adlercuts.c" \
    "$src/bench_keyblocks.c" "$src/keyblocks.c" \
    "$src/bench_logtails.c" "$src/logtails.c" \
    "$src/bench_srvwindows.c" "$src/srvwindows.c" \
    "$src/bench_pageorder.c" "$src/pageorder.c" \
    "$src/bench_nestcuts.c" "$src/nestcuts.c" \
    "$src/bench_dnsheads.c" "$src/dnsheads.c" \
    "$src/bench_dotquads.c" "$src/dotquads.c" \
    "$src/bench_slidemoves.c" "$src/slidemoves.c" \
    "$src/bench_fileviews.c" "$src/fileviews.c" \
    "$src/bench_zipweights.c" "$src/zipweights.c" \
    "$src/bench_objectkeys.c" "$src/objectkeys.c" \
    "$src/bench_argviews.c" "$src/argviews.c" \
    "$src/bench_clocksteps.c" "$src/clocksteps.c" \
    "$src/bench_fusedmaps.c" "$src/fusedmaps.c" \
    "$src/bench_hexfields.c" "$src/hexfields.c" \
    "$src/bench_utfstrides.c" "$src/utfstrides.c" \
    "$src/bench_configout.c" "$src/configout.c" \
    "$src/bench_byteorder.c" "$src/byteorder.c" \
    "$src/bench_signedcuts.c" "$src/signedcuts.c" \
    "$src/bench_ringrelay.c" "$src/ringrelay.c" \
    "$src/bench_sxoffsets.c" "$src/sxoffsets.c" \
    "$src/bench_intties.c" "$src/intties.c" \
    "$src/bench_drawlimits.c" "$src/drawlimits.c" \
    "$src/bench_leasehits.c" "$src/leasehits.c" \
    "$src/bench_activetags.c" "$src/activetags.c" \
    "$src/bench_timejoins.c" "$src/timejoins.c" \
    "$src/bench_ticketmoves.c" "$src/ticketmoves.c" \
    "$src/bench_runpairs.c" "$src/runpairs.c" \
    "$src/bench_lineitems.c" "$src/lineitems.c" \
    "$src/bench_sweepends.c" "$src/sweepends.c" \
    "$src/bench_livekeys.c" "$src/livekeys.c" \
    "$src/bench_bytestuff.c" "$src/bytestuff.c" \
    "$src/bench_pathstack.c" "$src/pathstack.c" \
    "$src/bench_wraplines.c" "$src/wraplines.c" \
    "$src/bench_schedslots.c" "$src/schedslots.c" \
    "$src/bench_beacons.c" "$src/beacons.c" \
    "$src/bench_medians.c" "$src/medians.c" \
    "$src/bench_frontkeys.c" "$src/frontkeys.c" \
    "$src/bench_deltapack.c" "$src/deltapack.c" \
    "$src/bench_reachsets.c" "$src/reachsets.c" \
    "$src/bench_jobpaths.c" "$src/jobpaths.c" \
    "$src/bench_rimwalk.c" "$src/rimwalk.c" \
    "$src/bench_bagvalues.c" "$src/bagvalues.c" \
    "$src/bench_rectcover.c" "$src/rectcover.c" \
    "$src/bench_skyline.c" "$src/skyline.c" \
    "$src/bench_minkeys.c" "$src/minkeys.c" \
    "$src/bench_borders.c" "$src/borders.c" \
    "$src/bench_rises.c" "$src/rises.c" \
    "$src/bench_catchment.c" "$src/catchment.c" \
    "$src/bench_triads.c" "$src/triads.c" \
    "$src/bench_islands.c" "$src/islands.c" \
    "$src/bench_mirrors.c" "$src/mirrors.c" \
    "$src/bench_alltokens.c" "$src/alltokens.c" \
    "$src/bench_heatwait.c" "$src/heatwait.c" \
    "$src/bench_bracketmap.c" "$src/bracketmap.c" \
    "$src/bench_squaremap.c" "$src/squaremap.c" \
    "$src/bench_paircost.c" "$src/paircost.c" \
    "$src/bench_sharedruns.c" "$src/sharedruns.c" \
    "$src/bench_hopcount.c" "$src/hopcount.c" \
    "$src/bench_dialgaps.c" "$src/dialgaps.c" \
    "$src/bench_sumspans.c" "$src/sumspans.c" \
    "$src/bench_gridways.c" "$src/gridways.c" \
    "$src/bench_ringlife.c" "$src/ringlife.c" \
    "$src/bench_movefront.c" "$src/movefront.c" \
    "$src/bench_zigrows.c" "$src/zigrows.c" \
    "$src/bench_teamgap.c" "$src/teamgap.c" \
    "$src/bench_linecover.c" "$src/linecover.c" \
    "$src/bench_pricebars.c" "$src/pricebars.c" \
    "$src/bench_boxblurs.c" "$src/boxblurs.c" \
    "$src/bench_quadloops.c" "$src/quadloops.c" \
    "$src/bench_commonseq.c" "$src/commonseq.c" \
    "$src/bench_swappairs.c" "$src/swappairs.c" \
    "$src/bench_spinloads.c" "$src/spinloads.c" \
    "$src/bench_editrows.c" "$src/editrows.c" \
    "$src/bench_shoremap.c" "$src/shoremap.c" \
    "$src/bench_palparts.c" "$src/palparts.c" \
    "$src/bench_ropejoins.c" "$src/ropejoins.c" \
    "$src/bench_nextkeys.c" "$src/nextkeys.c" \
    "$src/bench_majorities.c" "$src/majorities.c" \
    "$src/bench_fuelstarts.c" "$src/fuelstarts.c" \
    "$src/bench_lightmap.c" "$src/lightmap.c" \
    "$src/bench_codeways.c" "$src/codeways.c" \
    "$src/bench_wirecost.c" "$src/wirecost.c" \
    "$src/bench_coinmiss.c" "$src/coinmiss.c" \
    "$src/bench_elbows.c" "$src/elbows.c" \
    "$src/bench_toleruns.c" "$src/toleruns.c" \
    "$src/bench_seamcost.c" "$src/seamcost.c" \
    "$src/bench_ringpicks.c" "$src/ringpicks.c" \
    "$src/bench_orbitlens.c" "$src/orbitlens.c" \
    "$src/bench_boatloads.c" "$src/boatloads.c" \
    "$src/bench_bookslots.c" "$src/bookslots.c" \
    "$src/bench_tileways.c" "$src/tileways.c" \
    "$src/bench_wildhits.c" "$src/wildhits.c" \
    "$src/bench_stockfees.c" "$src/stockfees.c" \
    "$src/bench_onebreak.c" "$src/onebreak.c" \
    "$src/bench_turnruns.c" "$src/turnruns.c" \
    "$src/bench_triswap.c" "$src/triswap.c" \
    "$src/bench_burstlast.c" "$src/burstlast.c" \
    "$src/bench_cutnodes.c" "$src/cutnodes.c" \
    "$src/bench_freshspan.c" "$src/freshspan.c" \
    "$src/bench_shortjobs.c" "$src/shortjobs.c" \
    "$src/bench_townhall.c" "$src/townhall.c" \
    "$src/bench_rectpins.c" "$src/rectpins.c" \
    "$src/bench_queenview.c" "$src/queenview.c" \
    "$src/bench_rowcover.c" "$src/rowcover.c" \
    "$src/bench_hillpaths.c" "$src/hillpaths.c" \
    "$src/bench_drybasins.c" "$src/drybasins.c" \
    "$src/bench_treedists.c" "$src/treedists.c" \
    "$src/bench_treeguests.c" "$src/treeguests.c" \
    "$src/bench_leafcode.c" "$src/leafcode.c" \
    "$src/bench_subshades.c" "$src/subshades.c" \
    "$src/bench_gatewalk.c" "$src/gatewalk.c" \
    "$src/bench_treecover.c" "$src/treecover.c" \
    "$src/bench_shorttags.c" "$src/shorttags.c" \
    "$src/bench_spellways.c" "$src/spellways.c" \
    "$src/bench_gramcost.c" "$src/gramcost.c" \
    "$src/bench_tandems.c" "$src/tandems.c" \
    "$src/bench_blockerase.c" "$src/blockerase.c" \
    "$src/bench_wordranks.c" "$src/wordranks.c" \
    "$src/bench_boxloads.c" "$src/boxloads.c" \
    "$src/bench_jumpcost.c" "$src/jumpcost.c" \
    "$src/bench_endpicks.c" "$src/endpicks.c" \
    "$src/bench_candyrows.c" "$src/candyrows.c" \
    "$src/bench_changebags.c" "$src/changebags.c" \
    "$src/bench_firstbloom.c" "$src/firstbloom.c" \
    "$src/bench_peelpoints.c" "$src/peelpoints.c" \
    "$src/bench_farwalk.c" "$src/farwalk.c" \
    "$src/bench_midpairs.c" "$src/midpairs.c" \
    "$src/bench_halftri.c" "$src/halftri.c" \
    "$src/bench_trimarea.c" "$src/trimarea.c" \
    "$src/bench_skipstop.c" "$src/skipstop.c" \
    "$src/deal.c" \
    "$src/bench_deckalign.c" "$src/deckalign.c" \
    "$src/bench_deckruns.c" "$src/deckruns.c" \
    "$src/bench_cardblocks.c" "$src/cardblocks.c" \
    "$src/bench_flipdeck.c" "$src/flipdeck.c" \
    "$src/bench_gapjoins.c" "$src/gapjoins.c" \
    "$src/bench_sightlines.c" "$src/sightlines.c" \
    "$src/bench_rollcost.c" "$src/rollcost.c" \
    "$src/bench_rangetree.c" "$src/rangetree.c" \
    "$src/bench_swapsort.c" "$src/swapsort.c" \
    "$src/bench_sortcuts.c" "$src/sortcuts.c" \
    "$src/bench_ranktrios.c" "$src/ranktrios.c" \
    "$src/bench_drawring.c" "$src/drawring.c" \
    "$src/bench_bubblework.c" "$src/bubblework.c" \
    "$src/bench_stackdeal.c" "$src/stackdeal.c" \
    "$src/bench_cardmex.c" "$src/cardmex.c" \
    "$src/bench_rankleaps.c" "$src/rankleaps.c" \
    "$src/bench_tradegain.c" "$src/tradegain.c" \
    "$src/bench_deckends.c" "$src/deckends.c" \
    "$src/bench_deckfloor.c" "$src/deckfloor.c" \
    "$src/bench_trickplay.c" "$src/trickplay.c" \
    "$src/bench_pairarcs.c" "$src/pairarcs.c" \
    "$src/bench_rankriffle.c" "$src/rankriffle.c" \
    "$src/bench_deckbalance.c" "$src/deckbalance.c" \
    "$src/bench_deckorbit.c" "$src/deckorbit.c" \
    "$src/bench_knockout.c" "$src/knockout.c" \
    "$src/bench_deckpark.c" "$src/deckpark.c" \
    "$src/bench_dropwave.c" "$src/dropwave.c" \
    "$src/bench_deckmerge.c" "$src/deckmerge.c" \
    "$src/bench_rankfold.c" "$src/rankfold.c" \
    "$src/bench_rankwait.c" "$src/rankwait.c" \
    "$src/pulses.c" \
    "$src/bench_pulsepairs.c" "$src/pulsepairs.c" \
    "$src/bench_pulsegaps.c" "$src/pulsegaps.c" \
    "$src/bench_pulsegroup.c" "$src/pulsegroup.c" \
    "$src/bench_pulseedits.c" "$src/pulseedits.c" \
    "$src/bench_pulsetaps.c" "$src/pulsetaps.c" \
    "$src/bench_pulseways.c" "$src/pulseways.c" \
    "$src/bench_pulsevote.c" "$src/pulsevote.c" \
    "$src/bench_pulsebalance.c" "$src/pulsebalance.c" \
    "$src/bench_pulsefill.c" "$src/pulsefill.c" \
    "$src/bench_pulsepack.c" "$src/pulsepack.c" \
    "$src/bench_pulsebands.c" "$src/pulsebands.c" \
    "$src/bench_pulseranks.c" "$src/pulseranks.c" \
    "$src/bench_pulsequeue.c" "$src/pulsequeue.c" \
    "$src/bench_pulsemirror.c" "$src/pulsemirror.c" \
    "$src/bench_pulsecover.c" "$src/pulsecover.c" \
    "$src/bench_pulsebrackets.c" "$src/pulsebrackets.c" \
    "$src/bench_pulsepaths.c" "$src/pulsepaths.c" \
    "$src/bench_pulserain.c" "$src/pulserain.c" \
    "$src/bench_pulsewords.c" "$src/pulsewords.c" \
    "$src/bench_pulsetraffic.c" "$src/pulsetraffic.c" \
    "$src/bench_pulseholds.c" "$src/pulseholds.c" \
    "$src/bench_pulseunique.c" "$src/pulseunique.c" \
    "$src/bench_pulseruns.c" "$src/pulseruns.c" \
    "$src/bench_pulseperms.c" "$src/pulseperms.c" \
    "$src/bench_pulsesource.c" "$src/pulsesource.c" \
    "$src/bench_pulseperiods.c" "$src/pulseperiods.c" \
    "$src/bench_pulsereserve.c" "$src/pulsereserve.c" \
    "$src/bench_pulseflips.c" "$src/pulseflips.c" \
    "$src/bench_pulsechains.c" "$src/pulsechains.c" \
    "$src/bench_pulseislands.c" "$src/pulseislands.c" \
    "$src/bench_pulselevels.c" "$src/pulselevels.c" \
    "$src/bench_pulsemedians.c" "$src/pulsemedians.c" \
    "$src/bench_pulsereverse.c" "$src/pulsereverse.c" \
    "$src/bench_pulsevanish.c" "$src/pulsevanish.c" \
    "$src/bench_pulsebursts.c" "$src/pulsebursts.c" \
    "$src/bench_pulsetowers.c" "$src/pulsetowers.c" \
    "$src/bench_pulsespray.c" "$src/pulsespray.c" \
    "$src/bench_pulseparts.c" "$src/pulseparts.c" \
    "$src/bench_pulsedistance.c" "$src/pulsedistance.c" \
    "$src/bench_pulselanes.c" "$src/pulselanes.c" \
    "$src/bench_pulsemissing.c" "$src/pulsemissing.c" \
    "$src/bench_pulseresidue.c" "$src/pulseresidue.c" \
    "$src/bench_pulsecycles.c" "$src/pulsecycles.c" \
    "$src/bench_pulsewalls.c" "$src/pulsewalls.c" \
    "$src/bench_pulsetriples.c" "$src/pulsetriples.c" \
    "$src/bench_pulseweave.c" "$src/pulseweave.c" \
    "$src/bench_pulsehalves.c" "$src/pulsehalves.c" \
    "$src/bench_pulsebreaks.c" "$src/pulsebreaks.c" \
    "$src/bench_pulseindex.c" "$src/pulseindex.c" \
    "$src/tests.c" -lcrypto -o "$d/gcc"; then
    die 'C reference build failed. Check the C compiler and the OpenSSL development headers and libcrypto.'
fi
build_control "$bin/blade_rel" "$d/report" "$src/report.blade"
suites='parsers crypto_encode crypto http_ws net_routing codecs collections_extra suite uri_timer pk_crypto protocols mux'
edges='boundaries blocks messages profiles exchange pressure elections numbers draws sequences octets buffers fields paths indices dispatch subnets queues records lzblocks respout h2out socketout journals branches alarms names addresses prefixes markup pages atoms settings derivations emission ports'
edges="$edges hostdata cborout snapshots probes spans readings"
edges="$edges partitions pumps"
edges="$edges replies prefaces"
edges="$edges csvrows respin"
edges="$edges vacancies rangefills"
edges="$edges renewals pointers"
edges="$edges backrefs continuations"
edges="$edges scalarwalk recode ranks refills duplex requests"
edges="$edges mapkeys resends"
edges="$edges drains splitcrc"
edges="$edges segments intersect"
edges="$edges overlays ballots"
edges="$edges closings jsoncuts"
edges="$edges credits wraptrace"
edges="$edges turns streamio"
edges="$edges labelcase linkports"
edges="$edges debits muxfaults"
edges="$edges encpads widekeys"
edges="$edges treeupdates deadlines"
edges="$edges v6format querybytes"
edges="$edges adlercuts keyblocks"
edges="$edges logtails srvwindows"
edges="$edges pageorder nestcuts"
edges="$edges dnsheads dotquads"
edges="$edges slidemoves fileviews"
edges="$edges zipweights objectkeys"
edges="$edges argviews clocksteps"
edges="$edges fusedmaps hexfields"
edges="$edges utfstrides configout"
edges="$edges byteorder signedcuts"
edges="$edges ringrelay sxoffsets"
edges="$edges intties drawlimits"
edges="$edges leasehits activetags"
edges="$edges timejoins ticketmoves"
edges="$edges runpairs lineitems"
edges="$edges sweepends livekeys"
edges="$edges bytestuff pathstack"
edges="$edges wraplines schedslots"
edges="$edges beacons medians"
edges="$edges frontkeys deltapack"
edges="$edges reachsets jobpaths"
edges="$edges rimwalk bagvalues"
edges="$edges rectcover skyline"
edges="$edges minkeys borders"
edges="$edges rises catchment"
edges="$edges triads islands"
edges="$edges mirrors alltokens"
edges="$edges heatwait bracketmap"
edges="$edges squaremap paircost"
edges="$edges sharedruns hopcount"
edges="$edges dialgaps sumspans"
edges="$edges gridways ringlife"
edges="$edges movefront zigrows"
edges="$edges teamgap linecover"
edges="$edges pricebars boxblurs"
edges="$edges quadloops commonseq"
edges="$edges swappairs spinloads"
edges="$edges editrows shoremap"
edges="$edges palparts ropejoins"
edges="$edges nextkeys majorities"
edges="$edges fuelstarts lightmap"
edges="$edges codeways wirecost"
edges="$edges coinmiss elbows"
edges="$edges toleruns seamcost"
edges="$edges ringpicks orbitlens"
edges="$edges boatloads bookslots"
edges="$edges tileways wildhits"
edges="$edges stockfees onebreak"
edges="$edges turnruns triswap"
edges="$edges burstlast cutnodes"
edges="$edges freshspan shortjobs"
edges="$edges townhall rectpins"
edges="$edges queenview rowcover"
edges="$edges hillpaths drybasins"
edges="$edges treedists treeguests"
edges="$edges leafcode subshades"
edges="$edges gatewalk treecover"
edges="$edges shorttags spellways"
edges="$edges gramcost tandems"
edges="$edges blockerase wordranks"
edges="$edges boxloads jumpcost"
edges="$edges endpicks candyrows"
edges="$edges changebags firstbloom"
edges="$edges peelpoints farwalk"
edges="$edges midpairs halftri"
edges="$edges trimarea skipstop"
decks='deckalign deckruns cardblocks flipdeck gapjoins sightlines'
decks="$decks rollcost rangetree swapsort sortcuts ranktrios drawring"
decks="$decks bubblework stackdeal cardmex rankleaps tradegain deckends"
decks="$decks deckfloor trickplay pairarcs rankriffle deckbalance deckorbit"
decks="$decks knockout deckpark dropwave deckmerge rankfold rankwait"
pulses='pulsepairs pulsegaps pulsegroup pulseedits pulsetaps pulseways pulsevote'
pulses="$pulses pulsebalance pulsefill pulsepack pulsebands pulseranks pulsequeue"
pulses="$pulses pulsemirror pulsecover pulsebrackets pulsepaths pulserain pulsewords"
pulses="$pulses pulsetraffic pulseholds pulseunique pulseruns pulseperms pulsesource"
pulses="$pulses pulseperiods pulsereserve pulseflips pulsechains pulseislands pulselevels"
pulses="$pulses pulsemedians pulsereverse pulsevanish pulsebursts pulsetowers pulsespray"
pulses="$pulses pulseparts pulsedistance pulselanes pulsemissing pulseresidue pulsecycles"
pulses="$pulses pulsewalls pulsetriples pulseweave pulsehalves pulsebreaks pulseindex"

build_suites() {
    target=$1; shift
    for suite in $suites; do
        "$@" --std "bench/std/$suite.blade" -o "$target/$suite"
    done
    "$@" --std examples/rate_limiter/quota.blade "$src/metrics.blade" "$src/access.blade" -o "$target/access"
    for suite in $edges; do
        "$@" --std "$src/metrics.blade" "$src/$suite.blade" -o "$target/$suite"
    done
    for suite in $decks; do
        "$@" --std "$src/metrics.blade" "$src/deal.blade" "$src/$suite.blade" -o "$target/$suite"
    done
    for suite in $pulses; do
        "$@" --std "$src/metrics.blade" "$src/pulses.blade" "$src/$suite.blade" -o "$target/$suite"
    done
    for suite in $suites access $edges $decks $pulses; do
        "$bin/blade1" verify "$target/$suite"
        "$bin/blade_rel" verify "$target/$suite"
    done
}

"$bin/blade1" verify "$d/report"
"$bin/blade_rel" verify "$d/report"
build_suites "$d" "$bin/blade_rel" build
if [ "$pairs" -eq 0 ]; then
    mkdir "$d/dev"
    ln "$d/gcc" "$d/dev/gcc"
    build_suites "$d/dev" "$bin/blade1" --internal-dev
    release=$("$d/report" "$d" 0 "$cpu")
    dev=$("$d/report" "$d/dev" 0 "$cpu")
    [ "$dev" = "$release" ] || die 'Dev and Release checksums differ'
    printf '%s\n' "$release"
else
    [ "$cpu" != auto ] || die 'expected a CPU number'
    pin_cpu
    "$d/report" "$d" "$pairs" "$cpu"
fi
