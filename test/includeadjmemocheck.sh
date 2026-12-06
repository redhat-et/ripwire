#!/usr/bin/env bash
# includeadjmemocheck.sh — one resolve of the include adjacency per process (L3 INCLUDE-ADJ-MEMO, r1204).
#
# The incident (perf/VERB_PERF_AUDIT_1204.md item 3): six builders asked resolve.h buildPreciseIncludeAdjWithContext for
# the same whole-corpus include graph, each on its own — --expand's sibling lift, DeclHome, importersOfFiles,
# resolveStructuralIncludeAdj, StaticIncludeCoupling and ValueRefIndex's C-chain build — so a warm --for on envoy resolved
# every directive three times and --impact twice (7-26 % of the main thread). The rule now (resolve.h IncludeAdjMemo):
# one build per IngestResult serves every builder; each caller's dedup / lazy-pair / C-chain shape is applied to it.
# RIPWIRE_STATS=1 prints one stderr line per build, so the LAST line's count is the process total:
#     [stats] include_adj adjacency_builds=<n> dedup=<0|1> cchain=<0|1> lazy=<0|1>
#
# Arm classes: [P] positive — RED on the pre-change binary (the counter alone, lane commit parent): it prints 2 builds for
# each of (A)-(C); [C] control — holds on every binary; [N] near miss.
#   (A) FOR     [P] --for whose answer reads both a header static (the C chain) and a root-resolved declaration (DeclHome):
#               one build. [C] its answer still lists the definition.
#   (B) IMPACT  [P] --impact reads the importer tier (lazy pairs) and the C chain: one build.
#   (C) CALLERS [P] --callers builds two ValueRefIndexes over one ingest: one build.
#   (D) ANSWER  [C] the header-static binding (test/headerstaticadjcheck.sh's question) is answered the same from the
#               shared build: the direct and the transitive includer bind, the unrelated file does not; the stats line
#               still names the C-family scope and its directive count.
#   (E) NARROW  [N] a tree whose Python imports outnumber its C includes keeps the narrowed C-chain build (cchain=1): the
#               whole graph is not resolved to answer a question only #include chains decide.
# This is a WORK-COUNT gate, not a timing gate: every number is a pure function of the fixture.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
DIR="$( mktemp -d )"; trap 'rm -rf "$DIR"' EXIT
fail=0
# every verdict is an if/else: a failed write of a PASS line must never print FAIL for an arm that passed (gateexitcheck G2)
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
has(){ if printf '%s' "$1" | grep -qF -- "$2"; then ok "$3"; else no "$3 — missing: $2"; fi; }
hasnt(){ if printf '%s' "$1" | grep -qF -- "$2"; then no "$3 — present: $2"; else ok "$3"; fi; }

echo "includeadjmemocheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN"; exit 1; }

# C: a header static two includers bind (one through table.h), a decl in include/ its definition reaches only through the
# include root, and a small Python package (fewer directives than the C side)
mk(){
    mkdir -p "$1/pkg" "$1/include" "$1/src"
    printf '#ifndef ROW_H\n#define ROW_H\nstatic inline int row_cmp(const void *a, const void *b) { return a == b; }\n#endif\n' >"$1/row.h"
    printf 'int vec_index(void *v, void *x, int (*cmp)(const void *, const void *));\n' >"$1/vec.h"
    printf '#include "row.h"\n' >"$1/table.h"
    printf '#include "row.h"\n#include "vec.h"\nint t1(void *v, void *x) { return vec_index(v, x, row_cmp); }\n' >"$1/t1.c"
    printf '#include "table.h"\n#include "vec.h"\nint t2(void *v, void *x) { return vec_index(v, x, row_cmp); }\n' >"$1/t2.c"
    printf '#include "vec.h"\nint t4(void *v, void *x) { return vec_index(v, x, row_cmp); }\n' >"$1/lone.c"
    printf '#include "vec.h"\nint vec_index(void *v, void *x, int (*cmp)(const void *, const void *)) { return cmp(v, x); }\n' >"$1/vec.c"
    printf 'int api_index(void *v, void *x);\n' >"$1/include/api.h"
    printf '#include "api.h"\nint api_index(void *v, void *x) { return v == x; }\n' >"$1/src/impl.c"
    : >"$1/pkg/__init__.py"
    printf 'def base():\n    return 1\n' >"$1/pkg/b.py"
    printf 'from pkg import b\n\ndef top():\n    return b.base()\n' >"$1/pkg/a.py"
}
mk "$DIR/c"
# (E): the same C side under a Python package with more import directives than the C side has #includes
mk "$DIR/py"
for i in 1 2 3 4 5 6 7 8 9 10 11 12; do printf 'from pkg import b\nfrom pkg import a\n\ndef f%s():\n    return b.base()\n' "$i" >"$DIR/py/pkg/m$i.py"; done

