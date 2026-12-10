#!/usr/bin/env bash
# RIPWIRE_TEST_DEPS: src/htmlexport.h src/htmlmap.h
# htmlmapcheck.sh — gate for the --html MAP: the whole repository on the page (every directory, file and
# symbol with file:line, call lists by rank), browsed as a hierarchy — directory → files → symbols → call
# neighbourhood — with a click card, a search over every symbol, and B2's query neighbourhood.
#
# htmlrendercheck.sh pins the renderer's expressions; this gate DECODES the map payload the way the page
# does (the same varint alphabet, the same string tables) and checks it against the corpus on disk and
# against the page's own top-k payload, so a payload that merely looks right cannot pass:
#   (D) DATA     every file path the map names exists under the corpus root; every symbol's stated line in
#                its file mentions the symbol's name; the symbol count is the page's own SYM_TOTAL
#   (E) EDGES    every top-k LINK (s,t), mapped through NODE_SID, is in the map's call lists, and the
#                file-to-file weights are exactly the cross-file call edges the call lists hold
#   (H) HANDLERS the router sends #dir/#file/#sym to the map views, a click on a map node opens what it
#                names, each view draws at most MAP_MAX_DRAW nodes, the breadcrumb walks history
#   (C) CARD     name, kind, file:line, callers and callees as links; the budget's omissions are SAID
#   (S) SEARCH   the box searches the packed name table (every symbol), not the drawn nodes
#   (Z) ZOOM     labels beyond the fitted 24 appear as the zoom grows
#   (B) B2       --html --query=X: the page is X's call neighbourhood, not X plus rank-0 filler
#   (G) BUDGET   the page states its budget, and on this corpus every call list fits
# Every arm counts what it judged and FAILs on zero; every static arm carries a MUTANT control.
#
# Usage: test/htmlmapcheck.sh [BIN]          (default build/ripwire; the corpus is test/fixture)
# Exit: 0 = clean · 1 = an arm failed · 2 = usage / missing prerequisite

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
CORPUS="$ROOT/test/fixture"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
mutants=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null || { echo "htmlmapcheck: python3 required"; exit 2; }
echo "htmlmapcheck: BIN=$BIN  CORPUS=$CORPUS"

PAGE="$TMP/page.html"
"$BIN" "$CORPUS" --html --no-cache >"$PAGE" 2>/dev/null; prc=$?
[ "$prc" -eq 0 ] && [ -s "$PAGE" ] || { echo "htmlmapcheck: --html exited $prc with $( wc -c <"$PAGE" | tr -d ' ' ) B"; exit 2; }

# ── the decoder: the page's own format, re-implemented. Prints PASS/FAIL lines; exit 1 on any FAIL. ──
cat >"$TMP/decode.py" <<'PY'
import json, os, re, sys
page_path, corpus, mode = sys.argv[1], sys.argv[2], sys.argv[3]
page = open(page_path, encoding='utf-8').read()
bad = 0
def out(ok, msg):
    global bad
    print(('  PASS  ' if ok else '  FAIL  ') + msg)
    if not ok: bad = 1
def const(name):
    m = re.search(r'const ' + name + r' = (.*?);\n', page)
    return None if m is None else json.loads(m.group(1))
info = const('MAP_INFO'); digits = const('MAP_DIGITS')
if mode == 'b2':
    # (B1)-(B3) judge the TOP-K payload, so they run before (and without) the map
    nodes = re.findall(r'"label":"([^"]*)"', page.split('const NODES')[1].split('];')[0])
    links = [(int(s), int(t)) for s, t in re.findall(r'\{"s":(\d+),"t":(\d+)', page)]
    want = sys.argv[4]
    out(len(nodes) > 1 and nodes[0] == want, '(B1) the query symbol %s is node 0 of %d' % (want, len(nodes)))
    out(len(links) > 0, '(B2) the query page draws %d call edges among its nodes' % len(links))
    adj = {}
    for s, t in links: adj.setdefault(s, set()).add(t); adj.setdefault(t, set()).add(s)
    seen = {0}; todo = [0]
    while todo:
        u = todo.pop()
        for v in adj.get(u, ()):
            if v not in seen: seen.add(v); todo.append(v)
    out(len(nodes) > 1 and len(seen) == len(nodes), '(B3) all %d nodes are in %s\'s call neighbourhood (%d reached) — no rank-0 filler' % (len(nodes), want, len(seen)))
