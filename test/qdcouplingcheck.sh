#!/usr/bin/env bash
# qdcouplingcheck.sh — #845 QD-COUPLING: the fourteenth --quality-delta kind, `coupling`, with facet="new-cycle" (gates outside
# test scope) and facet="coupling-change" at="class|file|dir" (report-only; cand="1" at |dCa| or |dCe| >= 3).
#
# Every arm is a two-commit range, `--quality-delta=HEAD~1..HEAD --no-cache`, in its own mktemp repo (pt-act's #845 lesson: a
# fixed scan path is one cache key and can measure one tree twice; each arm's path is unique and the cache is off):
#   (A) a new cycle outside test scope: src/x.h -> src/y.h at the base, y.h now includes x.h -> one new-cycle row, gating="1",
#       exit 2.
#   (B) a new cycle inside test scope: test/p.h <-> test/q.h -> a new-cycle row, sev="minor" scope="test", gating 0, exit 0.
#   (C) an existing cycle untouched: src/m.h <-> src/n.h at both commits, an unrelated file edited -> no coupling row. Premise
#       (C2): --deps at the head counts the cyclic files (cyclic_files= >= 1), so (C) saw a cycle and stayed quiet; zero cycles FAILS.
#   (D) a file joins an existing cycle: m <-> n at the base, o.h now sits between them -> one new-cycle row with joined="src/o.h".
#   (E) a Ca jump of 3 at file and dir level: three files in three directories newly include lib/hub.h -> at="file"
#       (lib/hub.h ca 0..3 cand="1") and at="dir" (lib ca 0..3 cand="1"). Report-only: gating 0, exit 0. Zero rows at any
#       level FAILS. A .ripwire_arch_rules in the fixture is ignored (owner 12-03: no file to keep): no at="module" row.
#   (F) a file move: lib/u.h -> core/u.h (git mv), its includer's path updated -> an at="dir" row for core, and NO at="file" row
#       for core/u.h: the rename record keeps the file the same unit, so its edges did not change.
#   (G) a Go-only repo: a Go import added -> coupling_unread_for_lang="go" on the root and zero coupling rows (never zeros).
#   (G2) a C + Go repo, only a C body edited: no coupling row and no coupling_unread_for_lang (red before #990 fix round 1, when
#        it rode every answer); (G3) a coupling row in the same repo carries it; (G4) only the Go file edited: no row, still named.
#   (H) determinism: (E) run twice over one repo is byte-identical.
# at="class" (owner 12-02: the primary level, in PR1), each red on main AND on the pre-class lane binary:
#   (I) a method gains calls into another type -> that type's row: ce 0..1, cbo 0..1. C++ with the class in a .h and the
#       method defined out of line in a .cpp (the owner is found by the type's unique name), then Python, TypeScript (a method
#       with no scope: the owner is the type whose span holds it) and Rust (an impl block).
#   (J) another type starts calling this one -> its row: ca 1..2.
#   (K) a NEW type that calls an existing one gets no class row; premise: the existing callee's row is there (ca 0..1).
#   (L) a call whose receiver is unproven (via="name": an untyped parameter) does not count: no class row for the caller,
#       and the root says coupling_class_unproven_edges="1"; premise: --callees shows the edge as via="name".
#   (M) three types newly call one -> ca 0..3 cand="1".
#   (N) determinism ((M) twice, byte-identical), --legend=full well-formed XML, and legend coverage: cbo= and rfc= are defined in the full legend and in
#       the compact one.
# no rules file is read (owner 12-03: a repo declares nothing; at="module" is gone — the history backtest found no module boundary with lift):
#   (O) coupling rows and no coupling_modules attribute; the at= reading is class|file|dir and names no rules file.
#   (P) a malformed .ripwire_arch_rules changes nothing: the answer is byte-identical to the same repo without the file.
# the cached coupling record (external input, VALIDATEd on read; this arm keeps the cache ON in a private XDG_CACHE_HOME):
#   (Q) a HEAD blob whose class record holds zero class ids gains one class edge (0 -> 1), forged by structure with
#       test/lib/qsnapblob.py: the blob is refused (the cache-corrupt alert, a cold recompute, output byte-identical to a
#       cold cache) instead of indexing a zero-entry class table (a crash before CR #995 round 2). Premise: the forge fed
#       one edge (class_edges_fed=1); zero FAILS.
#   (R) a HEAD blob whose first directory record counts more abstract types than types, or a ca equal to the directory count
#       (forged the same way), is refused likewise, never formatted as an abstractness above 1 (CR #995 round 3).
#   (S) a HEAD blob whose first class id lost its "path\x1fname" separator is refused likewise (a rename re-spelling took
#       substr( npos ): out_of_range, terminate). Premise for (R)/(S): the forge printed its one-record line; zero FAILS.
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
nA="$( count "$R" 'facet="new-cycle"[^>]*cycle="src/x.h, src/y.h"[^>]*' )"; gA="$( rows "$R" | grep 'facet="new-cycle"' | grep -c 'gating="1"' )"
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
cyc="$( cd "$R" && TMPDIR="$R.tmp/" "$BIN" . --deps --no-cache 2>/dev/null | grep -o 'cyclic_files="[0-9]*"' | head -1 | grep -o '[0-9]*' )"   # status: the (C2) premise needs cyclic_files >= 1
nC="$( rows "$R" | grep -c . )"
if [ "${cyc:-0}" -ge 1 ]; then ok "(C2) premise: --deps at the head lists the existing cycle (cyclic_files=$cyc)"; else no "(C2) premise: --deps lists no cycle (cyclic_files=${cyc:-none})"; fi
# the absence needs an answer: a crashed or silent binary prints no <quality-delta root and must not pass here
if [ "$nC" = 0 ] && [ "$( rc "$R" )" = 0 ] && grep -q '<quality-delta ' "$R/qd.out"; then ok "(C) an untouched existing cycle has no coupling row"
else no "(C) coupling rows=$nC rc=$( rc "$R" ) answered=$( grep -c '<quality-delta ' "$R/qd.out" 2>/dev/null ): $( rows "$R" | head -5 )"; fi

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
mE="$( count "$R" 'at="module"' )"; modE="$( grep -c 'coupling_modules' "$R/qd.out" )"
if [ "$fE" = 1 ]; then ok "(E) at=\"file\": lib/hub.h ca 0..3 cand=\"1\""; else no "(E) file rows=$fE: $( rows "$R" | head -8 )"; fi
if [ "$dE" = 1 ]; then ok "(E) at=\"dir\": lib ca 0..3 cand=\"1\""; else no "(E) dir rows=$dE: $( rows "$R" | head -8 )"; fi
if [ "$mE" = 0 ] && [ "$modE" = 0 ] && [ "$fE" = 1 ]; then ok "(E) the fixture's .ripwire_arch_rules is not read: no at=\"module\" row, no coupling_modules attribute"
else no "(E) module rows=$mE coupling_modules mentions=$modE: $( rows "$R" | head -8 )"; fi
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
# no go.mod: nothing places ex/a in the tree, so the import draws no edge (a go.mod would: resolve.h appendGoPackageEdges)
R="$( newRepo g )"; ( cd "$R" && put a/a.go 'package a\n\nfunc A() int { return 1 }\n' \
    && put b/b.go 'package b\n\nfunc B() int { return 2 }\n' && commit base \
    && put b/b.go 'package b\n\nimport "ex/a"\n\nfunc B() int { return a.A() }\n' && commit head ); qd "$R"
