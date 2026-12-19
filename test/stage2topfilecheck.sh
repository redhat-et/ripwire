#!/usr/bin/env bash
# stage2topfilecheck.sh — the opt-in top-slot file chooser after stage 2 (src/forstage2topfile.h, RIPWIRE_STAGE2_TOPFILE=<table>) equals
# its Python reference (bench/stage2/pooled/topfile.py) and is off unless asked for.
#
# Arms (fixture created at runtime; every arm [G]):
#   D  the candidate dump (RIPWIRE_STAGE2_TOPFILE_FEATURES) names topfile.py's 29 columns, in order
#   P  parity: every candidate (its representative row, position and 29 columns, float32 bit for bit) equals topfile.py's, computed from
#      the binary's own stage-2 feature dump and the compiled stage-2 table's scores (bench/stage2/model_pooled_title.txt)
#   S  with the committed opt-in table (bench/stage2/topfile_rows.txt), every candidate's score equals topfile.py's int64 prediction, and
#      the answer's first row is the representative topfile.py chooses
#   V  not vacuous: the fixture offers at least two candidate files
#   O  off by default: the answer is byte-identical with RIPWIRE_STAGE2_TOPFILE unset, empty, and with only the candidate dump asked for
#   F  a forced table (its start is the candidate's position times +1: the LAST candidate wins) moves that candidate's representative to the
#      top, keeps the first five rows as the same set (the pass's invariant: fn@5, fn@10 and file@10 cannot move), and says so in the note
#   U  an unusable table file is reported on stderr and disclosed in the note, and the ranking equals the pass off
#   H  the hand blend (RIPWIRE_STAGE2_MODEL=hand: no learned stage-2 scores) never runs the chooser: the answer equals the hand blend's alone
# Usage:  bash test/stage2topfilecheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/stage2topfilecheck.sh

set -u
export RIPWIRE_NO_CORE_LEGEND=1
export RIPWIRE_NO_ROWLINES=1
unset RIPWIRE_STAGE2 RIPWIRE_STAGE2_MODEL RIPWIRE_STAGE2_FEATURES RIPWIRE_STAGE2_DUMP RIPWIRE_STAGE2_TOPFILE RIPWIRE_STAGE2_TOPFILE_FEATURES
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
REF="$ROOT/bench/stage2/pooled/topfile.py"
S2TABLE="$ROOT/bench/stage2/model_pooled_title.txt"
TFTABLE="$ROOT/bench/stage2/topfile_rows.txt"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "stage2topfilecheck: python3 is required (the reference is topfile.py)"; exit 1; }
# topfile.py (the reference behind D, P and S) needs numpy, which the CI runners' python3 lacks; those three arms SKIP there, by
# name, and every arm that reads only the binary still runs (learnedreprocheck (x) does the same). A local run with numpy runs all.
HAVE_NP=1
python3 -c 'import numpy' 2>/dev/null || HAVE_NP=0
echo "stage2topfilecheck: BIN=$BIN"

F="$TMP/fx"
mkdir -p "$F/src/http_server" "$F/src/routing" "$F/lib/cache" "$F/tests"
cat > "$F/src/http_server/request_parser.py" <<'PY'
class RequestParser:
    def __init__( self, stream ):
        self.stream = stream

    def parse_header( self, raw ):
        """parse one header line; a header value must decode as utf-8"""
        name, _, value = raw.partition( ":" )
        return name.strip(), value.strip().encode( "latin-1" ).decode( "utf-8" )

    def parseBody( self, raw, length ):
        """read the body of the request after the headers"""
        return raw[:length]

def decode_header_value( value ):
    """decode a header value as utf-8 and reject invalid bytes"""
    return value.decode( "utf-8" )
PY
cat > "$F/src/routing/router.py" <<'PY'
def route_request( request, table ):
    """find the handler for the request path in the routing table"""
    return table.get( request.path )

def add_route( table, path, handler ):
    """register a handler for a request path"""
    table[path] = handler
PY
cat > "$F/lib/cache/lru_cache.py" <<'PY'
class LRUCache:
    def evict_oldest( self ):
        """drop the oldest cached header entry"""
        return None

    def get_value( self, key ):
        """look up a cached parsed header value"""
        return None
PY
cat > "$F/header.py" <<'PY'
def parse_header_value( raw ):
    """parse a header value: decode the utf-8 bytes of the header value"""
    return raw.decode( "utf-8" )
