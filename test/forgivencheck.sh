#!/usr/bin/env bash
# forgivencheck.sh — `--for=TASK --given=SYM` (and the MCP `for` verb's `given` field): rerank the answer around a site the caller
# has already confirmed (src/forgiven.h).
#
# WHAT IT IS FOR. An agent that has found ONE function of a fix asks "what else changes with it?". The co-edit study
# (sprint073/fn073/ideation/COEDIT_LOOKUP.md, 742 multi-gold LocBench issues) measured a small linear blend over the function rows of
# the answer's top files — the --for order itself, body-word similarity to the given site, call adjacency (one hop and a shared
# neighbour), same class, line distance — at +16.7 points of strict complete@10 over the plain --for order. --given is that blend.
#
# WHAT THIS GATE ASSERTS, on a three-file Python fixture written below:
#   (A) refusals: --given without --for, and an empty --given=, exit non-zero and say why (a modifier alone must not no-op silently);
#   (B) a resolved site leads the answer (r=1), and the rows below it are the reranked co-edit head: the same-class, call-adjacent
#       sibling `_evict_oldest` is within the first three rows under it, and an unrelated function of another file is not in the
#       first five; the answer lists the same rows as plain --for, only reordered; the default answer discloses the rerank —
#       and premise (B0): without --given the site is NOT row 1, so (B) measures a rerank, not the plain order;
#   (C) an unresolved SYM is disclosed in the answer (the note names it) and leaves the ranking exactly as plain --for ranks it;
#   (D) deterministic: the same call twice is byte-identical (candidates and the default bundle);
#   (G) a comma list: both sites lead, in the order given;
#   (M) MCP `for` with `given`: its <sigs> rows in r= order equal the CLI --for --given answer's, its text carries the same
#       disclosure, and `given:""` refuses (-32602) rather than reading as absent;
#   (W) the default and full-legend --for --given answers are well-formed XML;
#   (R) routing: --help=--for, the MCP instructions, `given`'s schema description on for/explore and four skills say WHEN to use
#       it (after the agent confirms a site). Red on a binary built before the routing lane (fn074/for-given ad8edca7a).
#
# Usage:  bash test/forgivencheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/forgivencheck.sh
# Exits non-zero on any failure.

set -u
export RIPWIRE_NO_ROWLINES=1        # FMT2: rows read as elements (rowlinescheck pins the line form)
export RIPWIRE_NO_SIGX=1            # TL1 M1: rows read in place (forsigxcheck pins SIGX)
export RIPWIRE_NO_TAIL_SAMEDIR=1    # TL1 M2: the tail in rank order (foranswerfirstcheck pins M2)
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" forgivencheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "forgivencheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
FX="$TMP/fx"; mkdir -p "$FX/pkg"
cat > "$FX/pkg/cache.py" <<'EOF'
"""A bounded least-recently-used cache."""


class LruCache:
    """Keeps at most `capacity` entries; the oldest is evicted first."""

    def __init__(self, capacity, eviction_hook=None):
        self._capacity = capacity
        self._entries = {}
        self._order = []
        self._evictions = 0
        self._eviction_hook = eviction_hook

    def get(self, key):
        if key not in self._entries:
            return None
        self._order.remove(key)
        self._order.append(key)
        return self._entries[key]

    def put(self, key, value):
        if key in self._entries:
            self._order.remove(key)
        elif len(self._entries) >= self._capacity:
            self._evict_oldest()
        self._entries[key] = value
        self._order.append(key)

    def _evict_oldest(self):
        oldest = self._order.pop(0)
        del self._entries[oldest]
        self._evictions += 1
        if self._eviction_hook is not None:
            self._eviction_hook(oldest)

    def stats(self):
        return {"size": len(self._entries), "evictions": self._evictions}

    def clear(self):
        self._entries.clear()
        self._order.clear()


def format_size(count):
    return "%d entries" % count
EOF
cat > "$FX/pkg/server.py" <<'EOF'
from pkg.cache import LruCache

CACHE = LruCache(128)


def handle_request(key, loader):
    value = CACHE.get(key)
    if value is None:
        value = loader(key)
        CACHE.put(key, value)
    return value


def report_capacity():
    return CACHE.stats()


def warm_cache(keys, loader):
    for key in keys:
        CACHE.put(key, loader(key))
EOF
cat > "$FX/pkg/metrics.py" <<'EOF'
def record_eviction(counter, key):
    counter[key] = counter.get(key, 0) + 1


def capacity_reached(size, capacity):
    return size >= capacity