uG="$( grep -c 'coupling_unread_for_lang="go"' "$R/qd.out" )"; nG="$( rows "$R" | grep -c . )"
if [ "$uG" = 1 ] && [ "$nG" = 0 ]; then ok "(G) a Go-only change: coupling_unread_for_lang=\"go\" and no coupling row"
else no "(G) unread disclosures=$uG coupling rows=$nG: $( head -c 400 "$R/qd.out" )"; fi

# ── (G2)-(G4) a C + Go repo: coupling_unread_for_lang= sits beside a coupling row, or names a touched unread language ─
# (owner 12-03, #990 fix round 1: moved out of the always-on root group, so a clean answer pays nothing). (G2) is red on the
# pre-move binary (it printed the attribute on every answer of a repo holding a Go file); (G3)/(G4) keep the disclosure.
mkCG(){ local r; r="$( newRepo "$1" )"; ( cd "$r" && put lib/u.h 'int u();\n' && put app/m.c '#include "../lib/u.h"\nint m() { return u(); }\n' \
    && put g/g.go 'package g\n\nfunc G() int { return 1 }\n' && commit base ); printf '%s' "$r"; }
isQd(){ grep -c '<quality-delta schema=' "$1/qd.out"; }
R="$( mkCG g2 )"; ( cd "$R" && put app/m.c '#include "../lib/u.h"\nint m() { return u() + 1; }\n' && commit head ); qd "$R"
uG2="$( grep -c 'coupling_unread_for_lang=' "$R/qd.out" )"; nG2="$( rows "$R" | grep -c . )"; qG2="$( isQd "$R" )"
if [ "$qG2" = 1 ] && [ "$uG2" = 0 ] && [ "$nG2" = 0 ]; then ok "(G2) a C body edit beside an untouched Go file: no coupling row, no coupling_unread_for_lang"
else no "(G2) answers=$qG2 unread disclosures=$uG2 coupling rows=$nG2 (want 1 0 0): $( head -c 400 "$R/qd.out" )"; fi
R="$( mkCG g3 )"; ( cd "$R" && put app/n.c '#include "../lib/u.h"\nint n() { return u(); }\n' && commit head ); qd "$R"
uG3="$( grep -c 'coupling_unread_for_lang="go"' "$R/qd.out" )"; nG3="$( count "$R" 'sym="lib/u.h"[^>]*at="file"' )"
if [ "$nG3" = 1 ] && [ "$uG3" = 1 ]; then ok "(G3) a coupling row (lib/u.h ca 1..2) carries coupling_unread_for_lang=\"go\" beside it"
else no "(G3) lib/u.h file rows=$nG3 unread disclosures=$uG3 (want 1 1): $( rows "$R" | head -4 )"; fi
R="$( mkCG g4 )"; ( cd "$R" && put g/g.go 'package g\n\nfunc G() int { return 2 }\n' && commit head ); qd "$R"
uG4="$( grep -c 'coupling_unread_for_lang="go"' "$R/qd.out" )"; nG4="$( rows "$R" | grep -c . )"; qG4="$( isQd "$R" )"
if [ "$qG4" = 1 ] && [ "$uG4" = 1 ] && [ "$nG4" = 0 ]; then ok "(G4) only a Go file changed: no coupling row, and coupling_unread_for_lang=\"go\" still says unknown"
else no "(G4) answers=$qG4 unread disclosures=$uG4 coupling rows=$nG4 (want 1 1 0): $( head -c 400 "$R/qd.out" )"; fi