PY
cat > "$F/tests/test_request_parser.py" <<'PY'
def test_parse_header_rejects_invalid_utf8():
    """the parser rejects a header whose value is not valid utf-8"""
    assert True
PY
BODY='When a client sends a request whose header value holds valid multi-byte UTF-8, the server answers 400. The router never sees the request, the LRU cache of parsed header values stays empty, and evicting the oldest entry does not help. Decoding the header value with latin-1 first looks wrong.'
TASK="$( printf '%s\n%s' 'RequestParser parse_header rejects valid utf-8 header values' "$BODY" )"

# ans OUT [ENV=VAL ...]: the --for answer and its candidates export (path:line per row) under the given environment
ans(){
    local out="$1"; shift
    env "$@" "$BIN" "$F" --for="$TASK" --no-cache > "$out.xml" 2> "$out.err" || return 1
    env "$@" "$BIN" "$F" --for="$TASK" --no-cache --format=candidates --top-k=1000 > "$out.cand" 2>> "$out.err" || return 1
    python3 - "$out.cand" > "$out.rows" <<'EOF'
import re, sys
for p, l in re.findall( r'<cand [^>]*? p="([^"]*)" l="([0-9]+)"', open( sys.argv[1], encoding="utf-8" ).read() ): print( p + ":" + l )
EOF
}
note(){ grep -o '\[stage 2 top slot:[^]]*\]' "$1.xml" | head -1; }

ans "$TMP/off" || no "the binary failed on the default answer: $( head -c 300 "$TMP/off.err" )"
ans "$TMP/dump" RIPWIRE_STAGE2_FEATURES="$TMP/s2.tsv" RIPWIRE_STAGE2_TOPFILE_FEATURES="$TMP/tf.tsv" || no "the binary failed writing the dumps"
ans "$TMP/sel" RIPWIRE_STAGE2_TOPFILE="$TFTABLE" RIPWIRE_STAGE2_FEATURES="$TMP/s2s.tsv" RIPWIRE_STAGE2_TOPFILE_FEATURES="$TMP/tfs.tsv" \
    || no "the binary failed with the opt-in table"

if [ "$HAVE_NP" = 1 ]; then
    # D: the dump's columns
    cols="$( grep -v '^#' "$TMP/tf.tsv" 2>/dev/null | head -1 | cut -f7-35 | tr '\t' ',' )"
    want="$( cd "$ROOT/bench/stage2/pooled" && python3 -c 'import topfile; print( ",".join( topfile.CN ) )' )"
    if [ -n "$cols" ] && [ "$cols" = "$want" ]; then ok "D  the candidate dump names topfile.py's 29 columns in order"; else no "D  dump columns [$cols] != [$want]"; fi

    # P / S: parity with the reference
    out="$( cd "$ROOT/bench/stage2/pooled" && python3 "$REF" gate "$TMP/s2.tsv" "$TMP/tf.tsv" "$S2TABLE" 2>&1 )"
    rc=$?
    if [ "$rc" -eq 0 ]; then ok "P  every candidate equals topfile.py ($( printf '%s\n' "$out" | tail -1 ))"; else no "P  $( printf '%s\n' "$out" | head -4 | tr '\n' ' ' )"; fi
    out="$( cd "$ROOT/bench/stage2/pooled" && python3 "$REF" gate "$TMP/s2s.tsv" "$TMP/tfs.tsv" "$S2TABLE" "$TFTABLE" 2>&1 )"
    rc=$?
    pick="$( printf '%s\n' "$out" | tail -1 | sed -n 's/.*picks position \([0-9]*\).*/\1/p' )"
    if [ "$rc" -eq 0 ] && [ -n "$pick" ]; then
        # the answer's first row is the reference's chosen representative: row `pick` of the pass-off order
        want1="$( sed -n "$(( pick + 1 ))p" "$TMP/off.rows" )"
        got1="$( head -1 "$TMP/sel.rows" )"
        if [ "$want1" = "$got1" ]; then
            ok "S  scores equal topfile.py's int64 prediction and the answer leads with its pick (position $pick: $got1)"
        else
            no "S  the answer leads with $got1, the reference picks position $pick ($want1)"
        fi
    else
        no "S  $( printf '%s\n' "$out" | head -4 | tr '\n' ' ' )"
    fi