def reset_counters(counter):
    counter.clear()
EOF
# (E): one name, six definitions, ONE file — five typing.overload stubs and the implementation (the implementation is line 24)
cat > "$FX/pkg/loader.py" <<'EOF'
from typing import overload


@overload
def load(source: str) -> bytes: ...
@overload
def load(source: bytes) -> bytes: ...
@overload
def load(source: int) -> bytes: ...
@overload
def load(source: float) -> bytes: ...
@overload
def load(source: list) -> bytes: ...


def decode_payload(raw):
    return bytes(raw)


def open_stream(source):
    return iter([source])


def load(source):
    chunks = []
    for part in open_stream(source):
        chunks.append(decode_payload(part))
    return b"".join(chunks)
EOF
# ... and a typing stub beside it (numpy's _function_base_impl.pyi shape): `pkg/loader.py` is a path substring of `pkg/loader.pyi`
cat > "$FX/pkg/loader.pyi" <<'EOF'
from typing import overload

@overload
def load(source: str) -> bytes: ...
@overload
def load(source: bytes) -> bytes: ...
@overload
def load(source: int) -> bytes: ...
def load(source: object) -> bytes: ...
EOF
TASK="the cache evicts entries too early when capacity is reached and the eviction hook fires twice"
SITE="pkg/cache.py::LruCache::put"
CC="--cache=$TMP/cache"

# names.py FILE: the candidates rows' id= in r= order, one per line
cat > "$TMP/names.py" <<'PY'
import re, sys
s = open( sys.argv[ 1 ], encoding = "utf-8", errors = "replace" ).read()
for a in re.findall( r'<cand ([^>]*)>', s ):
    print( ( re.search( r'\bid="([^"]*)"', a ) or [ None, "?" ] )[ 1 ] )
PY
# entries.py FILE: the <sigs> rows (<d> and <t>) as "r p:l:name" in r= order (mcplensparitycheck's reader)
cat > "$TMP/entries.py" <<'PY'
import re, sys
s = re.sub( r'<!--.*?-->', '', open( sys.argv[ 1 ], encoding = "utf-8", errors = "replace" ).read(), flags = re.S )
m = re.search( r'<sigs\b[^>]*>(.*?)</sigs>', s, re.S )
if not m: sys.exit( 3 )
out = []
for i, d in enumerate( re.finditer( r'<(d|t) ([^>]*)>', m.group( 1 ) ) ):
    a = d.group( 2 )
    g = lambda k: ( re.search( r'\b' + k + r'="([^"]*)"', a ) or [ None, "" ] )[ 1 ]
    r = g( "r" )
    out.append( ( ( int( r ), i ) if r.isdigit() else ( 10**9, i ), "%s %s:%s:%s" % ( r, g( "p" ), g( "l" ), g( "n" ) or g( "sym" ) ) ) )
out.sort()
print( "\n".join( x[ 1 ] for x in out ) )
PY
cand(){ "$BIN" "$FX" --for="$TASK" --format=candidates --top-k=50 "$CC" "$@" 2>/dev/null; }
pos(){ grep -nxF -- "$2" "$1" | head -1 | cut -d: -f1; }   # 1-based row of id $2 in ids file $1, empty when absent

# ── (A) refusals ───────────────────────────────────────────────────────────────────────────────────────────────────────────────
"$BIN" "$FX" --given="$SITE" "$CC" > "$TMP/a1.out" 2> "$TMP/a1.err"; rc=$?
if [ "$rc" -ne 0 ] && grep -q -- "--given" "$TMP/a1.err"; then ok "(A1) --given without --for refuses (rc=$rc) and names the flag"
else no "(A1) --given without --for: rc=$rc, stderr: $( head -c 200 "$TMP/a1.err" )"; fi
"$BIN" "$FX" --for="$TASK" --given= "$CC" > "$TMP/a2.out" 2> "$TMP/a2.err"; rc=$?
if [ "$rc" -ne 0 ] && grep -q -- "--given" "$TMP/a2.err"; then ok "(A2) an empty --given= refuses (rc=$rc)"
else no "(A2) an empty --given=: rc=$rc, stderr: $( head -c 200 "$TMP/a2.err" )"; fi