# ── (H) determinism ─────────────────────────────────────────────────────────────────────────────────────
R="$( mkE h )"; cp "$R/qd.out" "$TMP/h.first"; qd "$R"
if [ -s "$TMP/h.first" ] && cmp -s "$TMP/h.first" "$R/qd.out"; then ok "(H) (E) run twice is byte-identical"
else no "(H) the two runs differ or are empty: $( diff "$TMP/h.first" "$R/qd.out" | head -5 )"; fi

# ── at="class" ───────────────────────────────────────────────────────────────────────────────────────────
classRow(){ count "$1" "sym=\"$2\"[^>]*at=\"class\"[^>]*$3"; }

# (I) C++: Cache's out-of-line look() starts calling Store::get through a member
R="$( newRepo icpp )"; ( cd "$R" && put src/store.h 'class Store { public: int get( int k ); };\n' \
    && put src/store.cpp '#include "store.h"\nint Store::get( int k ) { return k; }\n' \
    && put src/cache.h 'class Cache { public: int look( int k ); };\n' && put src/cache.cpp '#include "cache.h"\nint Cache::look( int k ) { return k; }\n' \
    && commit base && put src/cache.h '#include "store.h"\nclass Cache { public: int look( int k ); Store store; };\n' \
    && put src/cache.cpp '#include "cache.h"\nint Cache::look( int k ) { return store.get( k ); }\n' && commit head ); qd "$R"
nI="$( classRow "$R" Cache 'ce="0[.][.]1"[^>]*cbo="0[.][.]1"' )"
if [ "$nI" = 1 ] && [ "$( rc "$R" )" = 0 ]; then ok "(I) C++ out-of-line: Cache at=\"class\" ce 0..1 cbo 0..1, report-only"
else no "(I) C++ Cache class rows=$nI rc=$( rc "$R" ): $( rows "$R" | head -6 )"; fi

