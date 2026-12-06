#!/usr/bin/env bash
# identpartscheck.sh — CodeRabbit #1009 #4: foranswerfirst.h identParts (the EXPLORE-CAP-BUILD ORD term words, wordParts) keeps the
# part after an identifier's leading underscores. `_parse_config` lost `parse`: the first part began at the `_`, and a part starting
# with `_` was dropped whole. Read only under RIPWIRE_CAP_ORDER's kOrderTerms bit (not in the default), so the gate drives wordParts
# directly from a standalone .cpp (the header is self-contained) rather than through a ranked page whose order would hide it.
# ARMS (each counts what it saw and FAILS on zero)
#   (1) the probe builds and runs
#   (U) leading underscores: `_parse_config` -> parse, config; `__init__` -> init; `_x_handler` -> handler (2-byte part `x` too short)
#   (C) controls: `parseHTTPHeader` -> parse, http, header (and the whole word); `plain_word` -> plain, word
# RED FIRST: on the parent (d0d7aabfa) (U) fails: no `parse` for `_parse_config`.
# Usage: bash test/identpartscheck.sh [BIN]   (BIN is ignored: the probe compiles src/ directly; IDENTPARTS_SRC_ROOT=<tree> probes
#        another checkout's src/, e.g. the parent commit's for the red run)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
SRCROOT="${IDENTPARTS_SRC_ROOT:-$ROOT}"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "identpartscheck: SRC_ROOT=$SRCROOT"
CXX="${CXX:-clang++}"
command -v "$CXX" >/dev/null 2>&1 || CXX=c++
command -v "$CXX" >/dev/null 2>&1 || CXX=g++
. "$ROOT/scripts/cxxstd.sh"
CXXSTD="$( ripwire_cxx_std_flag "$CXX" )"
cat >"$TMP/probe.cpp" <<'CPP'
#include "foranswerfirst.h"
#include <cstdio>
int main( int argc, char** argv )
{
    for( int i = 1; i < argc; ++i )
    {
        std::string line;
        for( const std::string& w : rw::answerfirst::wordParts( argv[ i ] ) )
        {
            line += ( line.empty() ? "" : " " ) + w;
        }
        std::printf( "%s\n", line.c_str() );
    }
    return 0;
}
CPP
if "$CXX" "$CXXSTD" -I "$SRCROOT/src" -I "$SRCROOT/src/infra" -I "$SRCROOT/third_party" "$TMP/probe.cpp" "$SRCROOT/src/infra/diagnostics.cpp" \
       -o "$TMP/probe" 2>"$TMP/build.err" && [ -x "$TMP/probe" ]; then ok "(1) the wordParts probe built"
else no "(1) the probe did not build: $( head -c 600 "$TMP/build.err" )"; echo "identpartscheck: FAIL"; exit 1; fi
seen=0
# has WORD... : every listed part is among the words wordParts gives for the identifier
check(){ local arm="$1" id="$2"; shift 2; local got; seen=$(( seen + 1 ))
    got=" $( "$TMP/probe" "$id" ) " || { no "($arm) \`$id\`: the probe exited $? (gateexitcheck H1: its status carries its own checks)"; return; }
    for w in "$@"; do case "$got" in *" $w "*) ;; *) no "($arm) \`$id\`: no part '$w' (got:${got% })"; return; esac; done
    ok "($arm) \`$id\` -> $* (got:${got% })"; }
check U _parse_config parse config
check U __init__ init
check U _x_handler handler
check C parseHTTPHeader parse http header parsehttpheader
check C plain_word plain word
if [ "$seen" -ge 5 ]; then ok "(count) $seen identifiers checked"; else no "(count) only $seen identifiers checked"; fi
[ "$fail" = 0 ] && echo "identpartscheck: PASS" || { echo "identpartscheck: FAIL"; exit 1; }
