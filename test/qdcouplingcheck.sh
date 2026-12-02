#!/usr/bin/env bash
# qdcouplingcheck.sh — #845 QD-COUPLING: the fourteenth --quality-delta kind, `coupling`, with facet="new-cycle" (gates outside
# test scope) and facet="coupling-change" at="file|dir|module" (report-only; cand="1" at |dCa| or |dCe| >= 3).
#
# Every arm is a two-commit range, `--quality-delta=HEAD~1..HEAD --no-cache`, in its own mktemp repo (pt-act's #845 lesson: a
# fixed scan path is one cache key and can measure one tree twice; each arm's path is unique and the cache is off):
#   (A) a new cycle outside test scope: src/x.h -> src/y.h at the base, y.h now includes x.h -> one new-cycle row, gating="1",
#       exit 2.
#   (B) a new cycle inside test scope: test/p.h <-> test/q.h -> a new-cycle row, sev="minor" scope="test", gating 0, exit 0.
#   (C) an existing cycle untouched: src/m.h <-> src/n.h at both commits, an unrelated file edited -> no coupling row. Premise
#       (C2): --deps at the head counts the cyclic files (cyclic_files= >= 1), so (C) saw a cycle and stayed quiet; zero cycles FAILS.
#   (D) a file joins an existing cycle: m <-> n at the base, o.h now sits between them -> one new-cycle row with joined="src/o.h".
#   (E) a Ca jump of 3 at all three levels: three files in three directories newly include lib/hub.h, the repo declares
#       one layer per directory in .ripwire_arch_rules -> at="file" (lib/hub.h ca 0..3 cand="1"), at="dir" (lib ca 0..3
#       cand="1") and at="module" (core ca 0..3 cand="1"). Report-only: gating 0, exit 0. Zero rows at any level FAILS.
#   (F) a file move: lib/u.h -> core/u.h (git mv), its includer's path updated -> an at="dir" row for core, and NO at="file" row
#       for core/u.h: the rename record keeps the file the same unit, so its edges did not change.
#   (G) a Go-only repo: a Go import added -> coupling_unread_for_lang="go" on the root and zero coupling rows (never zeros).
#   (H) determinism: (E) run twice over one repo is byte-identical.
#
#   RIPWIRE_BIN=build/ripwire bash test/qdcouplingcheck.sh   # red on a pre-#845 binary: no coupling rows at all
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"                       # the fixtures are git repos: no inherited GIT_DIR or agent home
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "qdcouplingcheck: BIN=$BIN"

put(){ mkdir -p "$( dirname "$1" )"; printf '%b' "$2" > "$1"; }
commit(){ git add -A >/dev/null && git -c user.name=t -c user.email=t@t commit -qm "$1"; }
qd(){
    local rc=0
    ( cd "$1" || exit 99; TMPDIR="$1.tmp/" "$BIN" . --quality-delta=HEAD~1..HEAD --no-cache --legend=compact > qd.out 2> qd.err ) || rc=$?
    printf '%s\n' "$rc" > "$1/qd.rc"
}
gating(){ grep -o '<quality-delta [^>]*>' "$1/qd.out" | head -1 | grep -o ' gating="[0-9]*"' | grep -o '[0-9]*'; }
rows(){ sed 's/<r /\n<r /g' "$1/qd.out" | grep '^<r kind="coupling"' | sed 's/\/>.*$//'; }
count(){ rows "$1" | grep -cE -- "$2"; }
newRepo(){ local r="$TMP/$1"; mkdir -p "$r" "$r.tmp"; ( cd "$r" && git init -q . ); printf '%s' "$r"; }
rc(){ cat "$1/qd.rc"; }

# ── (A) a new cycle outside test scope ──────────────────────────────────────────────────────────────────
R="$( newRepo a )"; ( cd "$R" && put src/x.h '#include "y.h"\nint x();\n' && put src/y.h 'int y();\n' && commit base \
    && put src/y.h '#include "x.h"\nint y();\n' && commit head ); qd "$R"
nA="$( count "$R" 'facet="new-cycle"[^>]*cycle="src/x.h src/y.h"[^>]*' )"; gA="$( rows "$R" | grep 'facet="new-cycle"' | grep -c 'gating="1"' )"
if [ "$nA" = 1 ] && [ "$gA" = 1 ] && [ "$( rc "$R" )" = 2 ]; then ok "(A) a new src/ cycle is one new-cycle row that gates (exit 2)"
else no "(A) new-cycle rows=$nA gating rows=$gA rc=$( rc "$R" ): $( rows "$R" | head -5 )"; fi

