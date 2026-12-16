#!/usr/bin/env bash
# minifiedneutralcheck.sh — the minified-line prune must not re-rank --for (MINIFIED-NEUTRAL, owner 12-08: option B, the
# statistics-neutral prune).
# The prune (ingest_parsepool.h pruneMinifiedLineFacts) drops the nested defs on a minified line from the index, the graph and
# every answer. On vllm those defs (swagger-ui-bundle.js, 6,757 of them) held 98 % of the indexed definition length, so dropping
# them moved BM25's avgdl from 4,322 to 92, switched length normalisation back on and moved KVCacheManager.allocate_slots off
# page 1. Now each file that drops defs carries their count, summed length and per-subtoken document frequency (model.h
# PrunedLexStats, built by lexindex.h FileDefLexStats::prunedStats), and lexical.h tallyPrunedLex puts them back into N, avgdl
# and df: every kept unit is scored exactly as it was with the defs indexed.
#
# Fixture (generated here, never committed): core/kv_cache_manager.py, one long method that answers the query
# (KVCacheManager.allocate_slots), core/utils.py, short near-miss helpers, and static/kv-cache-allocation-bundle.js, ONE packed line
# whose IIFE nests 400 functions (a .min.js is never crawled, so the name says bundle only). Each nested def's doc field is the line up to it, so the 400 defs carry a huge summed length;
# the line names "kv cache block" once at its start (so every nested def's doc holds those three), and the file's basename
# carries "kv", "cache" and "allocation" — "allocation" is in no def's text, so only the carried path df (every dropped def
# carries its file's basename) puts it in the bundle's 400 documents: the path-row mutant moves its idf.
#   N  premise: the default run drops >= 400 defs (`[mem] minified files=1`), and RIPWIRE_TEST_MINIFIED_DROPS=keep (the rule
#      lists but drops nothing: the index as it was before the prune) lists the same count.
#   K  neutral: on the query "where is the KV cache block allocation", every scored row outside the bundle that both runs dump has
#      the same lexical score (RIPWIRE_ROW_FEATURES: name, file, line, lex) with the defs dropped as with them kept, no row outside
#      the bundle is dumped only with them kept (the dump is page-bounded: with the defs kept, the bundle's own rows take page
#      slots, so a weak row can be dumped only with them dropped; those are counted and named, not compared), and the three expected
#      targets hold the same place among the printed rows outside the bundle (the kept defs' own rows can sit on the page too,
#      so the absolute position counts them). Counts the rows it compared and FAILS on zero or on a target missing from page 1.
#      Red on 8edb6669b (the prune without the carried statistics) and on each mutant that drops the carried length, count,
#      df or path rows.
#   U  premise: the bundle's statistics matter here — the same tree without the bundle ranks those rows differently. Without
#      it K could pass on a fixture where nothing depends on the statistics.
#   C  cold == warm: the cold answer and row features equal two warm runs' (the blob, then the warm snapshot), byte for byte.
#   X  exact: the cold blob equals, byte for byte (the header's wall-clock stamp and the trailer digest aside), the blob of a run
#      with RIPWIRE_TEST_DEF_LEX_SPANS=1, which sends every dropped def through buildDefLexStats's own spans: the interval count
#      of prunedStats is the per-def union it replaces.
#   S  seam isolation: a normal run after a RIPWIRE_TEST_MINIFIED_DROPS=keep run in the same cache dir answers as the cold prune
#      (the keep blob, and the warm snapshot named after it, carry their own name and are never served to it).
#
# Usage: RIPWIRE_BIN=build/ripwire bash test/minifiedneutralcheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ fail=1; printf '  FAIL  %s\n' "$*"; }

if ! "$BIN" --version 2>/dev/null | grep -q '^ripwire '; then
    echo "  FAIL  $BIN does not run"; echo "FAIL minifiedneutralcheck"; exit 1
fi