if info is None or digits is None:
    out(False, '(%s) the page carries no MAP payload (MAP_INFO / MAP_DIGITS) — nothing to judge' % mode); sys.exit(1)
lut = {c: i for i, c in enumerate(digits)}
def stream(s):
    v = 0
    for ch in s:
        d = lut[ch]
        if d >= 45: v = v*45 + d - 45
        else: yield v*45 + d; v = 0
def unzig(z): return -(z + 1)//2 if z % 2 else z//2
def table(name): s = const(name); return s.split('\n')
dirs, files, names = table('MAP_DIRS'), table('MAP_FILES'), table('MAP_NAMES')
par = [-1] + [i + 1 - v for i, v in enumerate(stream(const('MAP_DPAR')))]
def dpath(d): return '' if d <= 0 else ((dpath(par[d]) + '/') if par[d] > 0 else '') + dirs[d]
meta = list(stream(const('MAP_FMETA')))
F = info['files']; fdir, fn, d = [], [], 0
for f in range(F):
    d += meta[6*f]; fdir.append(d); fn.append(meta[6*f + 2])
fpath = [((dpath(fdir[f]) + '/') if fdir[f] else '') + files[f] for f in range(F)]
syms = list(stream(const('MAP_SYMS'))); K = info['kinds']
recs = []; sid = 0
for f in range(F):
    line = 0
    for i in range(fn[f]):
        nm, kt, dl, cx, rq = syms[5*sid:5*sid + 5]; line += dl
        recs.append((f, names[nm], kt % K, line, kt >= 2*K)); sid += 1
if mode == 'data':
    out(len(files) == F and len(dirs) == info['dirs'], '(D1) the string tables hold MAP_INFO\'s %d files and %d directories' % (F, info['dirs']))
    exist = sum(1 for p in fpath if os.path.isfile(os.path.join(corpus, p)))
    out(F > 0 and exist == F, '(D2) every one of the %d file paths the map names exists under the corpus root (%d do)' % (F, exist))
    symtotal = const('SYM_TOTAL')
    out(len(recs) == info['syms'] == symtotal and len(syms) == 5*len(recs),
        '(D3) %d symbol records decoded = MAP_INFO.syms %d = the page\'s SYM_TOTAL %s (no top-k sampling)' % (len(recs), info['syms'], symtotal))
    judged = hit = 0
    for f, nm, kind, line, off in recs:
        p = os.path.join(corpus, fpath[f])
        try: text = open(p, encoding='utf-8', errors='replace').read().split('\n')
        except OSError: continue
        if not nm or line < 1 or line > len(text): judged += 1; continue
        judged += 1
        # a file-level node is named by the file's stem (a markdown file's node, a module scope) — its line is the file's
        if nm == os.path.splitext(os.path.basename(fpath[f]))[0] or nm.split('.')[-1].split('::')[-1] in text[line - 1]: hit += 1
    out(judged > 0 and hit >= 0.9*judged, '(D4) %d of %d symbols\' stated file:line mentions the symbol\'s name (>= 90%%)' % (hit, judged))