# (I) Python
R="$( newRepo ipy )"; ( cd "$R" && put app/m.py 'class Store:\n    def get(self, k):\n        return k\n\n\nclass Cache:\n    def look(self, k):\n        return k\n' \
    && commit base && put app/m.py 'class Store:\n    def get(self, k):\n        return k\n\n\nclass Cache:\n    def __init__(self):\n        self.store = Store()\n\n    def look(self, k):\n        return self.store.get(k)\n' \
    && commit head ); qd "$R"
nI="$( classRow "$R" Cache 'ce="0[.][.]1"[^>]*cbo="0[.][.]1"' )"
if [ "$nI" = 1 ]; then ok "(I) Python: Cache at=\"class\" ce 0..1 cbo 0..1"; else no "(I) Python Cache class rows=$nI: $( rows "$R" | head -6 )"; fi

# (I) TypeScript (methods carry no scope: the owner is the type whose span holds them)
R="$( newRepo its )"; ( cd "$R" && put app/m.ts 'export class Store {\n  get(k: string): string { return k; }\n}\nexport class Cache {\n  look(k: string): string { return k; }\n}\n' \
    && commit base && put app/m.ts 'export class Store {\n  get(k: string): string { return k; }\n}\nexport class Cache {\n  private store: Store = new Store();\n  look(k: string): string { return this.store.get(k); }\n}\n' \
    && commit head ); qd "$R"
nI="$( classRow "$R" Cache 'ce="0[.][.]1"[^>]*cbo="0[.][.]1"' )"
if [ "$nI" = 1 ]; then ok "(I) TypeScript: Cache at=\"class\" ce 0..1 cbo 0..1"; else no "(I) TypeScript Cache class rows=$nI: $( rows "$R" | head -6 )"; fi

# (I) Rust (impl blocks)
R="$( newRepo irs )"; ( cd "$R" && put Cargo.toml '[package]\nname = "c"\nversion = "0.1.0"\n' \
    && put src/lib.rs 'pub struct Store {}\nimpl Store { pub fn get(&self, k: u32) -> u32 { k } }\npub struct Cache { pub n: u32 }\nimpl Cache { pub fn look(&self, k: u32) -> u32 { k } }\n' \
    && commit base && put src/lib.rs 'pub struct Store {}\nimpl Store { pub fn get(&self, k: u32) -> u32 { k } }\npub struct Cache { store: Store }\nimpl Cache { pub fn look(&self, k: u32) -> u32 { self.store.get(k) } }\n' \
    && commit head ); qd "$R"
nI="$( classRow "$R" Cache 'ce="0[.][.]1"[^>]*cbo="0[.][.]1"' )"
if [ "$nI" = 1 ]; then ok "(I) Rust: Cache at=\"class\" ce 0..1 cbo 0..1"; else no "(I) Rust Cache class rows=$nI: $( rows "$R" | head -6 )"; fi

# (J) a second type starts calling Store
R="$( newRepo j )"; ( cd "$R" && put src/s.h 'class Store { public: int get( int k ) { return k; } };\nclass Cache { public: Store s; int look( int k ) { return s.get( k ); } };\nclass Report { public: int show( int k ) { return k; } };\n' \
    && commit base && put src/s.h 'class Store { public: int get( int k ) { return k; } };\nclass Cache { public: Store s; int look( int k ) { return s.get( k ); } };\nclass Report { public: Store s; int show( int k ) { return s.get( k ); } };\n' \
    && commit head ); qd "$R"
nJ="$( classRow "$R" Store 'ca="1[.][.]2"' )"
if [ "$nJ" = 1 ]; then ok "(J) Report starts calling Store: Store at=\"class\" ca 1..2"; else no "(J) Store ca rows=$nJ: $( rows "$R" | head -6 )"; fi

# (K) a new type: no row of its own; the existing type it calls has one
R="$( newRepo k )"; ( cd "$R" && put src/s.h 'class Store { public: int get( int k ) { return k; } };\n' && commit base \
    && put src/s.h 'class Store { public: int get( int k ) { return k; } };\nclass Fresh { public: Store s; int use( int k ) { return s.get( k ); } };\n' && commit head ); qd "$R"
