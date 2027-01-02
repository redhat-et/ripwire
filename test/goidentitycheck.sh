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
#      the name. Otherwise the call is answered by the other tiers, never proven through a namesake. Past depth 1 a walk carries
#      each base's class (walkHomedLevels): a shared-name base expands that class's own embeds, every other base the homes its
#      embedder's name records — never the whole tree's homes of a name.
#   G0 (resolve.h appendGoPackageEdges): every Go import spec draws an edge to every non-test .go file of the ONE in-tree
#      directory whose import path (nearest go.mod's module + the directory below it, or a local replace's) it names.
#      Two directories carrying one path: no edge, unless the go.work above the importer uses the module of one of them (#999,
#      goModuleCensus's GoWorkspaces): that one, for the edge and for the call. A path outside the tree, a blank `_` import: no edge. Dependency views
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
#   (S1)-(S3) E1 past depth 1 (CR #1023): Outer{ deepa.Mid } reaches deepa's Deep.Ping (depth 3) and Base.Hello (depth 2), and
#       Outer2{ deepa.Hub } deepa's Wheel.Pong, each as the one proven callee — never deepb's namesake Base or Hub{ Leaf }   [FAIL on 44f8a75dc]
#   (S4) guard: a depth-2 promotion through one package's names (Mid -> Core.Spin) stays the one proven callee
#   (E) G0: --dump-graph --role=import has the c.go → iface package edges, both files of the package    [FAILs on 7828c4fa4]
#   (F) G0 near misses: iface_test.go is never a target; the blank import of pkg/b, `fmt`, the k8s.io path and the
#       duplicated module path example.com/dup/x (two directories) draw no edge
#   (G) G0 several modules in one tree (no go.work; W has #999's stale copy): moda's import of modb/pkg/client reaches both its files
#   (Q) a FIFO named sub/go.mod: --callers=Leaf answers under a 20 s alarm and lists Top (the census refuses the FIFO as
#       unreadable instead of blocking in open)                                                          [FAILs on 1a12b711e]
#   (R1) two modules each replace example.com/lib with their own in-tree copy: each import reaches its own copy     [FAILs on 1a12b711e]
#   (R2) mod1's replace names a directory outside the tree: mod1 draws nothing, mod2 still reaches lib2          [FAILs on 1a12b711e]
#   (R3) mod1 replaces example.com/lib per version to two directories: mod1 draws nothing (R4: one directory still answers)
#                                                                                                               [FAILs on 8d478dc8b]
#   (R5) self-test: the R arms require the graph command's own exit status (a stub that prints a graph and exits 7);
#        8d478dc8b's reppairs returned the JSON parser's status and accepted it
#   (W1) #999: mod-b and a stale mod-b-old declare one module path, and go.work uses ./mod-a and ./mod-b: mod-a's import reaches
#       both files of mod-b, its client.Dial() is a proven call of mod-b's Dial alone                       [FAILs on cff13912c]
#   (W2) guard: the same tree with no go.work, with one that uses neither copy, or with one that uses both: declined, as before
#   (W3) go.work wins over mod-a's own `replace example.com/org/mod-b => ../mod-b-old`, as `go list` answers  [FAILs on cff13912c]
#   (W4) the go.work is a monorepo's own, below the crawl root, beside a standalone clone: its modules take its copy, and the
#       clone (no go.work above it) is answered as before                                                   [FAILs on cff13912c]
#   (W5) go.work spellings: `use ./dir` lines, comments, a quoted directory; a `use` in a comment and a `replace` are not read
#   (W6) warm: editing, adding and removing go.work each change the next cached answer                      [FAILs on cff13912c]
#   (W7) two workspace roots that both hold a mod-b: one root's go.work uses its own mod-b, never the other's  [FAILs on cff13912c]
#   (W8) what Go refuses decides nothing (CR #1194): a go.work with a backquoted, a single-quoted or an unclosed directory, and one
#       that uses two copies of a module holding different packages; a `//` inside a quoted directory is part of it
#   (W9) go.work wins over a root go.mod's replace into a sibling workspace root too (CR #1194): one edge, to the used copy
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
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" goidentitycheck   # a binary that cannot run fails every arm: stop before them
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

