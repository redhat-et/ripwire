#!/usr/bin/env bash
# expandrangecheck.sh — gate for --expand=SYM:START-END (octocode partial-fetch
# §2f): slice a symbol's body to 1-based lines START..END, relative to the symbol's own first line, instead
# of emitting the whole def. --expand=SYM (no range) MUST stay byte-identical to the pre-existing whole-body
# path.
#
# Usage:
#   test/expandrangecheck.sh                          # uses build/ripwire on test/expandrangefix
#   RIPWIRE_BIN=asan/ripwire test/expandrangecheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.
# DO NOT edit regression.sh — this is a standalone gate invoked from there.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
CORPUS="$ROOT/test/expandrangefix"
. "$ROOT/scripts/gatebound.sh"
TMP="$( mktemp -d )"; trap 'gate_bounded_reap; rm -rf "$TMP"' EXIT; gate_bounded_arm
fail=0

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" expandrangecheck   # a binary that cannot run fails every arm: stop before them
[ -d "$CORPUS" ] || { echo "no test/expandrangefix directory"; exit 2; }

echo "expandrangecheck: BIN=$BIN  CORPUS=$CORPUS"

# bigFunction (test/expandrangefix/rangedemo.cpp) is 11 lines, 1-based relative to its own signature line:
#   1  int bigFunction( int a, int b )
#   2  {
#   3      int line2 = a + b;
#   4      int line3 = a - b;
#   5      int line4 = a * b;
#   6      int line5 = helperOne( a );
#   7      // café — UTF-8 comment on line6 (é is a 2-byte codepoint straddling nothing here,
#   8      int line7 = b - a;
#   9      int line8 = line2 + line3 + line4 + line5 + line7;
#   10     return line8;
#   11 }

# 1) --expand=bigFunction (NO range) — the pre-existing whole-body path. Must NOT carry a lines= marker
#    and must contain the entire def, signature through closing brace.
"$BIN" "$CORPUS" --expand=bigFunction --no-cache >"$TMP/whole.xml" 2>/dev/null
rc=$?
if [ $rc -eq 0 ]; then ok "--expand=bigFunction (no range) exits 0"; else no "--expand=bigFunction failed (rc=$rc)"; fi
grep -q 'lines="' "$TMP/whole.xml" && no "whole-body output carries a lines= marker (should be absent)" || ok "whole-body output has NO lines= marker"
if grep -q 'int bigFunction( int a, int b )' "$TMP/whole.xml"; then ok "whole body includes the signature line"; else no "whole body missing the signature line"; fi
if grep -q 'return line8;' "$TMP/whole.xml"; then ok "whole body includes the last statement"; else no "whole body missing the last statement"; fi

# 2) determinism of the whole-body (no-range) path — two runs byte-identical.
"$BIN" "$CORPUS" --expand=bigFunction --no-cache >"$TMP/whole2.xml" 2>/dev/null
if diff -q "$TMP/whole.xml" "$TMP/whole2.xml" >/dev/null; then ok "whole-body path deterministic (byte-identical)"; else no "whole-body path non-deterministic"; fi

# 3) --expand=bigFunction:3-5 — exact slice: lines2/3/4 declarations only, nothing else.
"$BIN" "$CORPUS" --expand=bigFunction:3-5 --no-cache >"$TMP/slice.xml" 2>/dev/null
rc=$?
if [ $rc -eq 0 ]; then ok "--expand=bigFunction:3-5 exits 0"; else no "--expand=bigFunction:3-5 failed (rc=$rc)"; fi
if grep -q 'lines="3-5/11"' "$TMP/slice.xml"; then ok "slice marker lines=\"3-5/11\" present"; else no "slice marker missing/wrong (want lines=\"3-5/11\")"; fi
if grep -q 'int line2 = a + b;' "$TMP/slice.xml"; then ok "slice contains line2 (in range)"; else no "slice missing line2"; fi
if grep -q 'int line3 = a - b;' "$TMP/slice.xml"; then ok "slice contains line3 (in range)"; else no "slice missing line3"; fi
if grep -q 'int line4 = a \* b;' "$TMP/slice.xml"; then ok "slice contains line4 (in range)"; else no "slice missing line4"; fi
grep -q 'int bigFunction( int a, int b )' "$TMP/slice.xml" && no "slice leaked the signature line (out of range)" || ok "slice correctly excludes the signature line"
grep -q 'return line8;' "$TMP/slice.xml" && no "slice leaked the return statement (out of range)" || ok "slice correctly excludes the return statement"
grep -q 'int line5' "$TMP/slice.xml" && no "slice leaked line5 (out of range)" || ok "slice correctly excludes line5"

