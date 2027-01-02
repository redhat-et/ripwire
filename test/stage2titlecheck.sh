#!/usr/bin/env bash
# stage2titlecheck.sh — stage 2's title_cover column (src/stage2title.h; bench/learned/INPUTS_FROM_MISSES.md §9-§10) equals its Python
# reference (bench/learned/inputs_from_misses/ifm_title.py, on ifm_signals.py's own tokenizer, loose match, idf and share) on every
# neighbourhood row, as float32, bit for bit.
#
# Arms (fixture created at runtime; every arm [G]):
#   D  the feature dump (RIPWIRE_STAGE2_FEATURES) names title_cover as its 31st column
#   T1 a task whose first line is the issue title and whose body is long: every row equals the reference
#   T2 the same words with no newline (an agent's one-line task: the whole task is the title): every row equals the reference
#   T3 a `<!-- … -->` comment and an unticked `- [ ]` box before the title: every row equals the reference
#   V  not vacuous: T1 has a row at 1, a row strictly between 0 and 1 and a row at 0, and T1 and T2 differ on some row (the first line,
#      not the whole task, is what T1 reads)
#   X  the column changes nothing in the answer: the default --for answer is byte-identical with and without the dump
#   E  the title rule reads the task, it never rewrites it: the `title\nbody` answer's root task= is the task passed, newline and all
#      (escaped &#10;), and so is every continuation next= that re-spells it; the candidates export's root task= too, where it names one
#   Q  the title rule changes no ranking but stage 2's: `title\nbody` and the one-line `title body` give byte-identical answers, the default
#      --for answer and the candidates export, with stage 2 off and under the 30-column refit (RIPWIRE_STAGE2_MODEL=model_pooled_refit.txt,
#      a table that never reads title_cover) — the first newline is read as a space by every ranker (docs/COMMANDS.md --for). Since
#      2026-12-18 the compiled table reads column 31, so with it the two answers may differ, and only through stage 2 (Q2: they differ on
#      this fixture's candidates, so the column is live in the default). Q and Q2 compare the answers with the echoed newline (&#10;, E)
#      read as a space and est_tokens= blanked (the escape is 4 bytes longer, so the price moves): the echo is the one place the two
#      tasks' bytes may and must differ.
#
# The reference's candidates are the first 200 rows of the stage-off order (RIPWIRE_STAGE2=0 --format=candidates, the order stage 2 starts
# from) plus the neighbourhood rows, as the binary's.
# Usage:  bash test/stage2titlecheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/stage2titlecheck.sh

set -u
export RIPWIRE_NO_CORE_LEGEND=1
export RIPWIRE_NO_ROWLINES=1
unset RIPWIRE_STAGE2 RIPWIRE_STAGE2_MODEL RIPWIRE_STAGE2_FEATURES RIPWIRE_STAGE2_DUMP
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
REF="$ROOT/bench/learned/inputs_from_misses/ifm_title.py"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" stage2titlecheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "stage2titlecheck: python3 is required (the reference is ifm_title.py)"; exit 1; }
echo "stage2titlecheck: BIN=$BIN"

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
printf '%s\n%s' 'RequestParser parse_header rejects valid utf-8 header values' "$BODY" > "$TMP/t1"
printf '%s %s' 'RequestParser parse_header rejects valid utf-8 header values' "$BODY" > "$TMP/t2"
printf '%s\n%s\n%s\n%s' '<!-- please fill the template -->' '- [ ] I searched the issues' 'RequestParser parse_header rejects valid utf-8 header values' "$BODY" > "$TMP/t3"

# run TASK_FILE NAME: the stage-off candidates (the reference's order) and the default answer's feature dump
run(){
    local task; task="$( cat "$1" )"
    RIPWIRE_STAGE2=0 "$BIN" "$F" --for="$task" --format=candidates --top-k=1000000000 --no-cache > "$TMP/$2.cand.xml" 2> "$TMP/$2.err" || return 1
    RIPWIRE_STAGE2_FEATURES="$TMP/$2.tsv" "$BIN" "$F" --for="$task" --no-cache > "$TMP/$2.on.xml" 2>> "$TMP/$2.err" || return 1
    [ -s "$TMP/$2.tsv" ]
}

for t in t1 t2 t3; do
    run "$TMP/$t" "$t" || no "$t: the binary failed or wrote no feature dump: $( head -c 300 "$TMP/$t.err" )"
done

# D: the dump's 31st column is title_cover
hdr="$( grep -v '^#' "$TMP/t1.tsv" | head -1 )"
if [ "$( printf '%s' "$hdr" | awk -F'\t' '{ print $(5 + 31) }' )" = "title_cover" ]; then
    ok "D  the feature dump's 31st column is title_cover"
else
    no "D  the feature dump's 31st column is not title_cover: $hdr"
fi

# T1-T3: every row equals the reference
for t in t1 t2 t3; do
    out="$( python3 "$REF" gate "$TMP/$t" "$TMP/$t.cand.xml" "$TMP/$t.tsv" 2>&1 )"
    rc=$?
    summary="$( printf '%s\n' "$out" | tail -1 )"
    if [ "$rc" -eq 0 ]; then
        ok "T${t#t} $t: every neighbourhood row equals ifm_title.py ($summary)"
    else
        no "T${t#t} $t: the binary and ifm_title.py differ: $( printf '%s\n' "$out" | head -5 | tr '\n' ' ' )"
    fi
done