# ── (B) a new cycle inside test scope ───────────────────────────────────────────────────────────────────
R="$( newRepo b )"; ( cd "$R" && put test/p.h '#include "q.h"\nint p();\n' && put test/q.h 'int q();\n' && put src/k.c 'int k() { return 1; }\n' \
    && commit base && put test/q.h '#include "p.h"\nint q();\n' && commit head ); qd "$R"
nB="$( count "$R" 'facet="new-cycle"[^>]*sev="minor"|sev="minor"[^>]*facet="new-cycle"' )"; sB="$( count "$R" 'scope="test"' )"
if [ "$nB" = 1 ] && [ "$sB" = 1 ] && [ "$( gating "$R" )" = 0 ] && [ "$( rc "$R" )" = 0 ]; then ok "(B) a new test/ cycle is reported sev=\"minor\" scope=\"test\" and does not gate"
else no "(B) minor new-cycle rows=$nB scope rows=$sB gating=$( gating "$R" ) rc=$( rc "$R" ): $( rows "$R" | head -5 )"; fi

# ── (C) an existing cycle, untouched ────────────────────────────────────────────────────────────────────
R="$( newRepo c )"; ( cd "$R" && put src/m.h '#include "n.h"\nint m();\n' && put src/n.h '#include "m.h"\nint n();\n' && put src/z.c 'int z() { return 1; }\n' \
    && commit base && put src/z.c 'int z() { return 2; }\n' && commit head ); qd "$R"
cyc="$( cd "$R" && TMPDIR="$R.tmp/" "$BIN" . --deps --no-cache 2>/dev/null | grep -o 'cyclic_files="[0-9]*"' | head -1 | grep -o '[0-9]*' )"
nC="$( rows "$R" | grep -c . )"
if [ "${cyc:-0}" -ge 1 ]; then ok "(C2) premise: --deps at the head lists the existing cycle (cyclic_files=$cyc)"; else no "(C2) premise: --deps lists no cycle (cyclic_files=${cyc:-none})"; fi
if [ "$nC" = 0 ] && [ "$( rc "$R" )" = 0 ]; then ok "(C) an untouched existing cycle has no coupling row"
else no "(C) coupling rows=$nC rc=$( rc "$R" ): $( rows "$R" | head -5 )"; fi

# ── (D) a file joins an existing cycle ──────────────────────────────────────────────────────────────────
R="$( newRepo d )"; ( cd "$R" && put src/m.h '#include "n.h"\nint m();\n' && put src/n.h '#include "m.h"\nint n();\n' && put src/o.h 'int o();\n' \
    && commit base && put src/o.h '#include "m.h"\nint o();\n' && put src/n.h '#include "m.h"\n#include "o.h"\nint n();\n' && commit head ); qd "$R"
nD="$( count "$R" 'facet="new-cycle"[^>]*joined="src/o.h"' )"
if [ "$nD" = 1 ] && [ "$( rc "$R" )" = 2 ]; then ok "(D) a file joining an existing cycle is a new-cycle row with joined=\"src/o.h\" that gates"
else no "(D) joined rows=$nD rc=$( rc "$R" ): $( rows "$R" | head -5 )"; fi