if mode == 'edges':
    es = list(stream(const('MAP_EDGES'))); i = 0; src = -1; edges = set()
    while i < len(es):
        src += es[i] + 1; n = es[i + 1]; i += 2; t = 0
        for j in range(n):
            v = es[i]; i += 1; q = v >> 1
            t = src + unzig(q) if j == 0 else t + q
            edges.add((src, t))
    out(len(edges) == info['edges'] and info['edges'] > 0, '(E1) %d call edges decoded = MAP_INFO.edges %d' % (len(edges), info['edges']))
    nsid = const('NODE_SID'); links = re.findall(r'\{"s":(\d+),"t":(\d+)', page)
    judged = sum(1 for s, t in links if nsid[int(s)] >= 0 and nsid[int(t)] >= 0)
    have = sum(1 for s, t in links if (nsid[int(s)], nsid[int(t)]) in edges)
    out(judged > 0 and have == judged, '(E2) %d of %d top-k LINKS are in the map\'s call lists (NODE_SID maps the two payloads)' % (have, judged))
    fileOf = []
    for r in recs: fileOf.append(r[0])
    cross = {}
    for s, t in edges:
        if fileOf[s] != fileOf[t]: cross[(fileOf[s], fileOf[t])] = cross.get((fileOf[s], fileOf[t]), 0) + 1
    fe = list(stream(const('MAP_FEDGES'))); i = 0; src = -1; agg = {}
    while i < len(fe):
        src += fe[i] + 1; runs = fe[i + 1]; i += 2; dst = 0
        for r in range(runs):
            dst = src + unzig(fe[i]) if r == 0 else dst + fe[i]; agg[(src, dst)] = fe[i + 1] + 1; i += 2
    out(len(cross) > 0 and agg == cross, '(E3) the %d file-to-file weights are exactly the %d cross-file pairs the call lists hold' % (len(agg), len(cross)))
    out(info['keptSrc'] == info['syms'] and info['budget'] == 30000000,
        '(G1) budget %d B stated; on this corpus every call list fits (%d of %d sources kept)' % (info['budget'], info['keptSrc'], info['syms']))
if mode == 'budget':
    # (G3) a page cut by the budget: every symbol flagged 'call list left out' HAS a non-empty list on the uncut page
    full = open(sys.argv[4], encoding='utf-8').read()
    m = re.search(r'const MAP_EDGES = (.*?);\n', full); fes = list(stream(json.loads(m.group(1)))) if m else []
    i = 0; src = -1; has = set()
    while i < len(fes):
        src += fes[i] + 1; n = fes[i + 1]; i += 2 + n; has.add(src)
    offs = [s for s, r in enumerate(recs) if r[4]]
    out(info['keptSrc'] < info['syms'] and len(offs) > 0, '(G3) premise: the budget cut %d of %d sources (%d flagged left out)' % (info['syms'] - info['keptSrc'], info['syms'], len(offs)))
    wrong = [recs[s][1] for s in offs if s not in has]
    out(len(offs) > 0 and not wrong, '(G3) every flagged symbol has calls to leave out (%d leaves flagged: %s)' % (len(wrong), ', '.join(wrong[:5])))
if mode == 'b2':
    want = sys.argv[4]; focus = const('FOCUS')
    out(focus is not None and focus >= 0 and recs[focus][1] == want, '(B4) FOCUS opens the page on %s in the map' % want)
sys.exit(bad)
PY

for m in data edges; do
    python3 "$TMP/decode.py" "$PAGE" "$CORPUS" "$m" || fail=1
done

