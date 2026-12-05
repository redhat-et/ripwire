#!/usr/bin/env bash
# legendpresentcheck.sh — LEGEND-PRESENT-ALL (0.7.1, owner 12-04): a default answer's legend defines what THIS page prints, and
# nothing it does not.
#
# The compact dialect (src/compactlegend.h) emits its completeness vocabulary present-only, but a reading could still name
# something the page does not carry: the <def> row reading defined bodyless=1 on every answer with a def table; the set= reading
# of --callers/--defs/--grep defined BOTH set=exact and set=floor whichever the page printed; the map kept its module-scope and
# named-type comments whenever the CORPUS had such a symbol, even on a --top-k page that showed none. Each of those is now decided
# from the rows the page prints. This gate holds that, and its converse, over 30+ default answers on three fixture repos (C/C++
# header, Python, TypeScript) and nine verbs.
#
# Arms (each COUNTS what it read and FAILs on zero):
#   (P) PRESENT-ONLY: no legend clause names only attributes the page does not print. A clause is split at "; " and ". "; it is a
#       violation when every `name=` it spells is absent from the page's rows (attributes on elements, the line-form rows' k=v, and
#       the map header's data fields), unless it is a CORE clause, which stays on every page: one naming an honesty or paging
#       TOKEN (counts_floor, absent=, complete=, shown= total= capped= has_more= next_offset= offset= limit= page= pages= next=),
#       or one that OPENS (after at most one leading <tag>) on an honesty PROSE word (floor, never/not a claim, with no,
#       upper bound, unproven, not proof). A clause that merely CONTAINS a prose word is held to the rule like any other. A clause that opens `<tag` is needed by that
#       ELEMENT: it is a violation when no such element is on the page.
#   (V) VALUE-PRESENT: a reading that opens `set=V` (or `name set=V`) rides only a page that prints set="V".
#   (M) MAP KIND COMMENTS: the module-scope reading (t=modscope / <file-scope>) and the named-type comments (t=type|alias|functype)
#       ride a page only when a row on it carries that kind IN THAT COMMENT'S LANGUAGE: the C++ comment needs an alias/functype row
#       in a C++ file, the Go one a type/alias/functype row in any other file (C++ and Go share alias/functype, so a page of C++
#       alias rows must not carry the Go comment). (M+) on a page that DOES carry a module-scope row the reading is there, and
#       (MG) on the mixed Go + C++ fixture: a page of C++-only kind rows exists and lacks the Go comment, and a page with a Go kind
#       row exists and carries it.
#   (C) COVERAGE (the converse): every attribute on a printed row is named by the page's legend (the generous `mentioned`
#       predicate of legendcoveragecheck.sh arm (A)). --for page 1 is out of scope here: its core legend is a pointer away by
#       design (corelegendcheck).
#   (E) A SPELLED --legend=compact IS THE SAME LEGEND: most real --for calls and every skill command spell the flag, so the
#       present-only rules hold there too: every spelled-compact answer passes (P)(V)(M) (it is in that roster), and for the
#       verbs outside --for it is byte-identical to the default answer (one compact layer serves both). --for's spelled posture
#       keeps the whole page-1 legend instead of the core (corelegendcheck (C9)), so it is held to (P) alone.
#   (F) --legend=full KEEPS EVERY CLAUSE: the full --callers answer on a set="floor" page still reads set=exact, and the full --top-k
#       map of a corpus with a module scope still carries the module-scope comment.
#   (N) negative controls: (P), (V) and (C) each fail on a synthetic page built to break them.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
if [ ! -x "$BIN" ]; then echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; fi
command -v python3 >/dev/null 2>&1 || { echo "legendpresentcheck: python3 required"; exit 2; }
fail=0
ok(){ printf '  ok    %s\n' "$1"; }
no(){ printf '  FAIL  %s\n' "$1"; fail=1; }
TMP="${LEGENDPRESENT_KEEP:-$( mktemp -d -t legendpresent.XXXXXX )}"; mkdir -p "$TMP"
[ -n "${LEGENDPRESENT_KEEP:-}" ] || trap 'rm -rf "$TMP"' EXIT
export RIPWIRE_CACHE_DIR="$TMP/cache"