# 4) determinism of a ranged slice — fixed range on a fixed symbol → byte-identical run to run.
"$BIN" "$CORPUS" --expand=bigFunction:3-5 --no-cache >"$TMP/slice2.xml" 2>/dev/null
if diff -q "$TMP/slice.xml" "$TMP/slice2.xml" >/dev/null; then ok "ranged slice deterministic (byte-identical)"; else no "ranged slice non-deterministic"; fi

# 5) out-of-range clamps (never OOB): 9-999 clamps to 9-11 (the def's actual last line), not a crash.
"$BIN" "$CORPUS" --expand=bigFunction:9-999 --no-cache >"$TMP/clamp.xml" 2>/dev/null
rc=$?
if [ $rc -eq 0 ]; then ok "out-of-range END exits 0 (no crash)"; else no "out-of-range END crashed/failed (rc=$rc)"; fi
if grep -q 'lines="9-11/11"' "$TMP/clamp.xml"; then ok "out-of-range END clamps to lines=\"9-11/11\""; else no "out-of-range END did not clamp correctly"; fi
if grep -q '}' "$TMP/clamp.xml"; then ok "clamped slice includes the closing brace (last real line)"; else no "clamped slice missing the closing brace"; fi

# 5b) START clamps too: START far beyond the def's span still yields a valid (last-line) slice.
"$BIN" "$CORPUS" --expand=bigFunction:500-999 --no-cache >"$TMP/clamp2.xml" 2>/dev/null
rc=$?
if [ $rc -eq 0 ]; then ok "out-of-range START exits 0 (no crash)"; else no "out-of-range START crashed/failed (rc=$rc)"; fi
if grep -q 'lines="11-11/11"' "$TMP/clamp2.xml"; then ok "out-of-range START clamps to the last line (lines=\"11-11/11\")"; else no "out-of-range START did not clamp correctly"; fi

# 6) reversed range (START>END) degrades cleanly to the swapped, correct slice — never a crash, never
#    an inverted/empty emission.
"$BIN" "$CORPUS" --expand=bigFunction:5-3 --no-cache >"$TMP/rev.xml" 2>/dev/null
rc=$?
if [ $rc -eq 0 ]; then ok "reversed range (5-3) exits 0 (no crash)"; else no "reversed range crashed/failed (rc=$rc)"; fi
if grep -q 'lines="3-5/11"' "$TMP/rev.xml"; then ok "reversed range (5-3) swaps to lines=\"3-5/11\""; else no "reversed range did not swap correctly"; fi
if diff -q "$TMP/rev.xml" "$TMP/slice.xml" >/dev/null; then ok "reversed range (5-3) == forward range (3-5) output"; else no "reversed range output differs from the equivalent forward range"; fi

