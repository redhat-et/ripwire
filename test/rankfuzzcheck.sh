#!/usr/bin/env bash
# rankfuzzcheck.sh — correctness gate for PageRank probability mass at shipped defaults (issue #1137).
#
# ARMS
#   (A) CMake target ripwire_test_rank_fuzz builds under -DRIPWIRE_TESTS=ON (fully disconnected) and
#       replays the committed fixed corpus test/fuzz/corpus/rank/ plus boundary graphs against derived
#       IEEE-754 mass bounds for both pageRankDouble (double) and rankGraphTeleport (float-narrowed).
#       Fails on zero replayed corpus files or zero checked graphs.
#   (B) Non-convergence arm: runs with RIPWIRE_TEST_PR_MAXITERS=1 and --expect-non-converged, asserting
#       both APIs report hasConverged=false, iterationCount=1 while keeping finiteness, non-negativity,
#       and derived mass bounds.
#   (C) Premise arm: replays against an empty corpus directory and asserts non-zero exit.
#   (D) Sanitizer arm: compiles and runs the replay binary under ASan + UBSan (+ integer on Clang),
#       guarded by ripwire_asan_probe and gate_bounded.
#
# Usage:  bash test/rankfuzzcheck.sh      (CXX=<compiler> to choose one; binds no ripwire binary)
# Exits non-zero on any FAIL; prints ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
. "$ROOT/scripts/cxxstd.sh"
. "$ROOT/scripts/asanprobe.sh"

CXX="${CXX:-c++}"
CXXSTD="$( ripwire_cxx_std_flag "$CXX" )"
CORPUS="$ROOT/test/fuzz/corpus/rank"
SRC="$ROOT/test/fuzz/fuzz_rank.cpp"
PR_SRC="$ROOT/src/pagerank.cpp"
DIAG_SRC="$ROOT/src/infra/diagnostics.cpp"
WORK="$( mktemp -d )"; trap 'gate_bounded_reap; rm -rf "$WORK"' EXIT; gate_bounded_arm

fail=0
ASAN_SKIPPED=""
MIN_CORPUS_FILES=16
MIN_GRAPHS=32
CM_ARGS=()
if [ "${OS:-}" = Windows_NT ]; then
    CM_ARGS=( -G Ninja -DCMAKE_BUILD_TYPE= -DCMAKE_C_COMPILER=clang-cl.exe -DCMAKE_CXX_COMPILER=clang-cl.exe )
fi

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

read_stat()   # $1 = file, $2 = key
{
    sed -n "s/.*${2}=\([^ ]*\).*/\1/p" "$1" | tail -1
}

echo "rankfuzzcheck: CXX=$CXX  target=ripwire_test_rank_fuzz"

# ── (A) CMake target + fixed corpus replay ───────────────────────────────────────────────────────────────────
BIN="$WORK/cmb/ripwire_test_rank_fuzz"
if ! cmake -S "$ROOT" -B "$WORK/cmb" ${CM_ARGS[@]+"${CM_ARGS[@]}"} -DRIPWIRE_TESTS=ON -DFETCHCONTENT_FULLY_DISCONNECTED=ON > "$WORK/cfg.log" 2>&1; then
    no "(A) cmake configure (-DRIPWIRE_TESTS=ON) failed"; tail -20 "$WORK/cfg.log" | sed 's/^/    /'
elif ! cmake --build "$WORK/cmb" --target ripwire_test_rank_fuzz -j 2 > "$WORK/build.log" 2>&1; then
    no "(A) ripwire_test_rank_fuzz failed to build"; tail -30 "$WORK/build.log" | sed 's/^/    /'