pK="$( classRow "$R" Store 'ca="0[.][.]1"' )"; nK="$( count "$R" 'sym="Fresh"[^>]*at="class"' )"
if [ "$pK" = 1 ]; then ok "(K) premise: the existing callee Store has its row (ca 0..1)"; else no "(K) premise: Store rows=$pK: $( rows "$R" | head -6 )"; fi
if [ "$pK" = 1 ] && [ "$nK" = 0 ]; then ok "(K) the new type Fresh has no class row"; else no "(K) Fresh class rows=$nK (premise rows=$pK)"; fi

# (L) a by-name call does not count, and is disclosed
R="$( newRepo l )"; ( cd "$R" && put app/m.py 'class Gear:\n    def frob(self):\n        return 1\n\n\nclass Runner:\n    def run(self, x):\n        return 0\n\n\nclass Owner:\n    def go(self):\n        return 0\n' \
    && commit base && put app/m.py 'class Gear:\n    def frob(self):\n        return 1\n\n\nclass Runner:\n    def run(self, x):\n        return x.frob()\n\n\nclass Owner:\n    def __init__(self):\n        self.g = Gear()\n\n    def go(self):\n        return self.g.frob()\n' \
    && commit head ); qd "$R"
pL="$( cd "$R" && TMPDIR="$R.tmp/" "$BIN" . --callees=run --no-cache 2>/dev/null | grep -c 'n="Gear.frob"[^>]*via="name"' )"   # status: the (L) premise needs the edge
nL="$( count "$R" 'sym="Runner"[^>]*at="class"' )"; oL="$( classRow "$R" Owner 'ce="0[.][.]1"' )"; dL="$( grep -c 'coupling_class_unproven_edges="1"' "$R/qd.out" )"
if [ "$pL" -ge 1 ]; then ok "(L) premise: Runner.run -> Gear.frob is a via=\"name\" edge"; else no "(L) premise: no via=\"name\" edge seen (count=$pL)"; fi
if [ "$pL" -ge 1 ] && [ "$nL" = 0 ] && [ "$oL" = 1 ] && [ "$dL" = 1 ]; then ok "(L) the by-name call adds no Runner row; Owner's proven call does; the root says coupling_class_unproven_edges=\"1\""
else no "(L) Runner rows=$nL Owner rows=$oL disclosure=$dL: $( rows "$R" | head -6 ) $( grep -o '<quality-delta [^>]*>' "$R/qd.out" | head -1 )"; fi

# (M) a Ca jump of 3 at class level
mkM(){
    local R; R="$( newRepo "$1" )"
    ( cd "$R" && put src/s.h 'class Store { public: int get( int k ) { return k; } };\nclass A { public: int f( int k ) { return k; } };\nclass B { public: int f( int k ) { return k; } };\nclass C { public: int f( int k ) { return k; } };\n' \
        && commit base && put src/s.h 'class Store { public: int get( int k ) { return k; } };\nclass A { public: Store s; int f( int k ) { return s.get( k ); } };\nclass B { public: Store s; int f( int k ) { return s.get( k ); } };\nclass C { public: Store s; int f( int k ) { return s.get( k ); } };\n' \
        && commit head ); qd "$R"; printf '%s' "$R"
}
R="$( mkM m )"
nM="$( classRow "$R" Store 'ca="0[.][.]3"[^>]*cand="1"' )"
if [ "$nM" = 1 ] && [ "$( gating "$R" )" = 0 ]; then ok "(M) three new callers: Store at=\"class\" ca 0..3 cand=\"1\", gating 0"; else no "(M) Store cand rows=$nM gating=$( gating "$R" ): $( rows "$R" | head -6 )"; fi
firstAt="$( rows "$R" | grep 'facet="coupling-change"' | head -1 | grep -o 'at="[a-z]*"' )"
if [ "$firstAt" = 'at="class"' ]; then ok "(M) class rows lead the coupling-change rows"; else no "(M) the first coupling-change row is $firstAt"; fi