# one run: stdout is the answer, stderr carries the RIPWIRE_STATS lines
# a run that exits non-zero is a FAIL of its own (CodeRabbit #1009 #22: the status was discarded, so a crash after the stats line passed)
run(){ local rc; ( cd "$DIR/$1" && RIPWIRE_STATS=1 "$BIN" . --no-cache "$2" >"$DIR/$3.out" 2>"$DIR/$3.err" ); rc=$?
       if [ "$rc" != 0 ]; then no "($3) $2 exited $rc: $( tail -c 300 "$DIR/$3.err" | tr '\n' ' ' )"; fi; }
builds(){ grep -F '[stats] include_adj adjacency_builds=' "$DIR/$1.err" | tail -1 | sed 's/.*adjacency_builds=\([0-9]*\).*/\1/'; }
one(){ local n; n="$( builds "$1" )"; if [ "$n" = 1 ]; then ok "$2 (adjacency_builds=1)"; else no "$2 — adjacency_builds=${n:-none}, want 1: $( grep -F '[stats] include_adj' "$DIR/$1.err" | tr '\n' ' ' )"; fi; }

echo "[A] --for"
run c "--for=api_index compare rows with vec_index" for
one for "(A1) [P] --for resolves the include adjacency once"
has "$( cat "$DIR/for.out" )" 'api_index' "(A2) [C] the answer still names the root-resolved definition"

echo "[B] --impact"
run c --impact=vec_index impact
one impact "(B1) [P] --impact's importer tier and its C chain share one build"

echo "[C] --callers"
run c --callers=vec_index callers
one callers "(C1) [P] two value indexes over one ingest share one build"

echo "[D] the header-static answer from the shared build"
run c --uses=row_cmp uses
a="$( sed 's/^.*-->//' "$DIR/uses.out" )"
has "$a" '<u role="value" p="t1.c:3"' "(D1) [C] a direct includer binds the header static"
has "$a" '<u role="value" p="t2.c:3"' "(D2) [C] ... and the transitive includer (through table.h)"
hasnt "$a" '<u role="value" p="lone.c:' "(D3) [C] ... and lone.c, which includes only vec.h, does not"
has "$( cat "$DIR/uses.err" )" '[stats] header_static_adj scope=cfamily directives=8 of=9' "(D4) [C] the C-family scope and its directive count are unchanged"

echo "[E] a Python-heavy tree keeps the narrowed C-chain build"
run py --uses=row_cmp pyuses
has "$( cat "$DIR/pyuses.err" )" 'cchain=1' "(E1) [N] the C chain is resolved alone (cchain=1)"
has "$( sed 's/^.*-->//' "$DIR/pyuses.out" )" '<u role="value" p="t2.c:3"' "(E2) [C] ... with the same binding"

if xmllint --noout "$DIR/for.out" 2>/dev/null && xmllint --noout "$DIR/uses.out" 2>/dev/null; then ok "(X) [C] well-formed XML"; else no "(X) xmllint rejects an answer"; fi

if [ "$fail" = 0 ]; then echo "includeadjmemocheck: ALL PASS"; else echo "includeadjmemocheck: FAIL"; fi
exit "$fail"