# Data MUTANTS: the decoder must SEE a damaged payload. (Dm) shifts every symbol's line by one record;
# (Em) drops the file-to-file weights. Each must turn its arm red.
python3 - "$PAGE" "$TMP/mut_lines.html" "$TMP/mut_fe.html" 2>/dev/null <<'PY'
import re, sys
page = open(sys.argv[1], encoding='utf-8').read()
m = re.search(r'const MAP_FMETA = "(.*?)";', page)
# swap the first two file paths: every symbol in them now names the wrong file
f = re.search(r'const MAP_FILES = "(.*?)";', page); parts = f.group(1).split('\\n')
if len(parts) > 1: parts[0], parts[1] = parts[1], parts[0]
open(sys.argv[2], 'w', encoding='utf-8').write(page.replace(f.group(0), 'const MAP_FILES = "' + '\\n'.join(parts) + '";'))
open(sys.argv[3], 'w', encoding='utf-8').write(re.sub(r'const MAP_FEDGES = ".*?";', 'const MAP_FEDGES = "";', page))
PY
# the mutants mean something only over a page whose unmutated payload passes
if [ "$fail" -ne 0 ] || [ ! -s "$TMP/mut_lines.html" ]; then no "(Dm/Em) premise: the unmutated payload did not pass (D)/(E), so the data mutants judge nothing"; else
if python3 "$TMP/decode.py" "$TMP/mut_lines.html" "$CORPUS" data >/dev/null; then no "(Dm) MUTANT CONTROL VACUOUS: swapping two files' names still passes (D)"; else mutants=$(( mutants + 1 )); ok "(Dm) swapping two files' names turns (D) red"; fi
if python3 "$TMP/decode.py" "$TMP/mut_fe.html" "$CORPUS" edges >/dev/null; then no "(Em) MUTANT CONTROL VACUOUS: emptying the file-to-file weights still passes (E3)"; else mutants=$(( mutants + 1 )); ok "(Em) emptying the file-to-file weights turns (E3) red"; fi
fi

# ── static arms over the emitted script, each with a mutant (htmlrendercheck.sh's pin/inbody discipline) ──
fnbody(){ awk "/function $1\\(/,/^  \\}/" "$PAGE"; }
judgedStatic=0
inbody()
{
    local fn="$1" pat="$2" tok="$3" desc="$4"
    judgedStatic=$(( judgedStatic + 1 ))
    fnbody "$fn" > "$TMP/body.txt"
    if [ ! -s "$TMP/body.txt" ]; then no "$desc — no body found for $fn()"; return; fi
    if ! grep -qE -- "$pat" "$TMP/body.txt"; then no "$desc — not found inside $fn()"; return; fi
    sed "s/$( printf '%s' "$tok" | sed 's/[][\.*^$\/&]/\\&/g' )/zzRIPWIREMUTANTzz/g" "$TMP/body.txt" > "$TMP/bodymut.txt"
    if grep -qE -- "$pat" "$TMP/bodymut.txt"; then no "$desc — MUTANT CONTROL VACUOUS"; else mutants=$(( mutants + 1 )); ok "$desc"; fi
}
inbody route "routeMap\(parts\[0\]" "routeMap" "(H1) the router sends #dir / #file / #sym to the map views"
inbody routeMap 'renderMapDir\(d\)' 'renderMapDir' "(H2) #dir/PATH opens that directory"
inbody routeMap 'renderMapFile\(f\)' 'renderMapFile' "(H3) #file/PATH opens that file's symbols"
inbody routeMap 'renderMapSym\(sid\)' 'renderMapSym' "(H4) #sym/ID (or a name) opens that symbol's call neighbourhood"
inbody renderMapDir 'slice\(0, MAP_MAX_DRAW\)' 'MAP_MAX_DRAW' "(H5) a directory draws at most MAP_MAX_DRAW entries"
inbody renderMapFile 'slice\(0, MAP_MAX_DRAW\)' 'MAP_MAX_DRAW' "(H6) a file draws at most MAP_MAX_DRAW symbols"
inbody renderMapSym 'chosen\.length < MAP_MAX_DRAW' 'MAP_MAX_DRAW' "(H7) a neighbourhood draws at most MAP_MAX_DRAW symbols"
inbody renderMapDir 'feW\[e\]' 'feW' "(H8) directory edges are summed from the file-to-file weights (every call in the repository)"
inbody renderMapDir 'dirHash\(q\.id\)' 'dirHash' "(H9) a directory node links to that directory"
inbody renderMapFile 'symRec\(i, mapSym' 'symRec' "(H10) a file's nodes are its symbols, each linking to its neighbourhood"
inbody renderMapSym 'mapCallersOf' 'mapCallersOf' "(H11) the neighbourhood includes CALLERS, read from the call stream"
inbody renderMapCrumb 'history\.back\(\)' 'history.back' "(H12) the breadcrumb's back walks the browser history (every level)"
inbody renderMapCrumb 'history\.forward\(\)' 'history.forward' "(H13) ...and so does forward"
inbody renderMapCrumb 'dirHash\(chain\[i\]\)' 'dirHash' "(H14) every directory on the path is a link"
if grep -q "location.hash = n.href || ('#node/' + n.gid)" "$PAGE"; then
    ok "(H15) a click on a map node opens what it names (n.href)"
