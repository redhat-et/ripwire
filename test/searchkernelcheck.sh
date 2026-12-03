#!/usr/bin/env bash
# searchkernelcheck.sh — differential gate for the house ordered search (src/infra/sortutil.h: lowerBound, upperBound,
# equalRange, binarySearch) against std::.
#
# Compiles test/searchkernel_harness.cpp under the FULL G1 sanitizer set and runs it. The harness checks every operation,
# in BOTH kernels forced (branchless, bisect) plus the by-key-type choice src/ calls, against std:: on every table
# size 0..96 and random sizes to ~10^5, duplicate-heavy, across twelve call shapes: u32/u64/signed integer keys, a C array
# through pointers, string_view and std::string tables under the default comparator and svLess, a char-literal key, a
# member projection, std::pair, a heterogeneous one-sided comparator, and a descending comparator. Its static_asserts keep
# the family constexpr (the tables that prove their sortedness at compile time also search at compile time).
#
# NON-VACUITY: all twelve arms must print PASS with cases > 0 (the harness exits 1 on a zero-case arm), and the summary
# line must report total_cases > 0.
#
# On arm64 macOS with Rosetta, a SECOND pass cross-compiles -arch x86_64 and runs it under Rosetta, so the x86-64 cmov
# codegen of the kernel is exercised too; a Mac without Rosetta skips that pass LOUDLY.
#
# Independent of the ripwire binary. Usage:  bash test/searchkernelcheck.sh   (CXX=clang++ to pick a compiler)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/scripts/asanprobe.sh"
CXX="$( ripwire_asan_pick_cxx "${CXX:-}" )"
. "$ROOT/scripts/cxxstd.sh"
CXXSTD="$( ripwire_cxx_std_flag "$CXX" )"
HARNESS="$ROOT/test/searchkernel_harness.cpp"
WORK="$( mktemp -d )"; trap 'gate_bounded_reap; rm -rf "$WORK"' EXIT; gate_bounded_arm
ARCH="$( uname -m )"

echo "searchkernelcheck: CXX=$CXX arch=$ARCH"

if ! ripwire_asan_probe "$CXX" "$WORK"; then
    echo "searchkernelcheck: SKIP — $RIPWIRE_ASAN_PROBE_WHY. Use a toolchain whose ASan runtime starts: set CXX to Homebrew llvm@22's clang++, or update the Command Line Tools/Xcode (CONTRIBUTING.md, Sanitizer build)."
    exit 0
fi

SAN="-fsanitize=address,undefined,integer,float-divide-by-zero,float-cast-overflow"
printf 'int main(){return 0;}\n' > "$WORK/probe.cpp"
if ! "$CXX" $SAN -fsyntax-only "$WORK/probe.cpp" 2>/dev/null; then
    SAN="-fsanitize=address,undefined"
fi

run_pass()
{
    local LABEL="$1"; shift
    local BIN="$WORK/harness_$LABEL"
    if ! "$CXX" "$CXXSTD" -O2 -g -Wall -Wextra "$@" $SAN -fno-sanitize-recover=all \
            -I"$ROOT/src/infra" -I"$ROOT/src" -I"$ROOT/third_party" \
            "$HARNESS" "$ROOT/src/infra/diagnostics.cpp" -o "$BIN" 2> "$WORK/cc_$LABEL.log"; then
        echo "  FAIL  [$LABEL] harness failed to compile"; sed 's/^/    /' "$WORK/cc_$LABEL.log" | head -40; exit 2
    fi
    if ! gate_bounded 600 "$BIN" > "$WORK/out_$LABEL.log" 2>&1; then
        echo "  FAIL  [$LABEL] house search disagrees with std:: (or a sanitizer fired):"
        grep -E 'FAIL|runtime error|ERROR' "$WORK/out_$LABEL.log" | sed 's/^/    /' | head -20
        exit 2
    fi
    local ARMS
    ARMS="$( grep -c '^PASS ' "$WORK/out_$LABEL.log" )"
    if [ "$ARMS" -ne 12 ] || ! grep -qE 'total_cases=[1-9][0-9]* failures=0' "$WORK/out_$LABEL.log"; then
        echo "  FAIL  [$LABEL] non-vacuity: expected 12 PASS arms and total_cases > 0, got $ARMS arms"
        sed 's/^/    /' "$WORK/out_$LABEL.log" | head -20
        exit 2
    fi
    echo "  PASS  [$LABEL] $ARMS arms, $( grep -oE 'total_cases=[0-9]+' "$WORK/out_$LABEL.log" ) (branchless + bisect + by-key each)"
}

run_pass baseline

if [ "$( uname -s )" = "Darwin" ] && [ "$ARCH" = "arm64" ]; then
    printf 'int main(){return 0;}\n' > "$WORK/rosetta_probe.cpp"
    if "$CXX" "$CXXSTD" -arch x86_64 $SAN -fno-sanitize-recover=all "$WORK/rosetta_probe.cpp" -o "$WORK/rosetta_probe" 2>/dev/null \
            && gate_bounded 10 "$WORK/rosetta_probe" 2>/dev/null; then
        run_pass rosetta-x86_64 -arch x86_64
    else
        echo "  SKIP  [rosetta-x86_64] Rosetta or the x86_64 sanitizer runtime is unavailable — x86-64 codegen NOT exercised on this machine"
    fi
fi

echo "searchkernelcheck: PASS"