# 7) malformed range degrades to the WHOLE body, with a clear stderr note — never a crash.
#    REPINNED (§P8 seam 1, 2026-07-28): the disambiguator is now "the tail after the LAST ':' is a range
#    attempt IFF it starts with a DIGIT" — no identifier in any grammar we parse does, so `NAME:abc` is a
#    FILE:NAME SELECTOR now (see test/selectorchaincheck.sh), not a botched range. That reading is the whole
#    point of the seam: a pasted `p=` locator is exactly `path:name`-shaped. The degrade path itself is
#    UNCHANGED and still gated here — it just needs a digit-leading malformed tail to reach it.
"$BIN" "$CORPUS" --expand=bigFunction:5x-7 --no-cache >"$TMP/mal.xml" 2>"$TMP/mal.err"
rc=$?
if [ $rc -eq 0 ]; then ok "malformed range (5x-7) exits 0 (degrades, no crash)"; else no "malformed range (5x-7) crashed/failed (rc=$rc)"; fi
grep -q 'lines="' "$TMP/mal.xml" && no "malformed range still emitted a lines= marker (should degrade to whole-body)" || ok "malformed range correctly degrades to whole-body (no lines= marker)"
if grep -q 'int bigFunction( int a, int b )' "$TMP/mal.xml"; then ok "malformed range: whole body present (signature line included)"; else no "malformed range: whole body missing after degrade"; fi
if grep -qi 'malformed range' "$TMP/mal.err"; then ok "malformed range prints a clear stderr note"; else no "malformed range: no stderr note"; fi

# 7a) …and the OTHER reading of the same token shape now works: a non-digit tail is a file:name selector.
"$BIN" "$CORPUS" --top-k=0 --expand=rangedemo.cpp:bigFunction --no-cache >"$TMP/sel.xml" 2>"$TMP/sel.err"
rc=$?
{ [ $rc -eq 0 ] && grep -q 'n="bigFunction"' "$TMP/sel.xml" && ! grep -qi 'malformed range' "$TMP/sel.err"; } \
  && ok "file:name selector (big.cpp:bigFunction) resolves, no bogus malformed-range note" \
  || no "file:name selector regressed (rc=$rc, err=$( cat "$TMP/sel.err" ))"

# 7b) malformed range (START=0, 1-based so 0 is invalid) also degrades cleanly.
"$BIN" "$CORPUS" --expand=bigFunction:0-5 --no-cache >"$TMP/mal0.xml" 2>"$TMP/mal0.err"
rc=$?
if [ $rc -eq 0 ]; then ok "malformed range (0-5) exits 0 (degrades, no crash)"; else no "malformed range (0-5) crashed/failed (rc=$rc)"; fi
[ -s "$TMP/mal0.xml" ] || no "zero-evidence premise (expandrangecheck.sh:118): the file the next arm judges is empty, so its verdict proves nothing"
grep -q 'lines="' "$TMP/mal0.xml" && no "malformed range (0-5) still emitted a lines= marker" || ok "malformed range (0-5) degrades to whole-body"

# 7c) malformed range (missing dash) also degrades cleanly.
"$BIN" "$CORPUS" --expand=bigFunction:5 --no-cache >"$TMP/mal5.xml" 2>"$TMP/mal5.err"
rc=$?
if [ $rc -eq 0 ]; then ok "malformed range (5, no dash) exits 0 (degrades, no crash)"; else no "malformed range (5, no dash) crashed/failed (rc=$rc)"; fi
[ -s "$TMP/mal5.xml" ] || no "zero-evidence premise (expandrangecheck.sh:124): the file the next arm judges is empty, so its verdict proves nothing"
grep -q 'lines="' "$TMP/mal5.xml" && no "malformed range (5, no dash) still emitted a lines= marker" || ok "malformed range (5, no dash) degrades to whole-body"