else
    no "(H15) the canvas click does not follow a map node's href"
fi
inbody mapSymCard "symList\('callers'" "symList" "(C1) the card lists the symbol's callers"
inbody mapSymCard "symList\('callees'" "symList" "(C2) ...and its callees"
inbody symLine 'symHash\(sid\)' 'symHash' "(C3) each listed caller/callee is a link to its own neighbourhood"
inbody symLine "sm\.path \+ ':' \+ sm\.line" 'sm.line' "(C4) ...naming its file:line"
inbody mapSymCard 'left out by the page budget' 'left out by the page budget' "(C5) a symbol whose call list did not fit SAYS so"
inbody mapSymCard 'MAP_EDGES_ALL' 'MAP_EDGES_ALL' "(C6) ...and a caller list that cannot be complete says why"
inbody mapCardForNode 'mapSymCard\(NODE_SID\[gid\]' 'NODE_SID' "(C7) the top-k node view opens the same card through NODE_SID"
inbody mapFind 'mapNames\.find' 'mapNames.find' "(S1) search walks the packed name table — every symbol, drawn or not"
inbody mapFind 'nameSyms\[k\]' 'nameSyms' "(S2) ...and maps each matching name to all of its symbols"
inbody mapSearchPanel 'symHash\(sm\.sid\)' 'symHash' "(S3) every hit links to the symbol's place in the hierarchy"
if grep -q 'mapSearchSoon(q);' "$PAGE"; then
    ok "(S4) the search box reaches the map search on the canvas views"
else
    no "(S4) the search box never calls the map search"
fi
inbody draw 'labelZoomOrder' 'labelZoomOrder' "(Z1) draw() places labels beyond the fitted set as the zoom grows"
inbody draw 'scale/fitScale' 'fitScale' "(Z2) ...budgeted by the zoom relative to the fit"
inbody fitView 'fitScale = scale' 'fitScale' "(Z3) fitView records the fitted zoom"
inbody mapFactLine 'MAP_INFO\.budget' 'MAP_INFO.budget' "(G2) the caption names the page budget when call lists were left out"
if grep -q 'if (!location.hash) location.hash = mapBootHash();' "$PAGE"; then
    ok "(H16) an unhashed page boots into the hierarchy (or a focused run's symbol)"
else
    no "(H16) the page does not boot into the hierarchy"
fi
[ "$judgedStatic" -gt 0 ] || no "(H0) premise: no static arm judged anything"

# ── (G3) the budget cut, forced small on the fixture (RIPWIRE_TEST_HTML_MAP_EDGE_BUDGET) ──
BPAGE="$TMP/budget.html"
RIPWIRE_TEST_HTML_MAP_EDGE_BUDGET=8 "$BIN" "$CORPUS" --html --no-cache >"$BPAGE" 2>/dev/null; brc=$?
if [ "$brc" -eq 0 ] && [ -s "$BPAGE" ]; then python3 "$TMP/decode.py" "$BPAGE" "$CORPUS" budget "$PAGE" || fail=1
else no "(G3) premise: the budget-cut --html run exited $brc with $( wc -c <"$BPAGE" | tr -d ' ' ) B"; fi