echo "=== (S) promotion past depth 1 keeps the embedder's package (CR #1023) ==="
# pkg/deepc: Outer{ deepa.Mid }, deepa.Mid{ Base, Core }, deepa.Base{ Deep }; Outer2{ deepa.Hub }, deepa.Hub{ Spoke }, Spoke{ Wheel }.
# pkg/deepb declares the namesakes Base (Ping, Hello; embedded by deepb.Other) and Hub{ Leaf } (Leaf.Pong). Depth 2 read a shared
# name's homes across the tree, and the name walk merged every namesake's embeds: o.Ping() was a PROVEN edge to deepb.Base.Ping.
# deep_arm ARM CALLER NAME PATH: CALLER's one callee is NAME at PATH, a proven row (no via=, no prov=), and nothing in pkg/deepb
deep_arm(){
    local arm="$1" caller="$2" want="$3" at="$4" rows n
    ( cd "$FIX" && "$BIN" . --no-cache --callees="$caller" ) 2>"$TMP/err" | sed 's/<!--[^>]*-->//g' >"$TMP/c"; rc=${PIPESTATUS[0]}
    rows="$( grep -o '<s t="[a-z]*" n="[^"]*" p="[^"]*"[^>]*>' "$TMP/c" )"; n="$( grep -c . <<<"$rows" )"
    if [ "$rc" -ne 0 ] || ! grep -q "of=\"$caller\" defs=\"1\"" "$TMP/c" || [ -z "$rows" ]; then
        no "$arm premise: --callees=$caller rc=$rc drew no row (a caller missing from the index proves nothing) $( head -c 300 "$TMP/err" )"
    elif [ "$n" -eq 1 ] && grep -q "n=\"$want\" p=\"$at\"" <<<"$rows" && ! grep -q 'via=\|prov=\|pkg/deepb/' <<<"$rows"; then
        ok "$arm $caller reaches only $want at $at, proven: $rows"
    else no "$arm $caller: want one proven row $want at $at, got $n: $( tr '\n' ' ' <<<"$rows" )"; fi
}
deep_arm "(S1)" UseDeepPing Deep.Ping pkg/deepa/deepa.go:7           # Mid -> Base (no Ping) -> Deep: never deepb.Base.Ping   [FAILs on 44f8a75dc]
deep_arm "(S2)" UseDeepHello Base.Hello pkg/deepa/deepa.go:13        # depth 2: deepa.Base only, never split with deepb's    [FAILs on 44f8a75dc]
deep_arm "(S3)" UseHubPong Wheel.Pong pkg/deepa/deepa.go:36          # a shared-name Hub expands its own embeds, not deepb.Hub's Leaf [FAILs on 44f8a75dc]
deep_arm "(S4)" UseDeepSpin Core.Spin pkg/deepa/deepa.go:23          # control: a depth-2 one-package promotion stays proven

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

echo "=== (Q) a FIFO named go.mod never blocks an ingest (CR #1023) ==="
# The go.mod census read every go.mod with a blocking open: a FIFO waited for a writer that never came, so every verb on the
# tree hung (open$NOCANCEL). Each run is under a 20 s alarm (rc 142 = it hung); the FIFO is refused as unreadable.
Q="$TMP/qfifo"; mkdir -p "$Q/sub"
printf 'module example.com/fx13\n\ngo 1.22\n' >"$Q/go.mod"
printf 'package sub\n\nfunc Leaf() int { return 1 }\n\nfunc Top() int { return Leaf() }\n' >"$Q/sub/s.go"
if ! mkfifo "$Q/sub/go.mod" 2>/dev/null || [ ! -p "$Q/sub/go.mod" ]; then
    echo "  SKIP  (Q) mkfifo is unavailable on this platform: no FIFO to read"
else
    perl -e 'alarm 20; exec @ARGV' "$BIN" "$Q" --no-cache --callers=Leaf >"$TMP/q.out" 2>"$TMP/q.err"; qrc=$?
    if [ "$qrc" -eq 0 ] && grep -q 'n="Top"' "$TMP/q.out"; then ok "(Q) --callers=Leaf answers past a FIFO go.mod (rc 0, Top listed)"
    else no "(Q) a FIFO go.mod: rc=$qrc (142 = hung past the 20 s alarm) $( head -c 300 "$TMP/q.err" )"; fi
    perl -e 'alarm 20; exec @ARGV' "$BIN" "$Q" --no-cache --dump-graph --role=import >/dev/null 2>&1; qrc=$?
    if [ "$qrc" -eq 0 ]; then ok "(Q2) control: --dump-graph --role=import (no import spec: no go.mod is read) answers"
    else no "(Q2) --dump-graph on a FIFO go.mod: rc=$qrc"; fi
fi