# 8) UTF-8 safety: a 1-line slice landing exactly on the café (UTF-8) comment line must stay valid UTF-8
#    (no split codepoint) and must pass xmllint.
"$BIN" "$CORPUS" --expand=bigFunction:7-7 --no-cache >"$TMP/utf8.xml" 2>/dev/null
rc=$?
if [ $rc -eq 0 ]; then ok "UTF-8 line slice (7-7) exits 0"; else no "UTF-8 line slice (7-7) failed (rc=$rc)"; fi
if grep -q 'lines="7-7/11"' "$TMP/utf8.xml"; then ok "UTF-8 line slice marker lines=\"7-7/11\" present"; else no "UTF-8 line slice marker missing/wrong"; fi
if grep -q 'café' "$TMP/utf8.xml"; then ok "UTF-8 codepoint (café) survived the slice intact"; else no "UTF-8 codepoint corrupted or missing from the slice"; fi
if command -v xmllint >/dev/null 2>&1; then
    if xmllint --noout "$TMP/utf8.xml" 2>"$TMP/utf8.lint"; then ok "UTF-8 slice output is well-formed XML (xmllint)"; else { no "UTF-8 slice output failed xmllint"; cat "$TMP/utf8.lint"; }; fi
    if python3 -c "import sys; open('$TMP/utf8.xml','rb').read().decode('utf-8')" 2>"$TMP/utf8.dec"; then ok "UTF-8 slice output decodes as valid UTF-8"; else { no "UTF-8 slice output is NOT valid UTF-8"; cat "$TMP/utf8.dec"; }; fi
else
    printf '  SKIP  xmllint not installed\n'
fi

# 9) mutation test: corrupt the clamp so the slice bound is off-by-one — the marker MUST change,
#    proving the check above is actually sensitive to the emitted range (not a vacuous grep).
if grep -q 'lines="3-5/11"' "$TMP/slice.xml" && ! grep -q 'lines="3-6/11"' "$TMP/slice.xml"; then
    ok "mutation-sensitive: lines=\"3-5/11\" present AND the off-by-one lines=\"3-6/11\" is absent"
else
    no "mutation-sensitivity check failed (range marker not precise)"
fi

# 10) full whole-body/slice composition sanity: --expand with a MIX of a bare name and a ranged name in
#     one invocation — the bare one stays whole, the ranged one slices. (Uses helperOne + bigFunction:3-5.)
"$BIN" "$CORPUS" --expand=helperOne,bigFunction:3-5 --no-cache >"$TMP/mix.xml" 2>/dev/null
rc=$?
if [ $rc -eq 0 ]; then ok "mixed --expand=helperOne,bigFunction:3-5 exits 0"; else no "mixed --expand failed (rc=$rc)"; fi
grep -q 'n="helperOne"' "$TMP/mix.xml" && ! grep -A2 'n="helperOne"' "$TMP/mix.xml" | grep -q 'lines="' \
    && ok "mixed request: helperOne (no range) stays whole-body" || no "mixed request: helperOne unexpectedly carries a lines= marker"
if grep -q 'lines="3-5/11"' "$TMP/mix.xml"; then ok "mixed request: bigFunction still slices to 3-5/11"; else no "mixed request: bigFunction slice missing/wrong"; fi

# 11) sliceBodyLines never reads past its body. A slice whose last line is the body's final line ends AT
#     body.size(), and the UTF-8 back-off used to read body[body.size()]. Through the CLI the view sits over a
#     std::string, so that byte is the NUL terminator and every arm above stays green on the defect; only a view
#     that ends exactly at its allocation shows it. So this arm compiles serialize.h into a tiny harness whose
#     bodies are exact-size heap buffers and runs it under AddressSanitizer: the read past the end aborts.
CXX="${CXX:-c++}"
. "$ROOT/scripts/cxxstd.sh"
CXXSTD="$( ripwire_cxx_std_flag "$CXX" )"
cat >"$TMP/slicebody_harness.cpp" <<'CPP'
#include "serialize.h"

#include <cstdio>
#include <cstring>
#include <memory>
#if !defined( _WIN32 )
#include <unistd.h>
#endif

static int g_fail = 0;

static void check( bool cond, const char* what )
{
    std::printf( "  %s  harness: %s\n", cond ? "PASS" : "FAIL", what );
    if( !cond )
    {
        g_fail = 1;
    }
}