# (N) determinism + legend coverage
cp "$R/qd.out" "$TMP/m.first"; qd "$R"
if [ "$nM" = 1 ] && cmp -s "$TMP/m.first" "$R/qd.out"; then ok "(N) (M) run twice is byte-identical, class row included"; else no "(N) the two runs differ or carry no class row (rows=$nM): $( diff "$TMP/m.first" "$R/qd.out" | head -4 )"; fi
( cd "$R" && TMPDIR="$R.tmp/" "$BIN" . --quality-delta=HEAD~1..HEAD --no-cache --legend=full > "$TMP/n.full" 2>/dev/null )   # status: (N) needs both legend sentences
full="$( grep -o '<!--.*-->' "$TMP/n.full" | tr -d '\n' )"
nF="$( printf '%s' "$full" | grep -c 'cbo= the coupled' )"; nR="$( printf '%s' "$full" | grep -c 'rfc= its methods' )"; nC="$( grep -c 'cbo=/rfc=' "$R/qd.out" )"
if [ "$nF" = 1 ] && [ "$nR" = 1 ] && [ "$nC" = 1 ]; then ok "(N) cbo= and rfc= are defined in the full and the compact legend"; else no "(N) full cbo=$nF rfc=$nR compact=$nC"; fi
# a legend sentence sits inside <!-- -->, where a double dash (a flag name) makes the answer ill-formed XML
nFR="$( grep -c '<r kind="coupling"' "$TMP/n.full" )"
if [ "$nFR" -ge 1 ] && xmllint --noout "$TMP/n.full" 2>/dev/null; then ok "(N) --legend=full over a coupling row is well-formed XML"
else no "(N) --legend=full coupling answer: rows=$nFR, xmllint: $( xmllint --noout "$TMP/n.full" 2>&1 | head -2 )"; fi

# ── no rules file is read ─────────────────────────────────────────────────────────────────────────────────
# (O) coupling rows, no coupling_modules attribute, the at= reading names no file
R="$( mkM o )"
nO="$( grep -c 'coupling_modules\|ripwire_arch_rules\|arch-init' "$R/qd.out" )"; hO="$( grep -c 'at=class|file|dir: what a coupling-change row counts over' "$R/qd.out" )"
if [ "$( rows "$R" | grep -c . )" -ge 1 ] && [ "$nO" = 0 ] && [ "$hO" = 1 ]; then ok "(O) no coupling_modules attribute, no rules file named; the at= reading is class|file|dir"
else no "(O) coupling_modules/rules-file mentions=$nO at= reading=$hO rows=$( rows "$R" | grep -c . )"; fi

# (P) a malformed .ripwire_arch_rules changes no byte (the same two commits with and without it)
mkP(){
    local R; R="$( newRepo "$1" )"
    ( cd "$R" && { [ "$2" = with ] && put .ripwire_arch_rules 'layer core = lib/\nlayr ui = app/\n' || true; } && put lib/hub.h 'int hub();\n' \
        && put app/a.c 'int a() { return 1; }\n' && commit base && put app/a.c '#include "../lib/hub.h"\nint a() { return hub(); }\n' && commit head )
    qd "$R"; printf '%s' "$R"
}
P1="$( mkP p1 with )"; P2="$( mkP p2 without )"
nP="$( rows "$P1" | grep -c . )"
# the two repos' commits differ (one tree holds the file), so the resolved shas are masked before the compare
unsha(){ sed -E 's/(base_ref|target_ref)="[0-9a-f]{40}"/\1="SHA"/g' "$1/qd.out" > "$1/qd.norm"; }
unsha "$P1"; unsha "$P2"
if [ "$nP" -ge 1 ] && cmp -s "$P1/qd.norm" "$P2/qd.norm"; then ok "(P) a malformed .ripwire_arch_rules is not read: $nP coupling rows, byte-identical (shas masked) to the repo without it"
else no "(P) rows=$nP; with/without differ: $( diff "$P1/qd.norm" "$P2/qd.norm" | cut -c1-300 | head -4 )"; fi

# ── the cached coupling record ───────────────────────────────────────────────────────────────────────────
# (Q) an edge into a zero-entry class index is refused on read, never indexed
R="$( newRepo q )"; mkdir -p "$TMP/q.xdg" "$TMP/q.cold"
qrun(){ ( cd "$R" && env -u TMPDIR XDG_CACHE_HOME="$1" "$BIN" . --quality-delta --legend=compact ); }
( cd "$R" && put src/a.c 'int a( int k ) { return k; }\n' && put src/b.c 'int b( int k ) { return k + 1; }\n' && commit base \
    && put src/b.c 'int b( int k ) { return k + 2; }\n' )   # a working-tree edit: the HEAD side is archived, and cached