else
    printf '  SKIP  D/P/S: python3 has no numpy, which topfile.py (the reference) needs; the dump columns, parity and scores were not compared\n'
fi

# V: not vacuous
nc="$( grep -vc '^#' "$TMP/tf.tsv" 2>/dev/null )"
if [ "${nc:-0}" -ge 3 ]; then ok "V  the fixture offers $(( nc - 1 )) candidate files"; else no "V  vacuous fixture: $(( ${nc:-1} - 1 )) candidates"; fi

# O: off by default
ans "$TMP/empty" RIPWIRE_STAGE2_TOPFILE=
if cmp -s "$TMP/off.xml" "$TMP/empty.xml" && cmp -s "$TMP/off.cand" "$TMP/empty.cand" && cmp -s "$TMP/off.xml" "$TMP/dump.xml" && cmp -s "$TMP/off.cand" "$TMP/dump.cand"; then
    ok "O  unset, empty and dump-only answers are byte-identical"
else
    no "O  the pass changed an answer it was not asked to change"
fi

# F: a forced table — no trees, start = pos x 1.0 (fixed point 2^20): the last candidate wins
printf 'ripwire.stage2_topfile_trees/v1\n29 20 1 1048576 1 0 1\n-1\n0\n' > "$TMP/force.txt"
ans "$TMP/force" RIPWIRE_STAGE2_TOPFILE="$TMP/force.txt"
last="$(( nc - 2 ))"   # the last candidate's index among the dumped rows
lastpos="$( grep -v '^#' "$TMP/tf.tsv" | sed -n "$(( last + 2 ))p" | cut -f6 )"
want1="$( sed -n "$(( lastpos + 1 ))p" "$TMP/off.rows" )"
got1="$( head -1 "$TMP/force.rows" )"
set5a="$( head -5 "$TMP/off.rows" | sort | tr '\n' ' ' )"; set5b="$( head -5 "$TMP/force.rows" | sort | tr '\n' ' ' )"
rest="$( tail -n +6 "$TMP/off.rows" | md5 2>/dev/null || tail -n +6 "$TMP/off.rows" | md5sum )"; restb="$( tail -n +6 "$TMP/force.rows" | md5 2>/dev/null || tail -n +6 "$TMP/force.rows" | md5sum )"
if [ -n "$lastpos" ] && [ "$lastpos" -gt 0 ] && [ "$got1" = "$want1" ] && [ "$set5a" = "$set5b" ] && [ "$rest" = "$restb" ] && [ -n "$( note "$TMP/force" )" ]; then
    ok "F  the forced table leads with row $(( lastpos + 1 )) ($got1), the first five rows are the same set, the rest unchanged, and the note says so"
else
    no "F  forced: lead $got1 (want $want1, position ${lastpos:-?}); first-five sets [$set5a] vs [$set5b]; rest $( [ "$rest" = "$restb" ] && echo same || echo moved ); note [$( note "$TMP/force" )]"
fi

# U: an unusable table file
printf 'not a table\n' > "$TMP/bad.txt"
ans "$TMP/bad" RIPWIRE_STAGE2_TOPFILE="$TMP/bad.txt"
if grep -q 'RIPWIRE_STAGE2_TOPFILE' "$TMP/bad.err" && cmp -s "$TMP/off.rows" "$TMP/bad.rows" && note "$TMP/bad" | grep -q unusable; then
    ok "U  an unusable table is reported on stderr, disclosed in the note, and ranks as the pass off"
else
    no "U  unusable table: stderr [$( head -c 200 "$TMP/bad.err" )], rows $( cmp -s "$TMP/off.rows" "$TMP/bad.rows" && echo same || echo differ ), note [$( note "$TMP/bad" )]"
fi

# H: the hand blend never runs the chooser
ans "$TMP/hand" RIPWIRE_STAGE2_MODEL=hand
ans "$TMP/handf" RIPWIRE_STAGE2_MODEL=hand RIPWIRE_STAGE2_TOPFILE="$TMP/force.txt"
if cmp -s "$TMP/hand.xml" "$TMP/handf.xml" && cmp -s "$TMP/hand.cand" "$TMP/handf.cand"; then
    ok "H  under the hand blend the chooser does not run"
else
    no "H  the chooser ran without learned stage-2 scores"
fi

if [ "$fail" -eq 0 ]; then echo "stage2topfilecheck: PASS"; else echo "stage2topfilecheck: FAIL"; fi
exit "$fail"