# V: not vacuous
col(){ grep -v '^#' "$1" | awk -F'\t' 'NR > 1 { print $2 ":" $3 " " $(5 + 31) }' | sort; }
col "$TMP/t1.tsv" > "$TMP/t1.col"; col "$TMP/t2.tsv" > "$TMP/t2.col"
one="$( awk '$2 == 1' "$TMP/t1.col" | wc -l | tr -d ' ' )"
mid="$( awk '$2 > 0 && $2 < 1' "$TMP/t1.col" | wc -l | tr -d ' ' )"
zero="$( awk '$2 == 0' "$TMP/t1.col" | wc -l | tr -d ' ' )"
if [ "$one" -ge 1 ] && [ "$mid" -ge 1 ] && [ "$zero" -ge 1 ] && ! cmp -s "$TMP/t1.col" "$TMP/t2.col"; then
    ok "V  T1 has rows at 1 ($one), between 0 and 1 ($mid) and at 0 ($zero), and differs from the one-line task"
else
    no "V  vacuous fixture: T1 rows at 1=$one, between=$mid, 0=$zero; T1 and T2 $( cmp -s "$TMP/t1.col" "$TMP/t2.col" && echo agree || echo differ )"
fi

# X: the dump changes nothing in the answer
"$BIN" "$F" --for="$( cat "$TMP/t1" )" --no-cache > "$TMP/t1.plain.xml" 2>/dev/null
if cmp -s "$TMP/t1.plain.xml" "$TMP/t1.on.xml"; then
    ok "X  the default answer is byte-identical with and without the feature dump"
else
    no "X  writing the feature dump changed the answer"
fi

# E: the answer echoes the task passed — the title rule folds the newline for the rankers only
"$BIN" "$F" --for="$( cat "$TMP/t1" )" --no-cache > "$TMP/ea" 2>/dev/null
"$BIN" "$F" --for="$( cat "$TMP/t1" )" --format=candidates --top-k=1000 --no-cache > "$TMP/eb" 2>/dev/null
ev="$( python3 - "$TMP/t1" "$TMP/ea" "$TMP/eb" <<'EOF7'
import html, re, sys
task = open( sys.argv[1], encoding="utf-8" ).read()
bad = []
for p in sys.argv[2:]:
    doc = open( p, encoding="utf-8" ).read()
    m = re.search( r'<(?:ctx|candidates)\b[^>]*? task="([^"]*)"', doc )
    if p.endswith( "/ea" ) and not m:
        bad.append( "ea: the default answer's root names no task=" )
    if m and html.unescape( m.group( 1 ) ) != task:
        bad.append( "%s root task= %r" % ( p.rsplit( "/", 1 )[-1], ( html.unescape( m.group( 1 ) ) if m else None ) and html.unescape( m.group( 1 ) )[:60] ) )
    title_end = task.index( "\n" )
    for n in re.findall( r' next="([^"]*)"', doc ):
        n = html.unescape( n )
        if task[:title_end] in n and task[:title_end + 1] not in n:
            bad.append( "%s next= folds the newline: %r" % ( p.rsplit( "/", 1 )[-1], n[:80] ) )
print( "ok" if not bad else "; ".join( bad[:3] ) )
EOF7
)"
[ "$ev" = ok ] && ok "E  the answer and the candidates export echo the task passed, its newline kept (root task=, every next= that re-spells it)" \
    || no "E  the task was rewritten in the answer: $ev"
norm() { sed -e 's/&#10;/ /g' -e 's/ est_tokens="[0-9]*"/ est_tokens=""/g' "$1"; }   # the echo's own bytes: &#10; for the space, and its price

# Q: the title rule changes no ranking but stage 2's (stage 2 off; stage 2 on a table that never reads title_cover)
q=0
REFIT30="$ROOT/bench/stage2/model_pooled_refit.txt"
for st in "RIPWIRE_STAGE2=0" "RIPWIRE_STAGE2_MODEL=$REFIT30"; do
    for form in "" "--format=candidates --top-k=1000"; do
        # shellcheck disable=SC2086
        env "$st" "$BIN" "$F" --for="$( cat "$TMP/t1" )" $form --no-cache > "$TMP/qa" 2>/dev/null
        # shellcheck disable=SC2086
        env "$st" "$BIN" "$F" --for="$( cat "$TMP/t2" )" $form --no-cache > "$TMP/qb" 2>/dev/null
        if [ ! -s "$TMP/qa" ] || ! cmp -s <( norm "$TMP/qa" ) <( norm "$TMP/qb" ); then
            q=1; no "Q  ${st#*=}, ${form:-default answer}: \`title\\nbody\` and the one-line task answer differently"
        fi
    done
done
[ "$q" -eq 0 ] && ok "Q  title\\nbody and the one-line task: byte-identical answers and candidates, stage 2 off and on the 30-column refit"
# Q2: the compiled table reads the title — on this fixture the two tasks' candidates differ
"$BIN" "$F" --for="$( cat "$TMP/t1" )" --format=candidates --top-k=1000 --no-cache > "$TMP/qa" 2>/dev/null
"$BIN" "$F" --for="$( cat "$TMP/t2" )" --format=candidates --top-k=1000 --no-cache > "$TMP/qb" 2>/dev/null
if [ -s "$TMP/qa" ] && ! cmp -s <( norm "$TMP/qa" ) <( norm "$TMP/qb" ); then
    ok "Q2 the compiled table reads column 31: title\\nbody and the one-line task order the candidates differently"
else
    no "Q2 the compiled table's candidates are the same for title\\nbody and the one-line task: title_cover is not live in the default"
fi

[ "$fail" -eq 0 ] && echo "stage2titlecheck: PASS" || echo "stage2titlecheck: FAIL"
exit "$fail"
