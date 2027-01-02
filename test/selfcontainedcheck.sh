#!/usr/bin/env bash
# selfcontainedcheck.sh — the executable must not consult the source checkout for tags queries.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"
trap 'rm -rf "$TMP"' EXIT
fail=0

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { printf 'no ripwire binary at %s\n' "$BIN"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" selfcontainedcheck   # a binary that cannot run fails every arm: stop before them

if strings "$BIN" | grep -Fq "$ROOT/queries"; then
    no "binary contains the source-tree query path"
else
    ok "binary contains no source-tree query path"
fi

if rg -n 'RIPWIRE_QUERY_DIR' "$ROOT/CMakeLists.txt" "$ROOT/src" >/dev/null; then
    no "build/source still defines RIPWIRE_QUERY_DIR"
else
    ok "no RIPWIRE_QUERY_DIR build seam remains"
fi

mkdir -p "$TMP/isolated/corpus"
cp "$BIN" "$TMP/isolated/ripwire"
cp "$ROOT/test/elixirfix/math.ex" "$TMP/isolated/corpus/"
cp "$ROOT/test/fixture/geometry.cpp" "$ROOT/test/fixture/geometry.h" "$TMP/isolated/corpus/"

( cd / && "$TMP/isolated/ripwire" "$TMP/isolated/corpus" --no-cache >"$TMP/a.xml" 2>"$TMP/a.err" )
rc=$?
( cd / && "$TMP/isolated/ripwire" "$TMP/isolated/corpus" --no-cache >"$TMP/b.xml" 2>"$TMP/b.err" )

if [ "$rc" = 0 ] && grep -q ' n="distance"' "$TMP/a.xml" && ! grep -q 'tags.scm' "$TMP/a.err"; then
    ok "isolated copied binary parses a representative corpus"
else
    no "isolated copied binary did not parse cleanly"
fi

if diff -q "$TMP/a.xml" "$TMP/b.xml" >/dev/null; then
    ok "isolated output is byte-deterministic"
else
    no "isolated output is not deterministic"
fi

if command -v xmllint >/dev/null 2>&1 && xmllint --noout "$TMP/a.xml" 2>/dev/null; then
    ok "isolated output is well-formed XML"
else
    no "isolated output is not well-formed XML or xmllint is unavailable"
fi

if python3 - "$TMP/a.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
syms = {s.get('n'): s for s in ET.parse(sys.argv[1]).iter('s')}
assert {'Sample.Math', 'square/1', 'twice/1', 'secret/0', 'answer/0'} <= set(syms)
assert 'square/1' in {c.get('n') for c in syms['twice/1'].iter('c')}
assert 'secret/0' in {c.get('n') for c in syms['answer/0'].iter('c')}
PY
then
    ok "isolated binary extracts Elixir definitions and call edges"
else
    no "isolated binary did not extract Elixir definitions and call edges"
fi

# Execute the generated C++ interface, rather than trusting a source-text count. When
# testing an installed binary, configure the source tree in scratch space to obtain its query model.
generatedDir="$( dirname "$BIN" )/generated"
if [ ! -f "$generatedDir/embedded_queries.h" ]; then
    # Configure the scratch model the way BIN was built: each optional grammar it names on --version (test/lib/optgrammar.py)
    # becomes -DRIPWIRE_GRAMMAR_<NAME>=ON, or an installed ON binary is checked against a default model (CodeRabbit 4990586382).
    grammarOpts=()
    while IFS= read -r g; do
        [ -n "$g" ] && grammarOpts+=( "-DRIPWIRE_GRAMMAR_$( printf '%s' "$g" | tr '[:lower:]' '[:upper:]' )=ON" )
    done < <( python3 -I "$ROOT/test/lib/optgrammar.py" grammars "$BIN" )
    if cmake -S "$ROOT" -B "$TMP/query-model" -DFETCHCONTENT_FULLY_DISCONNECTED=ON ${grammarOpts[@]+"${grammarOpts[@]}"} >"$TMP/configure.log" 2>&1; then
        generatedDir="$TMP/query-model/generated"
    else
        no "could not configure the embedded-query model"
        cat "$TMP/configure.log"
    fi
fi
cat > "$TMP/query-model.cpp" <<'CPP'
#include "embedded_queries.h"
#include <cstdio>

/// Emit each embedded query's name and exact bytes through the public generated lookup interface.
int main()
{
    for( const auto& query : rw::embedded_queries::kEmbeddedQueries )
    {
        const auto source = rw::embedded_queries::queryFor( query.sub );
        if( source != query.source ) return 1;
        std::printf( "%.*s\t", int( query.sub.size() ), query.sub.data() );
        for( unsigned char byte : source ) std::printf( "%02x", unsigned( byte ) );
        std::putchar( '\n' );
    }
}
CPP
if "${CXX:-c++}" -std=c++17 -I"$generatedDir" "$TMP/query-model.cpp" -o "$TMP/query-model-bin" \
    && "$TMP/query-model-bin" > "$TMP/queries.tsv" \
    && python3 - "$ROOT/queries" "$TMP/queries.tsv" "$ROOT/CMakeLists.txt" "$ROOT/test/lib" "$BIN" <<'PYQUERIES'
import pathlib, re, sys
expected = {p.parent.name: p.read_bytes() for p in pathlib.Path(sys.argv[1]).glob('*/tags.scm')}
# An OPTIONAL grammar's query (CMakeLists.txt: `list(APPEND _ripwire_query_names X)` inside `if(RIPWIRE_GRAMMAR_...)`) is
# embedded only in a build that compiled the grammar, which names it on --version (test/lib/optgrammar.py). It is
# expected exactly then: absent from a default build, present (and byte-identical) in an ON build.
sys.path.insert(0, sys.argv[4]); import optgrammar
optional = set(re.findall(r'list\(APPEND _ripwire_query_names (\w+)\)', pathlib.Path(sys.argv[3]).read_text()))
assert optional <= expected.keys(), f'optional query names with no committed queries/<name>/tags.scm: {optional - expected.keys()}'
compiled = set(optgrammar.optional_grammars(sys.argv[5]))
for name in optional - compiled:
    del expected[name]
rows = [line.split('\t') for line in pathlib.Path(sys.argv[2]).read_text().splitlines()]
actual = {name: bytes.fromhex(source) for name, source in rows}
assert len(actual) == len(rows), 'duplicate embedded query names'
assert expected and actual == expected, f'query set or contents differ: missing={expected.keys()-actual.keys()}, extra={actual.keys()-expected.keys()}'
PYQUERIES
then
    ok "generated lookup serves every committed query with identical contents and no extras"
else
    no "complete embedded-query inventory or contents differ from committed queries"
fi

[ "$fail" = 0 ] && printf 'ALL PASS\n' || printf 'FAILURES ABOVE\n'
exit "$fail"