# ── fixtures: three small repos, each with a module-scope call or a bodyless declaration ──
C="$TMP/cfix"; P="$TMP/pyfix"; T="$TMP/tsfix"; G="$TMP/gofix"
mkdir -p "$C" "$P/pkg" "$T/src" "$G/go" "$G/cpp"
# the mixed Go + C++ repo: both languages print alias/functype rows, each with its own map comment
printf 'package m\n\ntype Handler func(int)\n\ntype Num int\n\nfunc Use(h Handler, n Num) { h(int(n)) }\n' >"$G/go/m.go"
printf 'using Size = unsigned long;\ntypedef void (*Fn)(int);\nint add(int a, int b);\n' >"$G/cpp/a.h"
printf '#include "a.h"\nint add(int a, int b) { return a + b; }\nint main() { return add(1, 2); }\n' >"$G/cpp/a.cpp"
cat >"$C/lib.h" <<'EOF'
#pragma once
typedef void ( *cb_t )( int );
int add( int a, int b );
int twice( int a );
EOF
cat >"$C/lib.c" <<'EOF'
#include "lib.h"
int add( int a, int b ) { return a + b; }
int twice( int a ) { return add( a, a ); }
EOF
cat >"$C/main.c" <<'EOF'
#include "lib.h"
static int run( cb_t cb ) { cb( 1 ); return add( 1, 2 ) + twice( 3 ); }
int main( void ) { return run( 0 ); }
EOF
cat >"$P/pkg/__init__.py" <<'EOF'
EOF
cat >"$P/pkg/core.py" <<'EOF'
def helper(x):
    return x + 1


def compute(a):
    return helper(a) * 2


class Engine:
    def run(self, v):
        return compute(v)


print(compute(3))
helper(1)
EOF
cat >"$P/pkg/app.py" <<'EOF'
from pkg.core import compute, Engine


def main():
    e = Engine()
    return e.run(compute(1))
EOF
cat >"$T/src/util.ts" <<'EOF'
export function canon(v: string): string { return v.trim(); }
export function check(v: string): boolean { return canon(v).length > 0; }
EOF
cat >"$T/src/app.ts" <<'EOF'
import { canon, check } from './util';
export function run(s: string): string { if (check(s)) { return canon(s); } return ''; }
run('x');
EOF

A="$TMP/ans"; mkdir -p "$A"
ans(){ local repo="$1" tag="$2"; shift 2; ( cd "$repo" && "$BIN" . "$@" ) >"$A/$tag.xml" 2>/dev/null; }
roster(){ local repo="$1" r="$2" sym="$3" lit="$4" q="$5"
    ans "$repo" "$r.callers" --callers="$sym"; ans "$repo" "$r.uses" --uses="$sym"; ans "$repo" "$r.impact" --impact="$sym"
    ans "$repo" "$r.expand" --expand="$sym"; ans "$repo" "$r.defs" --defs="$sym"
    ans "$repo" "$r.gq" --graph-query="callers(name(\"$sym\"))"
    ans "$repo" "$r.grep" --grep="$lit"; ans "$repo" "$r.grepre" --regex="$lit|zzz_never"
    ans "$repo" "$r.map"; ans "$repo" "$r.mapk" --top-k=1; ans "$repo" "$r.for" --for="$q"
    # (E) the same verbs with the compact posture SPELLED, as the skills teach it and most real sessions call it
    ans "$repo" "$r.callers.cx" --callers="$sym" --legend=compact; ans "$repo" "$r.defs.cx" --defs="$sym" --legend=compact
    ans "$repo" "$r.grep.cx" --grep="$lit" --legend=compact; ans "$repo" "$r.uses.cx" --uses="$sym" --legend=compact
    ans "$repo" "$r.mapk.cx" --top-k=1 --legend=compact; ans "$repo" "$r.for.cx" --for="$q" --legend=compact
}
for r in "$C" "$P" "$T" "$G"; do git -C "$r" init -q && git -C "$r" add -A && git -C "$r" -c user.name=t -c user.email=t@t commit -qm fixture; done
roster "$C" c add add "how does twice call add"
roster "$P" py helper helper "how does compute call helper"
roster "$T" ts canon canon "how does check call canon"
ans "$C" c.callers.full --callers=add --legend=full
ans "$G" g.map; for k in 1 2 3 4 5 6 7 8; do ans "$G" "g.mapk$k" --top-k="$k"; done
ans "$P" py.mapk.full --top-k=1 --legend=full