DEPTH=400
QUERY='where is the KV cache block allocation'
mkdir -p "$TMP/with" "$TMP/without"
python3 - "$TMP" "$DEPTH" <<'EOF'
import os, sys
t, depth = sys.argv[1], int(sys.argv[2])
for tree in ('with', 'without'):
    d = os.path.join(t, tree, 'core')
    os.makedirs(d, exist_ok=True)
    body = []
    for i in range(60):
        body.append('        # step %d: walk the free list and hand one block to the request when the pool has room' % i)
        body.append('        blocks_needed_%d = self.pool.free_count() - %d' % (i, i))
    with open(os.path.join(d, 'kv_cache_manager.py'), 'w') as f:
        f.write('class KVCacheManager:\n    def allocate_slots(self, request, num_tokens):\n')
        f.write('        """Allocate KV cache blocks for a request: the block allocation the scheduler asks for."""\n')
        f.write('\n'.join(body) + '\n        return blocks_needed_0\n\n')
    helpers = [('kv_cache_dtype', 'kv cache dtype string'), ('cache_hit_rate', 'cache hit rate of the prefix cache'),
               ('block_hash', 'hash of one block of tokens'), ('kv_cache_spec', 'the kv cache spec of a layer'),
               ('free_cache', 'drop the cache'), ('block_size_of', 'block size of the kv cache'),
               ('cache_config', 'where the cache config lives'), ('kv_layout', 'kv layout name')]
    with open(os.path.join(d, 'utils.py'), 'w') as f:
        for n, doc in helpers:
            f.write('def %s(x):\n    """%s"""\n    return x\n\n' % (n, doc))
# the bundle: one packed line, an IIFE nesting `depth` functions (every one a nested def on a minified line)
os.makedirs(os.path.join(t, 'with', 'static'), exist_ok=True)
line = '!function(){var kvCacheBlockTable={};' + ''.join('function q%d(e,t){var n%d=e.x%d+t.y%d;' % (i, i, i % 31, i % 29) for i in range(depth)) \
     + '}' * depth + 'return kvCacheBlockTable}();\n'
open(os.path.join(t, 'with', 'static', 'kv-cache-allocation-bundle.js'), 'w').write(line)
EOF

# run TREE LABEL CACHE [env...]: --for QUERY with row features -> $TMP/LABEL.{out,err,tsv}; the cache dir is kept (warm runs)
run(){
    local tree=$1 label=$2 cache=$3; shift 3
    mkdir -p "$TMP/$cache"
    ( cd "$TMP/$tree" && env TMPDIR="$TMP/$cache" RIPWIRE_HOME="$TMP/$cache.home" RIPWIRE_STATS=1 RIPWIRE_ROW_FEATURES="$TMP/$label.tsv" "$@" \
        "$BIN" . --for="$QUERY" >"$TMP/$label.out" 2>"$TMP/$label.err" )
    return 0
}
blobOf(){ find "$TMP/$1" -name 'ripwire-????????????????-c*p*.bin' -type f | head -1; }
field(){ grep -E "$1" "$2" | head -1 | grep -oE "(^| )$3=[0-9.]+" | head -1 | cut -d= -f2; }
# The rows outside the bundle, two ways (columns by header name). `rows`: every scored row (printed or not) as name, scope, file,
# line and lexical score, sorted — the BM25 numbers. `ranks`: each printed row's place among the printed rows outside the
# bundle, in page order — the bundle's own rows sit on the page only while its defs are indexed, so the page position a kept
# row holds counts them, and its place among the rest does not.
ROWS="$TMP/rows.py"
cat >"$ROWS" <<'EOF'
import sys
mode, path = sys.argv[1], sys.argv[2]
try: lines = open(path).read().split('\n')
except OSError: print('MISSING'); sys.exit(0)
head, rows = None, []
for ln in lines:
    if ln.startswith('task\t'): head = ln.split('\t'); continue
    if not ln or ln.startswith('#') or head is None: continue
    c = dict(zip(head, ln.split('\t')))
    if 'bundle' not in c.get('file', ''): rows.append(c)
if mode == 'join':   # K: keep-path vs prune-path rows by (name, scope, file, line): same / differ / keep-only / prune-only
    other = {}
    for ln in open(sys.argv[3]).read().split('\n'):
        if ln.startswith('task\t'): oh = ln.split('\t'); continue
        if not ln or ln.startswith('#'): continue
        c = dict(zip(oh, ln.split('\t')))
        if 'bundle' not in c.get('file', ''): other[tuple(c.get(k, '?') for k in ('name', 'scope', 'file', 'line'))] = c.get('lex', '?')
    mine = {tuple(c.get(k, '?') for k in ('name', 'scope', 'file', 'line')): c.get('lex', '?') for c in rows}
    same = sum(1 for k in mine if k in other and mine[k] == other[k])
    diff = ['%s %s->%s' % (k[0], mine[k], other[k]) for k in sorted(mine) if k in other and mine[k] != other[k]]
    konly = [k[0] for k in sorted(mine) if k not in other]
    ponly = [k[0] for k in sorted(other) if k not in mine]
    print('%d\t%d\t%d\t%d\t%s' % (same, len(diff), len(konly), len(ponly), '; '.join(diff[:4] + ['kept-only ' + n for n in konly[:4]] + ['dropped-only ' + n for n in ponly[:4]])))
    sys.exit(0)