# ── (B) a resolved site reranks the answer around it ───────────────────────────────────────────────────────────────────────────
cand > "$TMP/plain.xml"; python3 "$TMP/names.py" "$TMP/plain.xml" > "$TMP/plain.ids"
cand --given="$SITE" > "$TMP/given.xml"; python3 "$TMP/names.py" "$TMP/given.xml" > "$TMP/given.ids"
p0="$( pos "$TMP/plain.ids" "$SITE" )"
if [ -n "$p0" ] && [ "$p0" -ne 1 ]; then ok "(B0) premise: without --given the site is row $p0, not row 1"
else no "(B0) premise: without --given the site is row '${p0:-absent}' — (B) would not measure a rerank"; fi
p1="$( pos "$TMP/given.ids" "$SITE" )"
if [ "${p1:-0}" = 1 ]; then ok "(B1) the given site leads the answer (r=1)"; else no "(B1) the given site is row '${p1:-absent}', not 1"; fi
pe="$( pos "$TMP/given.ids" "pkg/cache.py::LruCache::_evict_oldest" )"
if [ -n "$pe" ] && [ "$pe" -le 4 ]; then ok "(B2) the call-adjacent same-class sibling _evict_oldest is row $pe (within 3 under the site)"
else no "(B2) _evict_oldest is row '${pe:-absent}', not within the first 3 rows under the site"; fi
pr="$( pos "$TMP/given.ids" "reset_counters" )"
if [ -n "$pr" ] && [ "$pr" -gt 6 ]; then ok "(B3) the unrelated reset_counters (another file, no shared words or edges) is row $pr, below the first 5 under the site"
else no "(B3) reset_counters is row '${pr:-absent}' — an unrelated row reached the head"; fi
if [ -s "$TMP/given.ids" ] && cmp -s <( sort "$TMP/given.ids" ) <( sort "$TMP/plain.ids" ); then
    ok "(B4) the same rows as plain --for, reordered ($( wc -l < "$TMP/given.ids" | tr -d ' ' ) rows)"
else no "(B4) --given changed WHICH rows the answer lists, not only their order"; fi
"$BIN" "$FX" --for="$TASK" --given="$SITE" "$CC" > "$TMP/bundle.xml" 2>/dev/null
if grep -q "given: 1 site" "$TMP/bundle.xml"; then ok "(B5) the default answer discloses the rerank: $( grep -o 'given: 1 site[^]]*' "$TMP/bundle.xml" | head -1 | cut -c1-120 )"
else no "(B5) the default answer carries no 'given: 1 site' disclosure"; fi

# ── (C) an unresolved SYM is disclosed and changes nothing else ────────────────────────────────────────────────────────────────
cand --given="NoSuchSymbolAnywhere" > "$TMP/unres.xml"; python3 "$TMP/names.py" "$TMP/unres.xml" > "$TMP/unres.ids"
if [ -s "$TMP/unres.ids" ] && cmp -s "$TMP/unres.ids" "$TMP/plain.ids"; then ok "(C1) an unresolved SYM leaves the ranking exactly as plain --for"
else no "(C1) an unresolved SYM moved the ranking: $( diff "$TMP/plain.ids" "$TMP/unres.ids" | grep -m2 '^[<>]' | tr '\n' ' ' )"; fi
"$BIN" "$FX" --for="$TASK" --given="NoSuchSymbolAnywhere" "$CC" > "$TMP/unres_bundle.xml" 2>/dev/null
if grep -q "NoSuchSymbolAnywhere" "$TMP/unres_bundle.xml" && grep -q "no definition" "$TMP/unres_bundle.xml"; then
    ok "(C2) the answer names the unresolved SYM: $( grep -o 'given: [^]]*' "$TMP/unres_bundle.xml" | head -1 | cut -c1-120 )"
else no "(C2) the unresolved SYM is not disclosed in the answer"; fi

# ── (E) every definition in the ONE file the selector names (overload stubs + implementation) is one site, not an ambiguity ──
# Measured red before the fix: 8 of 2,504 study queries (langgraph RunsClient::stream, numpy percentile, ...) spelled file:name or
# path::Class::method exactly and were refused as "too ambiguous - spell it path::Name", the spelling they already used.
cand --given="pkg/loader.py:load" > "$TMP/ovl.xml"
first="$( grep -o '<cand r="1" [^>]*>' "$TMP/ovl.xml" )"
if printf '%s' "$first" | grep -q 'n="load"' && printf '%s' "$first" | grep -q 'p="pkg/loader.py"' && printf '%s' "$first" | grep -q 'l="24"'; then
    ok "(E1) six definitions of load in one file: the implementation (the longest, line 24) leads"