python3 - "$A" <<'PY' || fail=1
import os, re, sys
d = sys.argv[1]
CDATA = re.compile(r'<!\[CDATA\[(.*?)\]\]>', re.S)
COMMENT = re.compile(r'<!--(.*?)-->', re.S)
TAG = re.compile(r'<([A-Za-z_][\w.-]*)((?:\s+[\w:.-]+="[^"]*")*)\s*/?>')
ATTR = re.compile(r'([\w:.-]+)="([^"]*)"')
NAMED = re.compile(r'(?<![\w.:<&-])([a-z_][a-z0-9_]*)=')
LINEKV = re.compile(r'(?:^|[\t ])([a-z_][a-z0-9_]*)=\S')
DATAKV = re.compile(r'\s*[a-z_]+=[^\s]*[^\s:]\s+[a-z_]+=[^\s]*[^\s:](\s|$)')   # the map header's `files=56 symbols=...` data
VALSTART = re.compile(r'^\W*(?:name |[a-z]+ )?set=([a-z]+)[\s:]')
ELEM = re.compile(r'^\W*<([A-Za-z_][\w-]*)[\s>]')
SPLIT = re.compile(r'(?<=[;.])\s+')
LEAD = re.compile(r'^\W*(?:[a-z_][a-z0-9_]*=|<[A-Za-z]|[a-z]+ [a-z_][a-z0-9_]*=)')
# CORE: the honesty/paging TOKENS (attribute names: counts_floor, absent=, complete=, the paging set) exempt a clause wherever they
# stand; the PROSE words (floor, never, with no, not a claim, upper bound, unproven, not proof) only where the clause OPENS on one
# (after at most one leading <tag>), so a future absent-attribute clause that merely says "never" is still held to (P).
CORE = re.compile(r'counts_floor|(?<![\w-])(?:absent|complete|shown|total|capped|has_more|next_offset|offset|limit|page|pages|next|root|est_tokens)='
                  r'|FULL LEGEND|legend=last'
                  r'|^\W*(?:<[\w-]+>:? )?(?:absent|with no |floor|never|not a claim|NOT a claim|upper bound|unproven|not proof)')
# kind comment -> (its reading, the t= kinds it describes, the row language it reads: 'cpp', 'other', or None = any)
KINDS = {'modscope': (re.compile(r't=modscope|MODULE.SCOPE'), {'modscope'}, None),
         'Go type|alias|functype': (re.compile(r'a-Go-named-type'), {'type', 'alias', 'functype'}, 'other'),
         'C++ alias|functype': (re.compile(r'functype-in-C\+\+'), {'alias', 'functype'}, 'cpp')}
CPPEXT = re.compile(r'\.(cpp|cc|cxx|metal|cu|cuh|h|hpp|hh|hxx)$', re.I)   # src/lintrules.h kLintExtRows' Lang::Cpp rows

def kindRows(rows):
    # (t=, language) per row: a row's file is its own p= (less :line) or else its enclosing <f p=>
    out = set(); fp = ''
    for m in re.finditer(r'<(/?)([A-Za-z_][\w.-]*)([^>]*)>', rows):
        if m.group(2) == 'f':
            fp = '' if m.group(1) else dict(ATTR.findall(m.group(3))).get('p', '')
            continue
        a = dict(ATTR.findall(m.group(3)))
        if 't' in a:
            path = a.get('p', fp).split(':')[0]
            out.add((a['t'], None if not path else ('cpp' if CPPEXT.search(path) else 'other')))
    return out

def page(doc):
    kv = set(); tags = set()
    for m in re.finditer(r'<(sigs|tail)\b[^>]*>\s*<!\[CDATA\[(.*?)\]\]>', doc, re.S):
        for line in m.group(2).split('\n'):
            kv.update(LINEKV.findall(line))
            for t in TAG.finditer(line):
                tags.add(t.group(1)); kv.update(a for a, _ in ATTR.findall(t.group(2)))
    body = CDATA.sub('', doc)
    comments = COMMENT.findall(body)
    rows = COMMENT.sub('', body)
    attrs = set(kv); vals = set()
    for m in TAG.finditer(rows):
        tags.add(m.group(1))
        for a, v in ATTR.findall(m.group(2)):
            attrs.add(a); vals.add((a, v))
    for c in comments:
        if DATAKV.match(c):
            attrs.update(re.findall(r'([a-z_][a-z0-9_]*)=[^\s=]', c))
    legend = [c for c in comments if not DATAKV.match(c)]
    return legend, attrs, vals, tags, rows

def violations(doc):
    legend, attrs, vals, tags, rows = page(doc)
    bad = []
    for c in legend:
        pieces = []
        for piece in SPLIT.split(c):   # a piece that does not open on a name= or <tag continues the clause before it
            if pieces and not LEAD.match(piece):
                pieces[-1] += ' ' + piece
            else:
                pieces.append(piece)
        for cl in pieces:
            named = set(NAMED.findall(cl))
            vm = VALSTART.match(cl)
            if vm and 'set' in attrs and ('set', vm.group(1)) not in vals:
                bad.append('V: ' + cl[:100]); continue
            if not named or CORE.search(cl):
                continue
            em = ELEM.match(cl)
            if em and em.group(1) != 'file-scope' and em.group(1) not in tags:
                bad.append('P: ' + cl[:100]); continue
            if named.isdisjoint(attrs):
                bad.append('P: ' + cl[:100])
    kr = kindRows(rows)
    for kind, (rx, kinds, lang) in KINDS.items():
        onPage = any(t in kinds and (lang is None or rl is None or rl == lang) for t, rl in kr) or (kind == 'modscope' and '&lt;file-scope&gt;' in rows)
        if not onPage and any(rx.search(c) for c in legend):
            bad.append('M: a ' + kind + ' reading on a page with no such row')
    return bad