if mode == 'rows':
    for r in sorted('\t'.join(c.get(k, '?') for k in ('name', 'scope', 'file', 'line', 'lex')) for c in rows): print(r)
else:
    printed = sorted((int(c['ans_pos']), c['name']) for c in rows if c.get('ans_pos', '').isdigit() and int(c['ans_pos']) > 0)
    for place, (pos, name) in enumerate(printed, 1): print('%d\t%s' % (place, name))
EOF
rowsOf(){ python3 "$ROWS" rows "$TMP/$1.tsv"; }
ranksOf(){ python3 "$ROWS" ranks "$TMP/$1.tsv"; }
TARGETS='KVCacheManager.allocate_slots block_size_of kv_cache_spec'
targetRanks(){ local t; for t in $TARGETS; do ranksOf "$1" | awk -F'\t' -v t="$t" '$2 == t { printf "%s=%s ", t, $1 }'; done; }

run with prune c-prune
run with keep c-keep RIPWIRE_TEST_MINIFIED_DROPS=keep
run without without c-without

# ---- N ----
pdefs="$( field '^\[mem\] minified ' "$TMP/prune.err" defs_dropped )"; pfiles="$( field '^\[mem\] minified ' "$TMP/prune.err" files )"
klisted="$( grep -c '^\[minified-drop\] ' "$TMP/keep.err" )"
if [ "${pfiles:-0}" = 1 ] && [ "${pdefs:-0}" -ge "$DEPTH" ] && [ "$klisted" = "$pdefs" ]; then
    ok "N: the bundle's line drops $pdefs nested defs; the keep seam lists the same $klisted and indexes them"
else
    no "N: premise: \`[mem] minified\` files='$pfiles' defs_dropped='$pdefs' (want 1 and >= $DEPTH); keep seam listed $klisted"
fi

# ---- K ----
for x in prune keep without; do rowsOf "$x" >"$TMP/$x.rows"; ranksOf "$x" >"$TMP/$x.ranks"; done
nrows="$( grep -vc '^MISSING' "$TMP/prune.rows" )"; tP="$( targetRanks prune )"; tK="$( targetRanks keep )"
nt="$( printf '%s' "$tK" | wc -w | tr -d ' ' )"
if [ "$nrows" = 0 ] || [ "$nt" != 3 ]; then
    no "K: premise: $nrows scored rows outside the bundle with the defs dropped; targets printed with them kept: '$tK' (want 3)"
else
    IFS=$'\t' read -r jsame jdiff jkonly jponly jwhy < <( python3 "$ROWS" join "$TMP/keep.tsv" "$TMP/prune.tsv" )
    if [ "${jsame:-0}" -ge 8 ] && [ "$jdiff" = 0 ] && [ "$jkonly" = 0 ] && [ "$tP" = "$tK" ]; then
        ok "K: all $jsame scored rows outside the bundle that both runs dump keep their lexical score with the $pdefs defs dropped, none is dumped only with them kept ($jponly only with them dropped: ${jwhy:-none}), and the targets keep their place ($tK)"
    else
        no "K: dropped vs kept: targets '$tP' vs '$tK'; $jsame rows equal (want >= 8), $jdiff differ, $jkonly dumped only with the defs kept: $jwhy"
    fi
fi

# ---- U ----
if [ ! -s "$TMP/without.rows" ] || grep -q '^MISSING' "$TMP/without.rows"; then
    no "U: premise: the tree without the bundle ranked no rows"
elif cmp -s "$TMP/without.rows" "$TMP/keep.rows" && cmp -s "$TMP/without.ranks" "$TMP/keep.ranks"; then
    no "U: premise: the bundle's statistics move nothing here (the tree without it ranks identically) — K proves nothing"