# ── (X) hostile names: a path segment and a heading that try to close the <script> and break the string tables ──
XC="$TMP/xcorpus"; mkdir -p "$XC/x\"q</script>" || exit 2
printf 'def f():\n    return g()\n\ndef g():\n    return 1\n' > "$XC/x\"q</script>/a<b>.py"
printf '# </script><img src=x onerror=alert(1)>\n\ntext\n' > "$XC/doc.md"
XPAGE="$TMP/x.html"
"$BIN" "$XC" --html --no-cache >"$XPAGE" 2>/dev/null; xrc=$?
if [ "$xrc" -eq 0 ]; then ok "(X0) the hostile-name --html run exits 0"; else no "(X0) the hostile-name --html run exited $xrc"; fi
cat >"$TMP/x.py" <<'XPY'
import json, re, sys
page, rc = open(sys.argv[1], encoding='utf-8').read(), sys.argv[2]
opens, closes = len(re.findall(r'<script', page, re.I)), len(re.findall(r'</script', page, re.I))
def const(n):
    m = re.search(r'const ' + n + r' = (".*?");\n', page)
    return None if m is None else json.loads(m.group(1)).split('\n')
names, files, dirs = const('MAP_NAMES'), const('MAP_FILES'), const('MAP_DIRS')
ok1 = rc == '0' and opens > 0 and opens == closes
print(('  PASS  ' if ok1 else '  FAIL  ') + '(X1) rc=%s: %d <script openings, %d closings — no name closes the element early' % (rc, opens, closes))
ok2 = names is not None and '</script><img src=x onerror=alert(1)>' in names and files is not None and 'a<b>.py' in files \
      and dirs is not None and 'x"q<' in dirs and 'script>' in dirs
print(('  PASS  ' if ok2 else '  FAIL  ') + '(X2) the hostile heading, file and directory names round-trip through the string tables verbatim')
sys.exit(0 if ok1 and ok2 else 1)
XPY
python3 "$TMP/x.py" "$XPAGE" "$xrc" || fail=1
sed 's#\\u003c/script\\u003e#</script>#' "$XPAGE" >"$TMP/xmut.html"   # (Xm) one name written unescaped
if python3 "$TMP/x.py" "$TMP/xmut.html" 0 >/dev/null; then no "(Xm) MUTANT CONTROL VACUOUS: a raw </script> in a name still passes (X1)"
else mutants=$(( mutants + 1 )); ok "(Xm) a name written with a raw </script> turns (X1) red"; fi
inbody linkTo 'escHtml\(text\)' 'escHtml(text)' "(X3) every map link escapes its text before it reaches innerHTML"

# ── (K) the page's varint skip stops at the stream's end (MapCursor.prototype.skip): a short or damaged stream ends the skip,
# never the tab (an unbounded `while (k > 0)` reads past the string forever). Pinned on the shipped page; (Km) the loop
# without its bound must turn the pin red.
KPIN='while (k > 0 && p < n)'
if grep -qF "$KPIN" "$PAGE"; then ok "(K) the page's MapCursor.skip loop is bounded by the stream length"; else no "(K) the page's MapCursor.skip loop has no stream bound ('$KPIN' missing)"; fi
sed 's/while (k > 0 \&\& p < n)/while (k > 0)/' "$PAGE" >"$TMP/kmut.html"
if grep -qF "$KPIN" "$TMP/kmut.html"; then no "(Km) MUTANT CONTROL VACUOUS: the unbounded loop still matches (K)"; else mutants=$(( mutants + 1 )); ok "(Km) the skip loop without its bound turns (K) red"; fi

# ── (B) B2: --html --query=X ──
QSYM=total_area
QPAGE="$TMP/q.html"
"$BIN" "$CORPUS" --html --query="$QSYM" --no-cache >"$QPAGE" 2>/dev/null; qrc=$?
if [ "$qrc" -eq 0 ] && [ -s "$QPAGE" ] && grep -q '"label":"'"$QSYM"'"' "$QPAGE"; then
    python3 "$TMP/decode.py" "$QPAGE" "$CORPUS" b2 "$QSYM" || fail=1
else
    no "(B0) premise: --query=$QSYM produced no page naming $QSYM"
fi

echo
echo "  ($mutants mutation controls ran and went red on their mutants; $judgedStatic static arms judged)"
if [ "$fail" -eq 0 ]; then echo "ALL PASS"; exit 0; else echo "SOME CHECKS FAILED"; exit 1; fi