def uncovered(doc):
    legend, attrs, vals, tags, rows = page(doc)
    text = ' '.join(legend)
    return sorted(a for a in attrs if not re.search(r'(?<![\w-])' + re.escape(a) + r'(?![\w-])', text))

files = sorted(f for f in os.listdir(d) if f.endswith('.xml') and '.full' not in f)
seen = 0; seenRepos = set(); seenVerbs = set(); pbad = 0; cseen = 0; cbad = 0; sseen = 0
rc = 0
for f in files:
    doc = open(os.path.join(d, f), errors='replace').read()
    if not doc.strip():
        print(f'  FAIL  (P) {f}: empty answer'); rc = 1; continue
    seen += 1; seenRepos.add(f.split('.')[0]); seenVerbs.add(f.split('.')[1])
    if re.search(r'\sset="', doc):
        sseen += 1
    for v in violations(doc):
        print(f'  FAIL  (P) {f}: {v}'); pbad += 1
    if '.for.' not in f:
        cseen += 1
        for a in uncovered(doc):
            print(f'  FAIL  (C) {f}: {a}= is on a row and the legend never names it'); cbad += 1
if seen < 30 or len(seenRepos) < 3:
    print(f'  FAIL  (P) premise: {seen} answers over {len(seenRepos)} repos (need >= 30 over >= 3)'); rc = 1
elif pbad == 0:
    print(f'  ok    (P)(V)(M) {seen} answers, {len(seenRepos)} repos, {len(seenVerbs)} verbs: no clause names only what the page lacks')
if sseen == 0:
    print('  FAIL  (V) premise: no answer carried set='); rc = 1
else:
    print(f'  ok    (V) premise: {sseen} answers carry set=')
if cseen == 0:
    print('  FAIL  (C) premise: no answer read'); rc = 1
elif cbad == 0:
    print(f'  ok    (C) {cseen} answers: every printed attribute is named by its legend')

# (M+) a page with a module-scope row keeps its reading
ms = [f for f in files if '.for.' not in f and '&lt;file-scope&gt;' in open(os.path.join(d, f), errors='replace').read()]   # --for: core legend, a pointer away
if not ms:
    print('  FAIL  (M+) premise: no answer printed a <file-scope> row'); rc = 1
else:
    lack = [f for f in ms if not re.search(r'MODULE.SCOPE', ' '.join(page(open(os.path.join(d, f), errors='replace').read())[0]))]
    print(f'  {"FAIL" if lack else "ok   "}  (M+) {len(ms)} pages print a <file-scope> row; {len(lack)} lack its reading {lack[:3]}')
    rc |= 1 if lack else 0

# (MG) the mixed Go + C++ fixture: each named-type comment follows its own language's rows
gpages = [f for f in files if f.startswith('g.map')]
cppOnly = 0; goWith = 0; mgBad = []
goRx, goKinds, _ = KINDS['Go type|alias|functype']; cppRx, cppKinds, _ = KINDS['C++ alias|functype']
for f in gpages:
    legend, _, _, _, rows = page(open(os.path.join(d, f), errors='replace').read()); kr = kindRows(rows)
    hasGoRow = any(t in goKinds and rl == 'other' for t, rl in kr)
    hasCppRow = any(t in cppKinds and rl == 'cpp' for t, rl in kr)
    goComment = any(goRx.search(c) for c in legend); cppComment = any(cppRx.search(c) for c in legend)
    if hasCppRow and not hasGoRow:
        cppOnly += 1
        if goComment: mgBad.append(f + ': Go comment on a C++-only page')
    if hasGoRow:
        goWith += 1
        if not goComment: mgBad.append(f + ': Go kind row without the Go comment')
    if hasCppRow and not cppComment: mgBad.append(f + ': C++ kind row without the C++ comment')
if not gpages or cppOnly == 0 or goWith == 0:
    print(f'  FAIL  (MG) premise: {len(gpages)} mixed pages, {cppOnly} with C++-only kind rows, {goWith} with a Go kind row'); rc = 1