else
    ok "U: without the bundle $( diff "$TMP/keep.rows" "$TMP/without.rows" | grep -c '^>' ) rows score differently (targets $( targetRanks without )): its statistics matter"
fi

# ---- C ----
run with warm1 c-prune
run with warm2 c-prune
crow="$( grep -c . "$TMP/prune.tsv" 2>/dev/null )"
if [ "${crow:-0}" -le 2 ]; then
    no "C: premise: the cold run wrote ${crow:-0} row-feature lines"
elif cmp -s "$TMP/prune.out" "$TMP/warm1.out" && cmp -s "$TMP/prune.out" "$TMP/warm2.out" && cmp -s "$TMP/prune.tsv" "$TMP/warm1.tsv" && cmp -s "$TMP/prune.tsv" "$TMP/warm2.tsv"; then
    ok "C: the cold answer ($( wc -c <"$TMP/prune.out" | tr -d ' ' ) B) and its $crow row-feature lines equal both warm runs'"
else
    no "C: cold vs warm: answer $( cmp -s "$TMP/prune.out" "$TMP/warm1.out" && echo same || echo differs )/$( cmp -s "$TMP/prune.out" "$TMP/warm2.out" && echo same || echo differs ), features $( cmp -s "$TMP/prune.tsv" "$TMP/warm1.tsv" && echo same || echo differs )/$( cmp -s "$TMP/prune.tsv" "$TMP/warm2.tsv" && echo same || echo differs )"
fi

# ---- X ----
run with spans c-spans RIPWIRE_TEST_DEF_LEX_SPANS=1
sdefs="$( field '^\[mem\] minified ' "$TMP/spans.err" defs_dropped )"
same="$( python3 - "$( blobOf c-prune )" "$( blobOf c-spans )" <<'EOF'
import os, sys
if not all(p and os.path.isfile(p) for p in sys.argv[1:3]):
    print('missing'); sys.exit(0)
a = bytearray(open(sys.argv[1], 'rb').read()); b = bytearray(open(sys.argv[2], 'rb').read())
for x in (a, b):
    x[13:21] = bytes(8)          # header: the legacy wall-clock write stamp
    x[-8:] = bytes(8)            # trailer: the digest over header + table
print('same %d' % len(a) if a == b else 'differ %d %d' % (len(a), len(b)))
EOF
)"
if [ "${sdefs:-0}" -lt "$DEPTH" ]; then
    no "X: premise: the spans run dropped '${sdefs}' defs (want >= $DEPTH)"
elif [ "${same%% *}" = same ]; then
    ok "X: the blob (${same#same } B) is byte-identical to the per-def span walk's ($sdefs dropped defs)"
else
    no "X: interval count vs per-def spans: blob $same"
fi

# ---- S ----
# The keep seam's blob indexes the defs the per-line rule drops, so it must never serve a normal run: a keep run first, then
# a normal run in the SAME cache dir (after the racy window, so a shared blob would be served) must answer as the cold prune.
run with seamkeep c-seam RIPWIRE_TEST_MINIFIED_DROPS=keep
sleep 2
run with seamnorm c-seam
if cmp -s "$TMP/prune.out" "$TMP/seamkeep.out" && cmp -s "$TMP/prune.tsv" "$TMP/seamkeep.tsv"; then
    no "S: premise: the keep seam answers as the prune does — S could not tell the two blobs apart"
elif [ -s "$TMP/prune.out" ] && cmp -s "$TMP/prune.out" "$TMP/seamnorm.out" && cmp -s "$TMP/prune.tsv" "$TMP/seamnorm.tsv"; then
    ok "S: a normal run after a keep-seam run in one cache dir answers as the cold prune ($( wc -c <"$TMP/seamnorm.out" | tr -d ' ' ) B, row features equal)"
else
    no "S: a normal run after a keep-seam run: answer $( cmp -s "$TMP/prune.out" "$TMP/seamnorm.out" && echo same || echo differs ), features $( cmp -s "$TMP/prune.tsv" "$TMP/seamnorm.tsv" && echo same || echo differs ) vs the cold prune — served the keep blob"
fi

if [ "$fail" = 0 ]; then echo "PASS minifiedneutralcheck"; else echo "FAIL minifiedneutralcheck"; exit 1; fi