qrun "$TMP/q.xdg" > /dev/null 2>&1
QSHA="$( git -C "$R" rev-parse HEAD )"
QKEY="$( python3 -c 'import sys
h=14695981039346656037
for c in sys.argv[1].encode(): h=((h^c)*1099511628211)&((1<<64)-1)
print("%016x"%h)' "$QSHA" )"
QF="$( find "$TMP/q.xdg/ripwire" -maxdepth 2 -type f -name "ripwire-qsnap-*-$QKEY.bin" 2>/dev/null | head -1 )"
fedQ="$( [ -n "$QF" ] && python3 "$ROOT/test/lib/qsnapblob.py" class-edge-forge "$QF" "$QSHA" "$TMP/q.forged" )"
if [ "$fedQ" = class_edges_fed=1 ]; then ok "(Q) premise: the forge fed one class edge into the HEAD blob's zero-entry class record"
else no "(Q) premise: no edge fed (blob '${QF:-none}': $fedQ) — the refusal arm would be vacuous"; fi
cp "$TMP/q.forged" "$QF" 2>/dev/null
qrun "$TMP/q.xdg" > "$TMP/q.out" 2> "$TMP/q.err"; rcQ=$?
qrun "$TMP/q.cold" > "$TMP/q.coldout" 2> /dev/null; rcQC=$?
if [ "$fedQ" = class_edges_fed=1 ] && [ "$rcQ" = "$rcQC" ] && [ "$rcQ" -lt 128 ] && cmp -s "$TMP/q.coldout" "$TMP/q.out" && grep -q 'HEAD Snapshot cache corrupt' "$TMP/q.err"
then ok "(Q) the forged record is refused: the corrupt-cache alert, output byte-identical to a cold cache (exit $rcQ)"
else no "(Q) forged exit=$rcQ cold exit=$rcQC alert=$( grep -c 'cache corrupt' "$TMP/q.err" ): $( diff "$TMP/q.coldout" "$TMP/q.out" | head -3 )"; fi

# forgedRefused ARM REPO FORGE PREMISE WHAT: archive REPO's HEAD blob into a fresh cache, forge one record of it with
# test/lib/qsnapblob.py FORGE, rerun. PASS only when the forge printed PREMISE (zero forged FAILS: the refusal would be vacuous)
# and the forged run raised the corrupt-cache alert with output byte-identical to a cold cache.
qrunIn(){ ( cd "$1" && env -u TMPDIR XDG_CACHE_HOME="$2" "$BIN" . --quality-delta --legend=compact ); }
forgedRefused(){
    local arm="$1" repo="$2" forge="$3" premise="$4" what="$5" x="$TMP/forge-$3" sha key blob fed rc coldrc
    mkdir -p "$x.xdg" "$x.cold"
    qrunIn "$repo" "$x.cold" > "$x.coldout" 2> /dev/null; coldrc=$?
    qrunIn "$repo" "$x.xdg" > /dev/null 2>&1
    sha="$( git -C "$repo" rev-parse HEAD )"
    key="$( python3 -c 'import sys
h=14695981039346656037
for c in sys.argv[1].encode(): h=((h^c)*1099511628211)&((1<<64)-1)
print("%016x"%h)' "$sha" )"
    blob="$( find "$x.xdg/ripwire" -maxdepth 2 -type f -name "ripwire-qsnap-*-$key.bin" 2>/dev/null | head -1 )"
    fed="$( [ -n "$blob" ] && python3 "$ROOT/test/lib/qsnapblob.py" "$forge" "$blob" "$sha" "$x.forged" )"
    if [ "$fed" = "$premise" ]; then ok "($arm) premise: $what ($premise)"
    else no "($arm) premise: nothing forged (blob '${blob:-none}': $fed) — the refusal arm would be vacuous"; return 0; fi
    cp "$x.forged" "$blob"
    qrunIn "$repo" "$x.xdg" > "$x.out" 2> "$x.err"; rc=$?
    if [ "$rc" = "$coldrc" ] && [ "$rc" -lt 128 ] && cmp -s "$x.coldout" "$x.out" && grep -q 'HEAD Snapshot cache corrupt' "$x.err"
    then ok "($arm) the forged record is refused: the corrupt-cache alert, output byte-identical to a cold cache (exit $rc)"
    else no "($arm) forged exit=$rc cold exit=$coldrc alert=$( grep -c 'cache corrupt' "$x.err" ): $( diff "$x.coldout" "$x.out" | head -3 )"; fi
}