# ── (E) a Ca jump of 3 at file, dir and module level ────────────────────────────────────────────────────
mkE(){
    local R; R="$( newRepo "$1" )"
    ( cd "$R" && put .ripwire_arch_rules 'layer core = lib/\nlayer ui1 = app1/\nlayer ui2 = app2/\nlayer ui3 = app3/\n' && put lib/hub.h 'int hub();\n' \
        && put app1/a.c 'int a() { return 1; }\n' && put app2/b.c 'int b() { return 2; }\n' && put app3/c.c 'int c() { return 3; }\n' && commit base \
        && put app1/a.c '#include "../lib/hub.h"\nint a() { return hub(); }\n' && put app2/b.c '#include "../lib/hub.h"\nint b() { return hub(); }\n' \
        && put app3/c.c '#include "../lib/hub.h"\nint c() { return hub(); }\n' && commit head )
    qd "$R"; printf '%s' "$R"
}
R="$( mkE e )"
fE="$( count "$R" 'sym="lib/hub.h"[^>]*at="file" ca="0[.][.]3"[^>]*cand="1"' )"
dE="$( count "$R" 'sym="lib"[^>]*at="dir" ca="0[.][.]3"[^>]*cand="1"' )"
mE="$( count "$R" 'sym="core"[^>]*at="module" ca="0[.][.]3"[^>]*cand="1"' )"
modE="$( grep -c 'coupling_modules="read"' "$R/qd.out" )"
if [ "$fE" = 1 ]; then ok "(E) at=\"file\": lib/hub.h ca 0..3 cand=\"1\""; else no "(E) file rows=$fE: $( rows "$R" | head -8 )"; fi
if [ "$dE" = 1 ]; then ok "(E) at=\"dir\": lib ca 0..3 cand=\"1\""; else no "(E) dir rows=$dE: $( rows "$R" | head -8 )"; fi
if [ "$mE" = 1 ] && [ "$modE" = 1 ]; then ok "(E) at=\"module\": core ca 0..3 cand=\"1\" from .ripwire_arch_rules (coupling_modules=\"read\")"
else no "(E) module rows=$mE modules-read=$modE: $( rows "$R" | head -8 )"; fi
cE="$( count "$R" 'facet="coupling-change"' )"; majE="$( rows "$R" | grep 'facet="coupling-change"' | grep -vc 'sev="minor"' )"
if [ "$cE" -ge 3 ] && [ "$majE" = 0 ] && [ "$( gating "$R" )" = 0 ] && [ "$( rc "$R" )" = 0 ]; then ok "(E) coupling-change is report-only: $cE rows, all sev=\"minor\", gating=0, exit 0"
else no "(E) coupling-change rows=$cE non-minor=$majE gating=$( gating "$R" ) rc=$( rc "$R" )"; fi

# ── (F) a file move changes the dir rollup, not the file's edges ────────────────────────────────────────
R="$( newRepo f )"; ( cd "$R" && put lib/u.h 'int u();\nint u2();\nint u3();\n' && put app/main.c '#include "../lib/u.h"\nint main() { return u(); }\n' \
    && put core/k.c 'int k() { return 1; }\n' && commit base && git mv lib/u.h core/u.h \
    && put app/main.c '#include "../core/u.h"\nint main() { return u(); }\n' && commit head ); qd "$R"
dF="$( count "$R" 'sym="core"[^>]*at="dir"' )"; fF="$( count "$R" 'sym="core/u.h"[^>]*at="file"' )"
if [ "$dF" = 1 ] && [ "$fF" = 0 ]; then ok "(F) a moved file moves the dir rollup (core) and is no new at=\"file\" row"
else no "(F) core dir rows=$dF core/u.h file rows=$fF: $( rows "$R" | head -6 )"; fi

# ── (G) a Go-only repo: disclosed by name, never zero rows ──────────────────────────────────────────────
R="$( newRepo g )"; ( cd "$R" && put go.mod 'module ex\n\ngo 1.21\n' && put a/a.go 'package a\n\nfunc A() int { return 1 }\n' \
    && put b/b.go 'package b\n\nfunc B() int { return 2 }\n' && commit base \
    && put b/b.go 'package b\n\nimport "ex/a"\n\nfunc B() int { return a.A() }\n' && commit head ); qd "$R"
uG="$( grep -c 'coupling_unread_for_lang="go"' "$R/qd.out" )"; nG="$( rows "$R" | grep -c . )"
if [ "$uG" = 1 ] && [ "$nG" = 0 ]; then ok "(G) a Go-only change: coupling_unread_for_lang=\"go\" and no coupling row"
else no "(G) unread disclosures=$uG coupling rows=$nG: $( head -c 400 "$R/qd.out" )"; fi

# ── (H) determinism ─────────────────────────────────────────────────────────────────────────────────────
R="$( mkE h )"; cp "$R/qd.out" "$TMP/h.first"; qd "$R"
if [ -s "$TMP/h.first" ] && cmp -s "$TMP/h.first" "$R/qd.out"; then ok "(H) (E) run twice is byte-identical"
else no "(H) the two runs differ or are empty: $( diff "$TMP/h.first" "$R/qd.out" | head -5 )"; fi

if [ "$fail" = 0 ]; then echo "qdcouplingcheck: ALL PASS"; exit 0; fi
echo "qdcouplingcheck: SOME FAILED"; exit 1