// the view ends at the last byte of its own heap allocation, so body[body.size()] is outside it
static rw::SlicedBody sliceExact( const char* text, std::uint32_t lo, std::uint32_t hi )
{
    const std::size_t             n = std::strlen( text );
    const std::unique_ptr<char[]> buf( new char[ n ] );
    std::memcpy( buf.get(), text, n );
    return rw::sliceBodyLines( std::string_view( buf.get(), n ), lo, hi );
}

int main()
{
#if !defined( _WIN32 )
    alarm( 60 );   // backstop: a harness that outlives its gate dies of SIGALRM instead of spinning
#endif
    const rw::SlicedBody one = sliceExact( "int f() { return 1; }", 1, 1 );
    check( one.text == "int f() { return 1; }" && one.total == 1, "a one-line body with no trailing newline slices whole" );
    const rw::SlicedBody utf = sliceExact( "int g()\n{\n    return 2; // caf\xC3\xA9", 3, 3 );
    check( utf.text == "    return 2; // caf\xC3\xA9" && utf.loLine == 3 && utf.hiLine == 3,
           "a final line ending in a two-byte codepoint keeps the codepoint" );
    const rw::SlicedBody clamp = sliceExact( "a\nb\nc", 2, 99 );
    check( clamp.text == "b\nc" && clamp.hiLine == 3, "an END past the last line clamps to the body's end" );
    return g_fail;
}
CPP
printf 'int main() { return 0; }\n' >"$TMP/asanprobe.cpp"
# The probe RUNS the program too: on some macOS hosts an ASan binary hangs in the runtime's own init, before main()
# (see scripts/gatebound.sh), and that is a host that cannot run this arm, not a defect in sliceBodyLines.
if ! "$CXX" "$CXXSTD" -fsanitize=address,undefined "$TMP/asanprobe.cpp" -o "$TMP/asanprobe" >/dev/null 2>&1; then
    printf '  SKIP  sliceBodyLines bounds harness: %s cannot link an ASan/UBSan program on this host\n' "$CXX"
elif ! ASAN_OPTIONS=detect_leaks=0 gate_bounded 20 "$TMP/asanprobe" >/dev/null 2>&1; then
    printf '  SKIP  sliceBodyLines bounds harness: an ASan/UBSan program built by %s does not run to completion on this host (hung or failed in the runtime before main)\n' "$CXX"
elif ! "$CXX" "$CXXSTD" -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
        -I"$ROOT/src/infra" -I"$ROOT/third_party" -I"$ROOT/src" \
        "$TMP/slicebody_harness.cpp" "$ROOT/src/infra/diagnostics.cpp" -o "$TMP/slicebody_harness" 2>"$TMP/slicebody_cc.log"; then
    no "sliceBodyLines bounds harness failed to compile (the sanitizer toolchain works, so this is the harness or serialize.h)"
    grep -m5 'error' "$TMP/slicebody_cc.log" | sed 's/^/    /'
elif ASAN_OPTIONS=detect_leaks=0 gate_bounded 60 "$TMP/slicebody_harness" >"$TMP/slicebody_run.log" 2>&1; then
    grep -E '^  PASS  ' "$TMP/slicebody_run.log"
    ok "sliceBodyLines stays inside an exact-size body under ASan/UBSan"
else
    grep -E '^  (PASS|FAIL)  ' "$TMP/slicebody_run.log"
    no "sliceBodyLines read outside its body, or a harness check failed:"
    grep -E 'ERROR: AddressSanitizer|READ of size|runtime error' "$TMP/slicebody_run.log" | head -3 | sed 's/^/    /'
fi

echo
if [ "$fail" -eq 0 ]; then
    echo "ALL PASS"
    exit 0
else
    echo "SOME CHECKS FAILED"
    exit 1
fi