echo "=== (R) a replace answers only for its own go.mod's importers (CR #1023) ==="
# R1: two modules each replace example.com/lib with their own in-tree copy; R2: mod1's replace points outside the tree, mod2's at
# the one in-tree copy. Before the fix the replaced directories were pooled across modules: R1 drew nothing (two directories
# carried the path) and R2 drew mod1/a.go -> lib2 (another module's replace answered for mod1).
mkrep(){   # mkrep DIR MOD1_REPLACE_TARGET HAS_LIB1
    local d="$1"; mkdir -p "$d/lib2" "$d/mod1" "$d/mod2"
    if [ "$3" = 1 ]; then mkdir -p "$d/lib1"; printf 'module example.com/lib\n\ngo 1.22\n' >"$d/lib1/go.mod"; printf 'package lib\n\nfunc One() int { return 1 }\n' >"$d/lib1/lib.go"; fi
    printf 'module example.com/lib\n\ngo 1.22\n' >"$d/lib2/go.mod"; printf 'package lib\n\nfunc Two() int { return 2 }\n' >"$d/lib2/lib.go"
    printf 'module example.com/mod1\n\ngo 1.22\n\nrequire example.com/lib v0.0.0\n\nreplace example.com/lib => %s\n' "$2" >"$d/mod1/go.mod"
    printf 'module example.com/mod2\n\ngo 1.22\n\nrequire example.com/lib v0.0.0\n\nreplace example.com/lib => ../lib2\n' >"$d/mod2/go.mod"
    printf 'package main\n\nimport "example.com/lib"\n\nfunc main() { _ = lib.One() }\n' >"$d/mod1/a.go"
    printf 'package main\n\nimport "example.com/lib"\n\nfunc main() { _ = lib.Two() }\n' >"$d/mod2/b.go"
}
# the import edges as sorted "from->to" pairs; the graph command's own status first (CR #1030: the parser's status was the
# pipeline's, so a failing command that still printed a graph passed): "RC=<n>" when it fails
reppairs(){
    local rc; ( cd "$1" && "$BIN" . --no-cache --dump-graph --role=import ) >"$TMP/rep.json" 2>/dev/null; rc=$?
    [ "$rc" -eq 0 ] || { printf 'RC=%s' "$rc"; return; }
    python3 -I -c '
import json, sys
d = json.load(open(sys.argv[1])); p = {n["id"]: n["path"] for n in d["nodes"]}
print(" ".join(sorted(p[e["from"]] + "->" + p[e["to"]] for e in d["edges"])))' "$TMP/rep.json" || printf 'PARSE-FAILED'; }
mkrep "$TMP/r1" ../lib1 1; mkrep "$TMP/r2" ../../elsewhere/lib 0
r1="$( reppairs "$TMP/r1" )"; r2="$( reppairs "$TMP/r2" )"
if [ "$r1" = "mod1/a.go->lib1/lib.go mod2/b.go->lib2/lib.go" ]; then ok "(R1) each module's own replace answers: $r1"
else no "(R1) two modules replacing one path with their own copies: got [${r1}] want [mod1/a.go->lib1/lib.go mod2/b.go->lib2/lib.go]"; fi
if [ "$r2" = "mod2/b.go->lib2/lib.go" ]; then ok "(R2) a replace outside the tree draws nothing; the other module's still answers for it alone: $r2"
else no "(R2) got [${r2}] want [mod2/b.go->lib2/lib.go] (mod1's replace names no in-tree directory)"; fi
# R3 (CR #1030): mod1 replaces example.com/lib per version, v1.0.0 => ../lib1 and v1.1.0 => ../lib2, and requires v1.1.0. The
# versions are not read, so which directory the build uses is unknown: mod1 draws no edge (the first record, lib1, was drawn).
# mod2's single replace still answers.
mkrep "$TMP/r3" ../lib1 1
printf 'module example.com/mod1\n\ngo 1.22\n\nrequire example.com/lib v1.1.0\n\nreplace example.com/lib v1.0.0 => ../lib1\n\nreplace example.com/lib v1.1.0 => ../lib2\n' >"$TMP/r3/mod1/go.mod"
r3="$( reppairs "$TMP/r3" )"
if [ "$r3" = "mod2/b.go->lib2/lib.go" ]; then ok "(R3) two version-qualified replaces to different directories: mod1 draws none, mod2 still answers: $r3"
else no "(R3) got [${r3}] want [mod2/b.go->lib2/lib.go] (mod1's two replaces disagree; neither is selected)"; fi
# R4 control: the same two version-qualified replaces naming ONE directory agree, and answer
mkrep "$TMP/r4" ../lib1 1
printf 'module example.com/mod1\n\ngo 1.22\n\nrequire example.com/lib v1.1.0\n\nreplace example.com/lib v1.0.0 => ../lib1\n\nreplace example.com/lib v1.1.0 => ../lib1\n' >"$TMP/r4/mod1/go.mod"
r4="$( reppairs "$TMP/r4" )"
if [ "$r4" = "mod1/a.go->lib1/lib.go mod2/b.go->lib2/lib.go" ]; then ok "(R4) control: two version-qualified replaces to one directory still answer: $r4"
else no "(R4) got [${r4}] want [mod1/a.go->lib1/lib.go mod2/b.go->lib2/lib.go]"; fi
# R5 (CR #1030): reppairs fails on a failing graph command even when it printed a graph: a stub that prints R2's graph and exits 7
printf '#!/bin/sh\n"%s" "$@"\nexit 7\n' "$BIN" >"$TMP/failbin"; chmod +x "$TMP/failbin"
r5="$( BIN="$TMP/failbin" reppairs "$TMP/r2" )"
if [ "$r5" = "RC=7" ]; then ok "(R5) a graph command exiting 7 after printing a graph is a failure: $r5"
else no "(R5) reppairs accepted a failing graph command: [${r5}]"; fi

echo "=== (W) a go.work names which copy of a module the build uses (#999) ==="
# mkwork DIR: mod-a imports example.com/org/mod-b/pkg/client and calls client.Dial(); mod-b and mod-b-old both declare that module
mkwork(){
    local d="$1" copy; mkdir -p "$d/mod-a/cmd/app" "$d/mod-b/pkg/client" "$d/mod-b-old/pkg/client"
    printf 'module example.com/org/mod-a\n\ngo 1.22\n\nrequire example.com/org/mod-b v0.0.0\n' >"$d/mod-a/go.mod"
    printf 'package main\n\nimport "example.com/org/mod-b/pkg/client"\n\nfunc main() { client.Dial() }\n' >"$d/mod-a/cmd/app/main.go"
    for copy in mod-b mod-b-old; do
        printf 'module example.com/org/mod-b\n\ngo 1.22\n' >"$d/$copy/go.mod"
        printf 'package client\n\nfunc Dial() int { return 1 }\n' >"$d/$copy/pkg/client/client.go"
    done
    printf 'package client\n\ntype Options struct{ Addr string }\n' >"$d/mod-b/pkg/client/options.go"
}
gowork(){ local d="$1"; shift; printf 'go 1.22\n\nuse (\n' >"$d/go.work"; printf '\t%s\n' "$@" >>"$d/go.work"; printf ')\n' >>"$d/go.work"; }
# dialrow DIR FILE [cache dir]: main's row among the callers of FILE's Dial ("RC=<n>" when the command fails)
dialrow(){
    local rc cache=(--no-cache); [ $# -gt 2 ] && cache=(--cache="$3")
    ( cd "$1" && "$BIN" . "${cache[@]}" --callers="$2:Dial" ) >"$TMP/w" 2>/dev/null; rc=$?
    [ "$rc" -eq 0 ] || { printf 'RC=%s' "$rc"; return; }
    sed 's/<!--[^>]*-->//g' "$TMP/w" | grep -o '<s t="[a-z]*" n="main"[^>]*>' | tr '\n' ' '
}
# work_arm ARM DIR PREFIX WHAT: mod-a under PREFIX reaches PREFIX's mod-b, both files, and is a proven caller of its Dial only
work_arm(){
    local arm="$1" d="$2" pre="$3" what="$4" edges want new old
    edges="$( reppairs "$d" )"; want="${pre}mod-a/cmd/app/main.go->${pre}mod-b/pkg/client/client.go ${pre}mod-a/cmd/app/main.go->${pre}mod-b/pkg/client/options.go"
    new="$( dialrow "$d" "${pre}mod-b/pkg/client/client.go" )"; old="$( dialrow "$d" mod-b-old/pkg/client/client.go )"
    if [ "$edges" = "$want" ] && [ -n "$new" ] && [ -z "$old" ] && ! grep -q 'RC=\|via=\|prov=' <<<"$new"; then ok "$arm $what: $edges; proven caller $new"
    else no "$arm $what: edges=[$edges] want=[$want]; callers of mod-b's Dial=[${new:-none}], of mod-b-old's=[${old:-none}]"; fi
}
# declined_arm DIR WHAT: neither copy is chosen, for the import or for the call
declined_arm(){
    local edges new old; edges="$( reppairs "$1" )"
    new="$( dialrow "$1" mod-b/pkg/client/client.go )"; old="$( dialrow "$1" mod-b-old/pkg/client/client.go )"
    if [ -z "$edges$new$old" ]; then ok "(W2) $2: no edge and no caller, as before"
    else no "(W2) $2: edges=[$edges] callers of mod-b's Dial=[$new], of mod-b-old's=[$old]"; fi
}
W="$TMP/w1"; mkwork "$W"
declined_arm "$W" "no go.work"
gowork "$W" ./mod-a;                          declined_arm "$W" "a go.work that uses neither copy"
gowork "$W" ./mod-a ./mod-b ./mod-b-old;      declined_arm "$W" "a go.work that uses both (Go refuses it)"
gowork "$W" ./mod-b;                          declined_arm "$W" "a go.work that leaves the importer's module out"
gowork "$W" ./mod-a ../elsewhere/mod-b;       declined_arm "$W" "a used directory outside the tree"
gowork "$W" ./mod-a ./mod-b;                  work_arm "(W1)" "$W" "" "the used copy answers"
printf '\nreplace example.com/org/mod-b => ../mod-b-old\n' >>"$W/mod-a/go.mod"
work_arm "(W3)" "$W" "" "go.work wins over the importer's go.mod replace"

W="$TMP/w4"; mkwork "$W/mono"; mv "$W/mono/mod-b-old" "$W/mod-b-old"; gowork "$W/mono" ./mod-a ./mod-b
mkdir -p "$W/mod-b-old/cmd/tool"; printf 'package main\n\nimport "example.com/org/mod-b/pkg/client"\n\nfunc tool() { client.Dial() }\n' >"$W/mod-b-old/cmd/tool/tool.go"
work_arm "(W4)" "$W" mono/ "a monorepo's go.work below the crawl root"

W="$TMP/w5"; mkwork "$W"
printf 'go 1.22\n\n// use ./mod-b-old\nuse ./mod-a // the app\nuse "./mod-b"\n' >"$W/go.work"; work_arm "(W5)" "$W" "" "one-line use, a comment and a quoted directory"
printf 'go 1.22\n\nuse (\n\t// ./mod-b-old\n\t"./mod-a"\n\n\t./mod-b/ // the client\n)\n' >"$W/go.work"; work_arm "(W5)" "$W" "" "a block with comments, a quoted directory and a trailing slash"
# a go.work replace is not read: `go build` takes mod-b here, and this tree still declines (under-counts, never guesses)
printf 'go 1.22\n\nuse ./mod-a\n\nreplace example.com/org/mod-b => ./mod-b\n' >"$W/go.work"; declined_arm "$W" "a go.work that names the copy only in a replace"

W="$TMP/w6"; mkwork "$W"; C="$TMP/w6cache"
now="$( dialrow "$W" mod-b/pkg/client/client.go "$C" )/$( dialrow "$W" mod-b-old/pkg/client/client.go "$C" )"
gowork "$W" ./mod-a ./mod-b;     used="$( dialrow "$W" mod-b/pkg/client/client.go "$C" )/$( dialrow "$W" mod-b-old/pkg/client/client.go "$C" )"
gowork "$W" ./mod-a ./mod-b-old; swap="$( dialrow "$W" mod-b/pkg/client/client.go "$C" )/$( dialrow "$W" mod-b-old/pkg/client/client.go "$C" )"
rm "$W/go.work";                 gone="$( dialrow "$W" mod-b/pkg/client/client.go "$C" )/$( dialrow "$W" mod-b-old/pkg/client/client.go "$C" )"
if [ "$now" = / ] && [[ "$used" == "<s "*/ ]] && [[ "$swap" == "/<s "* ]] && [ "$gone" = / ]; then ok "(W6) a cached run follows go.work as it is added, edited and removed"
else no "(W6) cached callers of mod-b's Dial / mod-b-old's: none=[$now] uses mod-b=[$used] uses mod-b-old=[$swap] removed=[$gone]"; fi

# the roots' spelling, and two roots of one name (labelled apart), do not matter
W="$TMP/w7"; mkwork "$W/one"; mkwork "$W/two"; gowork "$W/one" ./mod-a ./mod-b; rm -r "$W/two/mod-a" "$W/two/mod-b-old"
mkdir "$W/x"; cp -r "$W/two" "$W/x/one"
for roots in "one two" "./one $W/two" "$W/one $W/two" "one x/one"; do
    # shellcheck disable=SC2086  # two roots, split on purpose
    ( cd "$W" && "$BIN" $roots --no-cache --callees=main ) 2>/dev/null >"$TMP/w"; rc=$?
    got="$( sed 's/<!--[^>]*-->//g' "$TMP/w" | grep -o '<s t="[a-z]*" n="Dial"[^>]*>' | tr '\n' ' ' )"
    if [ "$rc" -eq 0 ] && grep -qx '<s t="fn" n="Dial" p="\(w7/\)\?one/mod-b/pkg/client/client.go:3"/> ' <<<"$got"; then ok "(W7) roots $roots: main reaches its own root's used copy: $got"
    else no "(W7) roots $roots: rc=$rc, main's Dial=[$got] want the first root's mod-b/pkg/client/client.go:3 alone"; fi
done

W="$TMP/w8"; mkwork "$W"
# shellcheck disable=SC2016  # a literal backquote
printf 'go 1.22\n\nuse ./mod-a\nuse `./mod-b`\n' >"$W/go.work"; declined_arm "$W" "a backquoted directory (Go refuses the file)"
printf "go 1.22\n\nuse ./mod-a\nuse './mod-b'\n" >"$W/go.work"; declined_arm "$W" "a single-quoted directory (Go refuses the file)"
printf 'go 1.22\n\nuse ./mod-a\nuse ./mod-b\nuse "./other\n' >"$W/go.work"; declined_arm "$W" "a quote that never closes (Go refuses the file)"
gowork "$W" ./mod-a ./mod-b '".//mod-b-old"'; declined_arm "$W" "both copies, one with a // inside its quotes (Go refuses it)"
printf "go 1.22 // it's\n\nuse ./mod-a\nuse \".//mod-b\" // the client\n" >"$W/go.work"; work_arm "(W8)" "$W" "" "a // inside a quoted directory"
# mod-b-old holds no pkg/client and mod-a's replace names it: a go.work using both copies leaves the answers of no go.work at all
rm -r "$W/mod-b-old/pkg"; mkdir "$W/mod-b-old/other"; printf 'package other\n' >"$W/mod-b-old/other/other.go"
printf '\nreplace example.com/org/mod-b => ../mod-b-old\n' >>"$W/mod-a/go.mod"
two_copies(){ printf '%s / %s' "$( reppairs "$W" )" "$( dialrow "$W" mod-b/pkg/client/client.go )"; }
gowork "$W" ./mod-a ./mod-b ./mod-b-old; both="$( two_copies )"; rm "$W/go.work"; none="$( two_copies )"
if [ "$both" = "$none" ] && [[ "$both" != *RC=* ]] && [[ "$both" != *'->mod-b/'* ]]; then ok "(W8) two used copies of one module with different packages: as with no go.work [$both]"
else no "(W8) two used copies of one module with different packages: [$both], with no go.work [$none]"; fi

W="$TMP/w9"; mkwork "$W/one"; mv "$W/one/mod-a/cmd" "$W/one/cmd"; mv "$W/one/mod-b-old" "$W/old"; rm -r "$W/one/mod-a"
printf 'module example.com/org/mod-a\n\ngo 1.22\n\nreplace example.com/org/mod-b => ../old\n' >"$W/one/go.mod"
rootpairs(){
    ( cd "$W" && "$BIN" one old --no-cache --deps ) 2>/dev/null >"$TMP/w" || { printf 'RC'; return; }
    sed 's/<!--[^>]*-->//g' "$TMP/w" | grep -o '<f p="[^"]*client/[a-z]*.go"[^>]* afferent="[0-9]*"' | sed 's/<f p="\([^"]*\)".* afferent="\([0-9]*\)"/\1=\2/' | sort | tr '\n' ' '
}
free="$( rootpairs )"; gowork "$W/one" . ./mod-b; used="$( rootpairs )"
if [[ "$free" == *"old/pkg/client/client.go=1"* ]] && [[ "$used" == *"one/mod-b/pkg/client/client.go=1"* ]] && [[ "$used" != *"old/pkg/client/client.go=1"* ]]; then ok "(W9) a replace into a sibling root gives way to go.work: without [$free], with [$used]"
else no "(W9) importers of each client.go: without go.work [$free] want old's =1; with it [$used] want one/mod-b's =1 and old's not"; fi

if [ "$fail" -eq 0 ]; then echo "goidentitycheck: PASS"; else echo "goidentitycheck: FAIL"; fi
exit "$fail"
