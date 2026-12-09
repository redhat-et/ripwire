#!/usr/bin/env bash
# goidentitycheck.sh — Go package identity (GO-IDENTITY PR1): embedded types promote by identity, imports are file edges.
#
# THE DEFECTS (resolve-gaps study, BRIEF-5, llm-d-inference-scheduler).
#   E1: `type WeightedScorer struct { fwksched.Scorer }` embeds the INTERFACE fwksched.Scorer, and `ws.Score()` was a
#       PROVEN edge to an unrelated in-tree struct that happens to be named Scorer. The base walks read an embedded type by
#       its bare name (receiverevidence.h embeds, methodsByType "Scorer::Score"), so every namesake's methods were promoted.
#       The same held for an UNQUALIFIED embed (`type Local struct { Helper }`) whose name another package declares.
#   G0: a Go import made no file edge on a single root (resolve.h resolveGoImport: "single-root DEFERRED"): the scheduler
#       had 12 import edges for 4,994 in-module import specs.
#
# THE CONTRACT.
#   E1 (receiverevidence.h noteMemberType + settleGoEmbeds + methodOfWalked): an embedded type whose name is ONE package's
#      type is a base by name, as before. An embedded type whose name other packages share is a base only through the ONE class
#      the embed names (a qualified spelling's class, else the embedder's own package's): the walks collect that class's
#      members only. Two embeds of one name that name two classes: a walk past the embedder's direct bases collects nothing by
#      the name. Otherwise the call is answered by the other tiers, never proven through a namesake.
#   G0 (resolve.h appendGoPackageEdges): every Go import spec draws an edge to every non-test .go file of the ONE in-tree
#      directory whose import path (nearest go.mod's module + the directory below it, or a local replace's) it names.
#      Two directories carrying one path: no edge. A path outside the tree, a blank `_` import: no edge. Dependency views
#      only: the call narrow reads none of these edges.
#
# ARMS (fixture test/goidentityfix; --no-cache runs)
#   (A) E1 qualified: --callers=pkg/a/a.go:Scorer.Score lacks Run (the promoted call through iface.Scorer)   [FAILs on 7828c4fa4]
#   (B) E1 unqualified: an embedded same-package Helper never proves the other package's f.Helper.Extra      [FAILs on 7828c4fa4]
#   (C) guard: the interface-typed call Run2 never reaches the non-implementor a.Scorer.Score
#   (D) guard: an embedded type whose name is unique (d.Unique) still promotes Do as a PROVEN edge (no via=, no prov=)
#   (J) guard: a same-package embed of a shared name (e.Local{Helper}) still promotes e.Helper.Assist as a PROVEN edge, and
#       never reaches f.Helper.Assist
#   (K) guard: a qualified embed of a shared name (h.Wrap{f.Helper}) still promotes f.Helper.Assist as a PROVEN edge, and
#       never reaches e.Helper.Assist
#   (L) guard: two packages that each declare Base and a Panel{Base} (a tree holding one package twice): each Panel.Promoted
#       keeps its proven edge to its OWN package's Base.Render, and only that one
#   (E) G0: --dump-graph --role=import has the c.go → iface package edges, both files of the package    [FAILs on 7828c4fa4]
#   (F) G0 near misses: iface_test.go is never a target; the blank import of pkg/b, `fmt`, the k8s.io path and the
#       duplicated module path example.com/dup/x (two directories) draw no edge
#   (G) G0 several modules in one tree (#999's layout, no go.work): moda's import of modb/pkg/client reaches both its files
#   (M) G0 replace evidence: modc's go.mod replaces example.com/org/modb with a directory the tree lacks, so its import of
#       modb/pkg/client draws NO edge (the in-tree modb is not what modc builds against); its `replace example.com/ext =>
#       ./ext` reaches ext/ext.go
#   (O) G0 a file of only `package x` (doc.go, no symbol) is one of its package's files: k.go's import of pkg/onlydoc
#       reaches pkg/onlydoc/doc.go (CodeRabbit #1023: the census read Go files off the symbol list)   [FAILs on f16bdeaca]
#   (N) G0 one pair once: h.go imports pkg/f under two names, and draws ONE edge: --deps gives f.go afferent="1"
#   (H) G0 dependency views read the edges: --deps gives iface.go afferent="1" and c.go a transitive cone of 4
#   (I) determinism: two --dump-graph runs are byte-identical
#
# Usage: test/goidentitycheck.sh [BIN]   (BIN defaults to RIPWIRE_BIN, then build/ripwire)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$PWD/$BIN"
FIX="$ROOT/test/goidentityfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

echo "goidentitycheck: BIN=$BIN  FIX=$FIX"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }

# callers SYM → the <callers> head and its <s> rows (legend comments dropped) in $TMP/c; rc in $rc
callers(){ ( cd "$FIX" && "$BIN" . --no-cache --callers="$1" ) 2>"$TMP/err" | sed 's/<!--[^>]*-->//g' >"$TMP/c"; rc=${PIPESTATUS[0]}; }
head_of(){ grep -o '<callers [^>]*>' "$TMP/c" | head -1; }
row(){ grep -o "<s t=\"[a-z]*\" n=\"$1\"[^>]*>" "$TMP/c" | head -1; }

echo "=== (A)-(D) embedded types promote by identity ==="
callers pkg/a/a.go:Scorer.Score
h="$( head_of )"
if [ "$rc" -eq 0 ] && [ -n "$h" ]; then
    r="$( row Run )"
    if [ -z "$r" ]; then ok "(A) Run (ws.Score() through embedded iface.Scorer) is no caller of a.Scorer.Score  [head: $h]"; else no "(A) Run still reaches the namesake struct: $r"; fi
    r="$( row Run2 )"
    if [ -z "$r" ]; then ok "(C) Run2 (an iface.Scorer receiver) is no caller of the non-implementor a.Scorer.Score"; else no "(C) Run2 reaches a.Scorer.Score: $r"; fi
else
    no "(A) premise: --callers=pkg/a/a.go:Scorer.Score rc=$rc head=[${h}] $( head -c 300 "$TMP/err" )"
fi

callers pkg/f/f.go:Helper.Extra
h="$( head_of )"; r="$( row UseExtra )"
if [ "$rc" -eq 0 ] && [ -n "$h" ]; then
    if [ -z "$r" ] || grep -q 'via="name"\|prov="split"' <<<"$r"; then ok "(B) l.Extra() through an embedded same-package Helper is never a proven edge to f.Helper.Extra  [row: ${r:-none}]"
    else no "(B) proven edge to the other package's Helper: $r"; fi
else
    no "(B) premise: --callers=pkg/f/f.go:Helper.Extra rc=$rc head=[${h}]"
fi

callers pkg/d/d.go:Unique.Do
r="$( row UseUnique )"
if [ "$rc" -eq 0 ] && [ -n "$r" ] && ! grep -q 'via=\|prov=' <<<"$r"; then ok "(D) d.Unique (one package's type) still promotes Do: proven row $r"
else no "(D) the unique embedded type lost its proven promotion: rc=$rc row=[${r:-none}] head=[$( head_of )]"; fi

# proven_only ARM SYM CALLER OTHER-SYM — CALLER is a proven row of SYM's callers and no row of OTHER-SYM's
proven_only(){
    local arm="$1" sym="$2" caller="$3" other="$4" r2
    callers "$sym"; r="$( row "$caller" )"
    callers "$other"; r2="$( row "$caller" )"
    if [ -n "$r" ] && ! grep -q 'via=\|prov=' <<<"$r" && [ -z "$r2" ]; then ok "$arm $caller keeps its proven promotion to $sym: $r; no row to $other"
    else no "$arm $caller: row to $sym=[${r:-none}] row to $other=[${r2:-none}]"; fi
}
proven_only "(J)" pkg/e/e.go:Helper.Assist UseLocal pkg/f/f.go:Helper.Assist
proven_only "(K)" pkg/f/f.go:Helper.Assist UseWrap pkg/e/e.go:Helper.Assist
callers pkg/twin1/w.go:Base.Render
rows="$( grep -o '<s t="[a-z]*" n="Panel.Promoted"[^>]*>' "$TMP/c" )"
if [ "$rc" -eq 0 ] && [ "$( grep -c . <<<"$rows" )" -eq 1 ] && grep -q 'p="pkg/twin1/w.go' <<<"$rows" && ! grep -q 'via=\|prov=' <<<"$rows"; then
    ok "(L) twin1's Panel.Promoted keeps its proven edge to twin1's Base.Render, and twin2's draws none: $rows"
else no "(L) rows to pkg/twin1/w.go:Base.Render: rc=$rc [${rows:-none}]"; fi

echo "=== (E)-(I) Go package imports are file edges ==="
( cd "$FIX" && "$BIN" . --no-cache --dump-graph --role=import ) >"$TMP/g1" 2>"$TMP/err"; grc=$?
( cd "$FIX" && "$BIN" . --no-cache --dump-graph --role=import ) >"$TMP/g2" 2>/dev/null
# the edges as "from -> to" path pairs, sorted
python3 -I - "$TMP/g1" >"$TMP/pairs" <<'PY'
import json, sys
d = json.load(open(sys.argv[1]))
p = {n["id"]: n["path"] for n in d["nodes"]}
for e in d["edges"]:
    print(p[e["from"]] + " -> " + p[e["to"]])