# (R) directory records that claim what no directory can: refused on read, never formatted (an abstractness above 1, a ca/ce
#     past the directory count)
forgedRefused R "$R" dir-abstract-forge dir_abstract_over_total=1 "the first directory record counts abstractTypes = totalTypes + 1"
forgedRefused R "$R" dir-ca-forge dir_ca_at_count=1 "the first directory record's ca equals the directory count"

# (S) a cached class id without its "path\x1fname" separator is refused on read (the rename re-spelling took substr( npos ))
R="$( newRepo s )"
( cd "$R" && put src/w.h 'struct W\n{\n    int f( int k );\n};\n' && put src/w.cpp '#include "w.h"\nint W::f( int k ) { return k; }\n' && commit base \
    && put src/w.cpp '#include "w.h"\nint W::f( int k ) { return k + 1; }\n' )   # a working-tree edit: the HEAD side is archived, and cached
forgedRefused S "$R" class-id-forge class_id_separator_dropped=1 "the HEAD blob's first class id lost its separator"

# (T) --scope=src/ keeps a new src/ cycle in scope (COUPLING-SCOPE-PATH): a file-unit row carries its file as the path --scope
#     matches. Red before: path="" sent the gating new-cycle row out of every scope (exit 0, scoped-out-gating="1"). The rows
#     print no p= (sym= is the file; there is no line). Premise: the unscoped run of the same range has the gating row; zero FAILS.
R="$( newRepo t )"; ( cd "$R" && put src/x.h '#include "y.h"\nint x();\n' && put src/y.h 'int y();\n' && put lib/z.h 'int z();\n' && commit base \
    && put src/y.h '#include "x.h"\nint y();\n' && commit head )
qd "$R"; tPre="$( rows "$R" | grep 'facet="new-cycle"' | grep -c 'gating="1"' )"
if [ "$tPre" = 1 ]; then ok "(T) premise: unscoped, the new src/ cycle is one gating row"
else no "(T) premise: unscoped gating new-cycle rows=$tPre — the scope arm would be vacuous"; fi
( cd "$R" && TMPDIR="$R.tmp/" "$BIN" . --quality-delta=HEAD~1..HEAD --scope=src/ --no-cache --legend=compact > qd.out 2> qd.err ); tRc=$?
tIn="$( rows "$R" | grep 'facet="new-cycle"' | grep -c 'gating="1"' )"
tFile="$( count "$R" 'at="file"' )"; tLoc="$( rows "$R" | grep -c ' p=' )"
if [ "$tPre" = 1 ] && [ "$tIn" = 1 ] && [ "$tRc" = 2 ] && [ "$tFile" = 2 ] && [ "$tLoc" = 0 ] && ! grep -q 'scoped-out-gating="[1-9]' "$R/qd.out"
then ok "(T) --scope=src/ keeps the new cycle and both file rows in scope; it gates (exit 2); no p= on a file-unit row"
else no "(T) scoped: gating new-cycle=$tIn rc=$tRc file rows=$tFile p= rows=$tLoc scoped-out-gating=$( grep -o 'scoped-out-gating="[0-9]*"' "$R/qd.out" )"; fi
( cd "$R" && TMPDIR="$R.tmp/" "$BIN" . --quality-delta=HEAD~1..HEAD --scope=lib/ --no-cache --legend=compact > qd.out 2> qd.err ); tRc=$?
if [ "$tPre" = 1 ] && [ "$tRc" = 0 ] && grep -q 'scoped-out-gating="1"' "$R/qd.out"
then ok "(T) --scope=lib/ still scopes the src/ cycle out (exit 0, scoped-out-gating=\"1\")"
else no "(T) --scope=lib/: rc=$tRc $( grep -o 'scoped-out[^ ]*' "$R/qd.out" | tr '\n' ' ' )"; fi

if [ "$fail" = 0 ]; then echo "qdcouplingcheck: ALL PASS"; exit 0; fi
echo "qdcouplingcheck: SOME FAILED"; exit 1