else no "(E1) row 1 is not the implementation of load at pkg/loader.py:24: ${first:-no row 1}"; fi
"$BIN" "$FX" --for="$TASK" --given="pkg/loader.py:load" "$CC" > "$TMP/ovl_bundle.xml" 2>/dev/null
if grep -q "given: 1 site" "$TMP/ovl_bundle.xml" && grep -q "6 definitions in one file" "$TMP/ovl_bundle.xml" && ! grep -q "too ambiguous" "$TMP/ovl_bundle.xml"; then
    ok "(E2) the answer says which of the 6 definitions it used: $( grep -o 'given: [^]]*one file[^]]*' "$TMP/ovl_bundle.xml" | head -1 | cut -c1-120 )"
else no "(E2) no '6 definitions in one file' disclosure (or still refused): $( grep -o 'given: [^]]*' "$TMP/ovl_bundle.xml" | tr '\n' ' ' | cut -c1-200 )"; fi

# ── (D) determinism ────────────────────────────────────────────────────────────────────────────────────────────────────────────
cand --given="$SITE" > "$TMP/given2.xml"
"$BIN" "$FX" --for="$TASK" --given="$SITE" "$CC" > "$TMP/bundle2.xml" 2>/dev/null
if [ -s "$TMP/given.xml" ] && cmp -s "$TMP/given.xml" "$TMP/given2.xml" && cmp -s "$TMP/bundle.xml" "$TMP/bundle2.xml"; then
    ok "(D) the same call twice is byte-identical (candidates and bundle)"
else no "(D) two identical --given calls differ (or answered nothing)"; fi

# ── (G) a comma list ───────────────────────────────────────────────────────────────────────────────────────────────────────────
cand --given="$SITE,handle_request" > "$TMP/two.xml"; python3 "$TMP/names.py" "$TMP/two.xml" > "$TMP/two.ids"
if [ "$( sed -n 1p "$TMP/two.ids" )" = "$SITE" ] && [ "$( sed -n 2p "$TMP/two.ids" )" = "handle_request" ]; then ok "(G) two sites lead, in the order given"
else no "(G) a comma list: rows 1-2 are '$( head -2 "$TMP/two.ids" | tr '\n' ' ' )'"; fi

# ── (M) MCP `for` with `given` ─────────────────────────────────────────────────────────────────────────────────────────────────
cat > "$TMP/mcp.py" <<'PY'
import json, subprocess, sys
binp, corpus, task, site, out = sys.argv[ 1:6 ]
reqs = [ { "path": corpus, "task": task, "given": site }, { "path": corpus, "task": task, "given": "" } ]
lines = [ json.dumps( { "jsonrpc": "2.0", "id": n, "method": "tools/call", "params": { "name": "for", "arguments": a } } ) for n, a in enumerate( reqs, 1 ) ]
p = subprocess.run( [ binp, "--mcp" ], input = "\n".join( lines ) + "\n", capture_output = True, text = True )
byId = {}
for ln in p.stdout.splitlines():
    try: d = json.loads( ln )
    except Exception: continue
    if d.get( "id" ) is not None: byId[ d[ "id" ] ] = d
r1 = byId.get( 1, {} ).get( "result", {} ).get( "content" ) or [ {} ]
open( out + ".text", "w", encoding = "utf-8" ).write( r1[ 0 ].get( "text", "" ) )
e2 = byId.get( 2, {} ).get( "error", {} )
open( out + ".empty", "w" ).write( str( e2.get( "code", "" ) ) )
PY
python3 "$TMP/mcp.py" "$BIN" "$FX" "$TASK" "$SITE" "$TMP/m"
"$BIN" "$FX" --for="$TASK" --given="$SITE" --page-bytes=0 "$CC" > "$TMP/c_page0.xml" 2>/dev/null
python3 "$TMP/entries.py" "$TMP/c_page0.xml" > "$TMP/cE"; python3 "$TMP/entries.py" "$TMP/m.text" > "$TMP/mE"
if [ -s "$TMP/cE" ] && cmp -s "$TMP/cE" "$TMP/mE"; then ok "(M1) MCP for given=: <sigs> rows in r= order == CLI --for --given ($( grep -c . "$TMP/cE" ) rows)"
else no "(M1) MCP for given= differs from the CLI: $( diff "$TMP/cE" "$TMP/mE" | grep -m2 '^[<>]' | tr '\n' ' ' )"; fi
if grep -q "given: 1 site" "$TMP/m.text"; then ok "(M2) the MCP answer carries the same disclosure"; else no "(M2) the MCP answer carries no 'given: 1 site' disclosure"; fi
if [ "$( cat "$TMP/m.empty" )" = "-32602" ]; then ok "(M3) MCP given:\"\" refuses -32602"; else no "(M3) MCP given:\"\" answered '$( cat "$TMP/m.empty" )', not -32602"; fi