else:
    print(f'  {"FAIL" if mgBad else "ok   "}  (MG) {len(gpages)} mixed Go+C++ pages: {cppOnly} C++-only kind pages lack the Go comment, {goWith} Go kind pages carry it {mgBad[:3]}')
    rc |= 1 if mgBad else 0

# (E) the spelled compact posture is the default's legend
cx = [f for f in files if f.endswith('.cx.xml')]
same = 0; diff = []
for f in cx:
    if '.for.' in f:
        continue
    a = open(os.path.join(d, f), errors='replace').read(); b = open(os.path.join(d, f.replace('.cx.xml', '.xml')), errors='replace').read()
    if a == b and a.strip():
        same += 1
    else:
        diff.append(f)
if not cx or same == 0:
    print(f'  FAIL  (E) premise: {len(cx)} spelled-compact answers, {same} compared'); rc = 1
else:
    print(f'  {"FAIL" if diff else "ok   "}  (E) {len(cx)} spelled --legend=compact answers (held to (P) above); {same} byte-identical to the default, differing: {diff[:3]}')
    rc |= 1 if diff else 0

# (F) the full dialect keeps every clause
full = open(os.path.join(d, 'c.callers.full.xml'), errors='replace').read()
fm = open(os.path.join(d, 'py.mapk.full.xml'), errors='replace').read()
if not full.strip() or not fm.strip():
    print('  FAIL  (F) premise: a full-legend answer is empty'); rc = 1
else:
    fset = re.search(r'\sset="(\w+)"', full)
    if fset is None:
        print('  FAIL  (F) premise: the full --callers answer carries no set='); rc = 1
    else:
        other = 'exact' if fset.group(1) == 'floor' else 'floor'
        okF = f'set={other}' in full
        print(f'  {"ok   " if okF else "FAIL "}  (F) full --callers (set={fset.group(1)}) still reads set={other}'); rc |= 0 if okF else 1
    okM = 'MODULE-SCOPE' in fm and '&lt;file-scope&gt;' not in re.sub(r'<!--.*?-->', '', fm, flags=re.S)
    print(f'  {"ok   " if okM else "FAIL "}  (F) full --top-k=1 map keeps the module-scope comment with no such row'); rc |= 0 if okM else 1

# (N) negative controls: the readers must see the defects they guard
synth = ('<!-- ripwire callers schema=ripwire.callers/v1: callers of of=. '
         'zork_attr=N: a thing this page omits. set=exact: the whole set. -->'
         '<callers schema="ripwire.callers/v1" of="x" count="1" set="floor" why="cut" unproven_thing="2"><s t="fn" n="y" p="a.c:1"/></callers>')
nv = violations(synth); nc = uncovered(synth)
hasP = any(v.startswith('P: zork_attr') for v in nv); hasV = any(v.startswith('V: set=exact') for v in nv); hasC = 'unproven_thing' in nc
nm = violations('<!-- t=modscope=a-file\'s-MODULE-SCOPE -->' + '<r><f p="a.py"><s t="fn" n="z" k="1"/></f></r>')
hasM = any(v.startswith('M:') for v in nm)
ng = violations('<!-- t=type|alias|functype=a-Go-named-type --><!-- t=alias|functype-in-C++ -->'
                '<r><f p="cpp/a.h"><s t="alias" n="Size" k="1"/></f><f p="go/m.go"><s t="fn" n="Use" k="1"/></f></r>')
hasMG = any('Go type' in v for v in ng) and not any('C++ alias' in v for v in ng)
nk = violations('<!-- ripwire callers: callers of of=. zork_attr=N: never a thing this page prints. -->'
                '<callers of="x" count="1"><s t="fn" n="y" p="a.c:1"/></callers>')
hasCore = any(v.startswith('P: zork_attr') for v in nk)
for name, hit in (('(N-P) an absent-attribute clause is flagged', hasP), ('(N-V) an absent set= value is flagged', hasV),
                  ('(N-C) an undefined row attribute is flagged', hasC), ('(N-M) a module-scope reading with no row is flagged', hasM),
                  ('(N-MG) the Go comment on a page of C++ alias rows is flagged (and the C++ one is not)', hasMG),
                  ('(N-CORE) a clause that only CONTAINS a core word ("never") is still held to (P)', hasCore)):
    print(f'  {"ok   " if hit else "FAIL "}  {name}'); rc |= 0 if hit else 1
sys.exit(1 if (rc or pbad or cbad) else 0)
PY

if [ "$fail" -eq 0 ]; then echo "legendpresentcheck: PASS"; else echo "legendpresentcheck: FAIL"; fi
exit "$fail"
