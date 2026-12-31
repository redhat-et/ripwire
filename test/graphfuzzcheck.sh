#!/usr/bin/env bash
# graphfuzzcheck.sh — buildGraph's graph invariants over a fixed input table (#1136, oracle 1 of #149).
#
# test/fuzz/fuzz_graph.cpp decodes each file of test/fuzz/graphcorpus/ into a hand-built IngestResult, calls
# rw::buildGraph and checks five invariants by direct calls: verifyCsr(inEdges), every out-edge target below N, no
# self-loop, in-edges equal to out-edges as a (from, to, weight) multiset, and wOutDeg equal to the sum of the
# source's out-edge weights. The inputs are committed bytes: nothing is random at gate time.
#
# ARMS
#   (A) the CMake target ripwire_test_graphfuzz builds under -DRIPWIRE_TESTS=ON and replays the corpus clean, having
#       run a non-zero number of inputs and checked a non-zero number of edges;
#   (B) can-go-red premise: an empty corpus (zero inputs) and a corpus of one empty file (zero edges) both FAIL.
#
# For a longer look, the same file is a libFuzzer target: -DRIPWIRE_FUZZ=ON (Clang), --target ripwire_fuzz_graph.
# Usage:  bash test/graphfuzzcheck.sh      (builds its own tree; binds no ripwire binary)
# Exits non-zero on any FAIL; prints ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

CORPUS="$ROOT/test/fuzz/graphcorpus"
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
CM_ARGS=()
if [ "${OS:-}" = Windows_NT ]; then
    # as in strkerncheck: the default Visual Studio Debug generator's /RTC1 conflicts with the project's /O2 profile
    CM_ARGS=( -G Ninja -DCMAKE_BUILD_TYPE= -DCMAKE_C_COMPILER=clang-cl.exe -DCMAKE_CXX_COMPILER=clang-cl.exe )
fi

if ! cmake -S "$ROOT" -B "$WORK/cmb" ${CM_ARGS[@]+"${CM_ARGS[@]}"} -DRIPWIRE_TESTS=ON -DFETCHCONTENT_FULLY_DISCONNECTED=ON > "$WORK/cfg.log" 2>&1; then
    no "(A) cmake configure (-DRIPWIRE_TESTS=ON) failed"; tail -20 "$WORK/cfg.log" | sed 's/^/    /'
elif ! cmake --build "$WORK/cmb" --target ripwire_test_graphfuzz -j 2 > "$WORK/build.log" 2>&1; then
    no "(A) ripwire_test_graphfuzz failed to build"; tail -30 "$WORK/build.log" | sed 's/^/    /'
else
    BIN="$WORK/cmb/ripwire_test_graphfuzz"

    # ── (A) the committed corpus ─────────────────────────────────────────────────────────────────────────────
    "$BIN" "$CORPUS" > "$WORK/replay.out" 2> "$WORK/replay.err"
    rc=$?
    summary="$( grep '^graphfuzz: inputs=' "$WORK/replay.out" )"
    inputs="$( printf '%s\n' "$summary" | sed -n 's/.* inputs=\([0-9][0-9]*\) .*/\1/p' )"
    edges="$(  printf '%s\n' "$summary" | sed -n 's/.* edges=\([0-9][0-9]*\) .*/\1/p' )"
    if [ "$rc" -ne 0 ]; then
        no "(A) replay FAILED (rc=$rc) ${summary#graphfuzz: }"; grep '^graphfuzz:' "$WORK/replay.err" | head -20 | sed 's/^/    /'
    elif [ "${inputs:-0}" -eq 0 ] || [ "${edges:-0}" -eq 0 ]; then
        no "(A) nothing was tested: inputs=${inputs:-none} edges=${edges:-none}"
    else
        ok "(A) five invariants hold: $inputs input(s), $edges edge(s) checked"
    fi

    # ── (B) the premise can fail ─────────────────────────────────────────────────────────────────────────────
    mkdir "$WORK/noinputs" "$WORK/noedges"; : > "$WORK/noedges/empty"
    for premise in noinputs noedges; do
        "$BIN" "$WORK/$premise" > "$WORK/$premise.out" 2>&1
        rc=$?
        if [ "$rc" -eq 1 ] && grep -q '^graphfuzz: inputs=[0-9]* edges=0 failed=0$' "$WORK/$premise.out"; then
            ok "(B) $premise is refused: $( grep '^graphfuzz: inputs=' "$WORK/$premise.out" | sed 's/^graphfuzz: //' )"
        else
            no "(B) $premise was not refused (rc=$rc)"
        fi
    done
fi

if [ "$fail" = 0 ]; then
    echo "ALL PASS"
else
    echo "SOME CHECKS FAILED"
fi
exit "$fail"