# ── (W) well-formed: the given note rides XML comments (the mention note, the full legend's per-call header), so its own prose may
# hold no "--" — "the --for order" once made the DEFAULT --for --given answer fail xmllint while every arm above read rows ──────────
for legend in compact full; do
  "$BIN" "$FX" --for="$TASK" --given="$SITE" --legend=$legend "$CC" > "$TMP/w_$legend.xml" 2>/dev/null
  if [ -s "$TMP/w_$legend.xml" ] && grep -q "given: 1 site" "$TMP/w_$legend.xml" && xmllint --noout "$TMP/w_$legend.xml" 2>/dev/null; then
    ok "(W) --for --given --legend=$legend: well-formed, and the given note is in it"
  else no "(W) --for --given --legend=$legend: $( xmllint --noout "$TMP/w_$legend.xml" 2>&1 | head -1 | head -c 200 )"; fi
done

# ── (R) routing: an agent reaches --given only if a surface it reads says WHEN — after it confirms a site of the change. The flag
# table lists --given under --for's "Shaped by", the MCP schema names the argument; neither said when (fn074 two-step, 2026-12-17:
# LocBench ranks 2-10 improve only from a confirmed anchor). Each surface must carry the step; the skills are read from the tree. ──
if "$BIN" --help=--for 2>/dev/null | tr -s ' \n' ' ' | grep -q 'NEXT STEP: once you confirm a row is a site of the change, the same call with --given=SYM'; then
  ok "(R1) --help=--for names the next step (confirm a site, then --given=SYM)"
else no "(R1) --help=--for does not name the confirm-then---given step"; fi
cat > "$TMP/route.py" <<'PY'
import json, subprocess, sys
binp, root = sys.argv[1], sys.argv[2]
msgs = [ { "jsonrpc": "2.0", "id": 1, "method": "initialize", "params": { "protocolVersion": "2025-11-25", "capabilities": {}, "clientInfo": { "name": "g", "version": "0" } } },
         { "jsonrpc": "2.0", "method": "notifications/initialized" }, { "jsonrpc": "2.0", "id": 2, "method": "tools/list" } ]
p = subprocess.run( [ binp, root, "--mcp" ], input = "".join( json.dumps( m ) + "\n" for m in msgs ), capture_output = True, text = True, timeout = 120 )
by = {}
for l in p.stdout.splitlines():
    if l.strip().startswith( "{" ):
        d = json.loads( l )
        if d.get( "id" ) is not None: by[ d[ "id" ] ] = d
ins = by.get( 1, {} ).get( "result", {} ).get( "instructions", "" )
tools = { t[ "name" ]: t for t in by.get( 2, {} ).get( "result", {} ).get( "tools", [] ) }
print( "instr", int( "once you confirm a site, ask again with given set to it" in ins ), len( ins.encode() ) )
for name in ( "for", "explore" ):
    d = tools.get( name, {} ).get( "inputSchema", {} ).get( "properties", {} ).get( "given", {} ).get( "description", "" )
    print( name, int( "you confirmed" in d ) )
PY
python3 "$TMP/route.py" "$BIN" "$FX" > "$TMP/route.out" 2>&1
if grep -q '^instr 1 ' "$TMP/route.out"; then ok "(R2) MCP initialize instructions carry the confirm-then-given step ($( awk '/^instr/ { print $3 }' "$TMP/route.out" ) B)"
else no "(R2) MCP instructions lack the confirm-then-given step: $( head -c 200 "$TMP/route.out" )"; fi
if grep -q '^for 1$' "$TMP/route.out" && grep -q '^explore 1$' "$TMP/route.out"; then ok "(R3) MCP for and explore describe given as a site the agent confirmed"
else no "(R3) MCP given description does not say 'you confirmed': $( tr '\n' ' ' < "$TMP/route.out" | head -c 200 )"; fi
nskill=0
for s in ripwire-orient ripwire-navigate ripwire-router ripwire-find-bug; do
  if grep -q -- '--given' "$ROOT/skills/$s/SKILL.md"; then nskill=$(( nskill + 1 )); else no "(R4) skills/$s/SKILL.md does not name --given"; fi
done
[ "$nskill" -eq 4 ] && ok "(R4) orient, navigate, router and find-bug each name the two-step (--for, then --given)"

if [ "$fail" -ne 0 ]; then echo "FAILURES ABOVE"; exit 1; fi
echo "forgivencheck: all arms PASS"