PY
n="$( wc -l <"$TMP/pairs" | tr -d ' ' )"
if [ "$grc" -ne 0 ] || [ "$n" -eq 0 ]; then no "(E) premise: --dump-graph rc=$grc drew $n edges: $( head -c 300 "$TMP/err" )"; fi
has(){ grep -qxF "$1" "$TMP/pairs"; }
if has "pkg/c/c.go -> pkg/iface/iface.go" && has "pkg/c/c.go -> pkg/iface/doc.go"; then ok "(E) c.go imports the iface package: an edge to each of its 2 files ($n edges in all)"
else no "(E) c.go -> iface package edges missing: $( tr '\n' ';' <"$TMP/pairs" )"; fi
if has "pkg/c/c.go -> pkg/d/d.go"; then ok "(E) c.go -> d.go (a second in-module import)"; else no "(E) c.go -> d.go missing"; fi
if has "pkg/k/k.go -> pkg/onlydoc/doc.go"; then ok "(O) a package whose one file declares nothing is still imported: k.go -> onlydoc/doc.go"
else no "(O) k.go -> pkg/onlydoc/doc.go missing: $( grep '^pkg/k/' "$TMP/pairs" | tr '\n' ';' )"; fi

grep -q 'iface_test.go$' "$TMP/pairs" && no "(F) a _test.go file is an import target: $( grep 'iface_test.go$' "$TMP/pairs" )" || ok "(F) iface_test.go is never a package's importable file"
grep -q '^pkg/c/c.go -> pkg/b/' "$TMP/pairs" && no "(F) the blank import of pkg/b drew an edge" || ok "(F) the blank import \`_ \"example.com/m/pkg/b\"\` draws nothing"
grep -q '^pkg/g/g.go -> ' "$TMP/pairs" && no "(F) example.com/dup/x (two directories) drew an edge: $( grep '^pkg/g/g.go' "$TMP/pairs" )" || ok "(F) an import path two directories carry draws no edge (never a guess)"
others="$( grep -c '^pkg/c/c.go -> ' "$TMP/pairs" )"
if [ "$others" -eq 3 ]; then ok "(F) c.go draws exactly 3 edges: fmt and k8s.io/api/core/v1 name nothing in the tree"; else no "(F) c.go draws $others edges: $( grep '^pkg/c/c.go' "$TMP/pairs" | tr '\n' ';' )"; fi

if has "mods/moda/cmd/app/main.go -> mods/modb/pkg/client/client.go" && has "mods/moda/cmd/app/main.go -> mods/modb/pkg/client/options.go"; then
    ok "(G) two modules in one tree: moda's import of example.com/org/modb/pkg/client reaches both client files"
else no "(G) cross-module edges missing: $( grep '^mods/' "$TMP/pairs" | tr '\n' ';' )"; fi

if grep -q '^mods/modc/cmd/app/main.go -> mods/modb/' "$TMP/pairs"; then no "(M) a replace to a missing directory still reached the in-tree modb: $( grep '^mods/modc/' "$TMP/pairs" | tr '\n' ';' )"
elif has "mods/modc/cmd/app/main.go -> mods/modc/ext/ext.go"; then ok "(M) modc's replace decides: modb (replaced by a missing directory) draws no edge, ./ext is reached"
else no "(M) modc's in-tree replace drew no edge: $( grep '^mods/modc/' "$TMP/pairs" | tr '\n' ';' )"; fi

( cd "$FIX" && "$BIN" . --no-cache --deps ) 2>/dev/null | sed 's/<!--[^>]*-->//g' >"$TMP/deps"
f_row="$( grep -o '<f p="pkg/f/f.go"[^>]*>' "$TMP/deps" )"
if grep -q 'afferent="1"' <<<"$f_row"; then ok "(N) two specs of one package draw one edge: $f_row"; else no "(N) h.go's two specs of pkg/f: [${f_row:-none}]"; fi
fi_row="$( grep -o '<f p="pkg/iface/iface.go"[^>]*>' "$TMP/deps" )"; c_row="$( grep -o '<f p="pkg/c/c.go"[^>]*>' "$TMP/deps" )"
if grep -q 'afferent="1"' <<<"$fi_row" && grep -q 'transitive="4"' <<<"$c_row"; then ok "(H) --deps reads the Go edges: $fi_row $c_row"
else no "(H) --deps carries no Go edge: iface=[${fi_row:-none}] c=[${c_row:-none}]"; fi

if cmp -s "$TMP/g1" "$TMP/g2"; then ok "(I) --dump-graph --role=import is byte-identical across two runs"; else no "(I) two runs differ"; fi

if [ "$fail" -eq 0 ]; then echo "goidentitycheck: PASS"; else echo "goidentitycheck: FAIL"; fi
exit "$fail"