else
    "$BIN" "$CORPUS" > "$WORK/plain.out" 2>&1
    rc=$?
    replayed="$( read_stat "$WORK/plain.out" replayed )"
    graphs="$( read_stat "$WORK/plain.out" graphs )"
    : "${replayed:=0}" "${graphs:=0}"
    if [ "$rc" -ne 0 ]; then
        no "(A) replay failed (rc=$rc): $( tail -5 "$WORK/plain.out" )"
    elif [ "$replayed" -lt "$MIN_CORPUS_FILES" ] || [ "$graphs" -lt "$MIN_GRAPHS" ]; then
        no "(A) premise below floor (replayed=$replayed < $MIN_CORPUS_FILES or graphs=$graphs < $MIN_GRAPHS)"
    else
        ok "(A) $( tail -1 "$WORK/plain.out" )"
    fi
fi

# ── (B) non-convergence arm (RIPWIRE_TEST_PR_MAXITERS=1) ─────────────────────────────────────────────────────
if [ -x "$BIN" ]; then
    RIPWIRE_TEST_PR_MAXITERS=1 "$BIN" --expect-non-converged > "$WORK/nonconv.out" 2>&1
    rc=$?
    nc="$( read_stat "$WORK/nonconv.out" non_converged )"
    : "${nc:=0}"
    if [ "$rc" -eq 0 ] && [ "$nc" -ge 1 ]; then
        ok "(B) $( tail -1 "$WORK/nonconv.out" )"
    else
        no "(B) non-convergence arm failed (rc=$rc, non_converged=$nc): $( tail -5 "$WORK/nonconv.out" )"
    fi
else
    no "(B) skipped because (A) did not produce $BIN"
fi

# ── (C) zero-input premise arm ───────────────────────────────────────────────────────────────────────────────
mkdir -p "$WORK/empty_corpus"
if [ -x "$BIN" ]; then
    if "$BIN" "$WORK/empty_corpus" > "$WORK/empty.out" 2>&1; then
        no "(C) empty corpus directory passed instead of failing"
    else
        ok "(C) empty corpus directory is refused: $( tail -1 "$WORK/empty.out" )"
    fi
else
    no "(C) skipped because (A) did not produce $BIN"
fi

# ── (D) sanitizer arm ────────────────────────────────────────────────────────────────────────────────────────
SAN="-fsanitize=address,undefined,float-divide-by-zero,float-cast-overflow -fno-sanitize-recover=all -fno-omit-frame-pointer"
if "$CXX" -fsanitize=integer -x c++ -o /dev/null - <<<'int main(){}' >/dev/null 2>&1; then
    SAN="-fsanitize=address,undefined,integer,float-divide-by-zero,float-cast-overflow -fno-sanitize-recover=all -fno-omit-frame-pointer"
fi
if ! ripwire_asan_probe "$CXX" "$WORK"; then
    echo "  SKIP  (D) sanitizer run: $RIPWIRE_ASAN_PROBE_WHY"
    ASAN_SKIPPED=1
elif "$CXX" "$CXXSTD" -O1 -g -fno-fast-math $SAN -DPROFILE_ENABLED=0 -I"$ROOT/src/infra" -I"$ROOT/third_party" -I"$ROOT/src" \
        "$SRC" "$PR_SRC" "$DIAG_SRC" -o "$WORK/san" > "$WORK/san.log" 2>&1; then
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
        gate_bounded 300 "$WORK/san" "$CORPUS" > "$WORK/san.out" 2>&1
    rc=$?
    if [ "$rc" -eq 0 ] && ! grep -qE 'runtime error|AddressSanitizer' "$WORK/san.out"; then
        ok "(D) sanitizer replay passed under $SAN"
    else
        no "(D) sanitizer replay failed (rc=$rc)"; head -20 "$WORK/san.out" | sed 's/^/    /'
    fi
else
    no "(D) sanitizer build failed"; head -20 "$WORK/san.log" | sed 's/^/    /'
fi

if [ "$fail" = 0 ] && [ -n "$ASAN_SKIPPED" ]; then
    echo "PASS (arms A, B, C; arm D was skipped above)"
elif [ "$fail" = 0 ]; then
    echo "ALL PASS"
else
    echo "SOME CHECKS FAILED"
fi
exit "$fail"
