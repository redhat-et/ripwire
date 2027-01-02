#!/usr/bin/env bash
# qdcycletypecheck.sh — #995 CYCLE-TYPECHECK-EXCLUDE: --quality-delta's coupling new-cycle facet judges import CYCLES on runtime
# module-level edges only. A Python import found only under an `if TYPE_CHECKING:` (or `typing.TYPE_CHECKING`) arm, or only inside
# a function or method body, is the standard way to break an import cycle at runtime, so it does not close one (the coupling
# backtest on textual: 16 of 42 new-cycle flags were closed that way, all 12 labeled ones NOISE). The edge stays in --deps,
# navigation and co-change. The root discloses the set-aside edges: coupling_deferred_edges=N, only when N is nonzero.
#
# Every arm is a two-commit range, `--quality-delta=HEAD~1..HEAD --no-cache`, in its own mktemp repo. Base: pkg/x/a.py imports
# pkg/y/b.py at module level (two areas: COUPLING-NARROW-A prints a new-cycle row only for a fresh cycle across two areas, and
# every coupling row is report-only, owner 12-15). Head: pkg/y/b.py imports pkg/x/a.py back, spelled per arm:
#   (T1) under `if TYPE_CHECKING:` -> no new-cycle row, coupling_deferred_edges="1";
#   (T2) under `if typing.TYPE_CHECKING:` -> no new-cycle row, coupling_deferred_edges="1";
#   (T3) inside a function body -> no new-cycle row, coupling_deferred_edges="1";
#   (T4) a TypeScript `import type { A } from` back-import (COUPLING-NARROW-A, kParserVer 392: the compiler erases it) -> no
#        new-cycle row, coupling_deferred_edges="1". #995 had kept it as a control (hono); the owner's 12-15 narrowing sets it aside;
#   (T5) a TypeScript `export type { A } from` back-edge -> likewise; (T6) `export type * from` and (T7) `export type * as NS from`
#        -> likewise; (T8) a back-import inside a `.d.ts` declaration file (types only) -> likewise;
#   (C1) control: at module level -> one new-cycle row, report-only (sev="minor", gating 0, exit 0), no coupling_deferred_edges;
#   (C2) control: `try: import … / except ImportError:` at module level -> a new-cycle row;
#   (C3) control: a TypeScript VALUE import back-edge (`import { A } from`) -> a new-cycle row; (C3b) `import { type A } from`
#        (a type-only specifier, not statement) stays a load-time edge -> a new-cycle row; (C3c) a value `export * from` -> a row;
#   (C4) control: BOTH a TYPE_CHECKING import and a module-level import of the same file -> a new-cycle row;
#   (C5) control: an import in a CLASS body (it runs at import time) -> a new-cycle row;
#   (C6) control: the `else:` arm of `if TYPE_CHECKING:` runs -> a new-cycle row.
#   (S1) the (C1) back-import with both files in ONE directory (pkg/a.py, pkg/b.py) -> no row; the root counts it:
#        coupling_cycles_folded="1" (premise: the same edge across two areas is (C1)'s row).
#   (P) premise: --deps at the head of (T1) still lists the deferred edge as a cycle (cyclic_files= >= 2): the edge is read,
#       only the cycle judgment sets it aside. Zero FAILS.
# Every count is premise-checked: an arm whose answer has no <quality-delta root FAILS (a crash is never a pass).
#
#   bash test/qdcycletypecheck.sh build/ripwire   # red on a pre-#995 binary: (T1)-(T3) print a new-cycle row
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"                       # the fixtures are git repos: no inherited GIT_DIR or agent home
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qdcycletypecheck   # a binary that cannot run fails every arm: stop before them
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "qdcycletypecheck: BIN=$BIN"

put(){ mkdir -p "$( dirname "$1" )"; printf '%b' "$2" > "$1"; }
commit(){ git add -A >/dev/null && git -c user.name=t -c user.email=t@t commit -qm "$1"; }
newRepo(){ local r="$TMP/$1"; mkdir -p "$r" "$r.tmp"; ( cd "$r" && git init -q . ); printf '%s' "$r"; }
qd(){
    local rc=0
    ( cd "$1" || exit 99; TMPDIR="$1.tmp/" "$BIN" . --quality-delta=HEAD~1..HEAD --no-cache --legend=compact > qd.out 2> qd.err ) || rc=$?
    printf '%s\n' "$rc" > "$1/qd.rc"
}
answered(){ grep -c '<quality-delta ' "$1/qd.out" 2>/dev/null; }
cycles(){ sed 's/<r /\n<r /g' "$1/qd.out" | grep '^<r kind="coupling"' | grep -c 'facet="new-cycle"'; }
minorCycles(){ sed 's/<r /\n<r /g' "$1/qd.out" | grep '^<r kind="coupling"' | grep 'facet="new-cycle"' | grep -c 'sev="minor"'; }
gatingCycles(){ sed 's/<r /\n<r /g' "$1/qd.out" | grep '^<r kind="coupling"' | grep 'facet="new-cycle"' | grep -c 'gating="1"'; }
folded(){ grep -o '<quality-delta [^>]*>' "$1/qd.out" | head -1 | grep -o 'coupling_cycles_folded="[0-9]*"' | grep -o '[0-9]*'; }
deferred(){ grep -o '<quality-delta [^>]*>' "$1/qd.out" | head -1 | grep -o 'coupling_deferred_edges="[0-9]*"' | grep -o '[0-9]*'; }

# The Python fixture: base x/a -> y/b at module level (two areas); head adds b's import of a, spelled $2 (`pkg.a` in $2 is
# rewritten to pkg.x.a).
mkPy(){
    local R; R="$( newRepo "$1" )"; local back="${2//pkg.a/pkg.x.a}"
    ( cd "$R" && put pkg/__init__.py '' && put pkg/x/__init__.py '' && put pkg/y/__init__.py '' \
        && put pkg/x/a.py 'from pkg.y.b import B\n\n\nclass A:\n    def run(self):\n        return B()\n' \
        && put pkg/y/b.py 'class B:\n    pass\n' && commit base && put pkg/y/b.py "$back" && commit head )
    qd "$R"; printf '%s' "$R"
}
# a set-aside arm: answered, zero new-cycle rows, the disclosure says 1
setAside(){
    local tag="$1" R="$2" what="$3"
    if [ "$( answered "$R" )" = 1 ] && [ "$( cycles "$R" )" = 0 ] && [ "$( deferred "$R" )" = 1 ] && [ -z "$( folded "$R" )" ] && [ "$( cat "$R/qd.rc" )" = 0 ]; then
        ok "($tag) $what: no new-cycle row, coupling_deferred_edges=\"1\", no cycle counted, exit 0"
    else
        no "($tag) $what: answered=$( answered "$R" ) new-cycle rows=$( cycles "$R" ) deferred=$( deferred "$R" ) folded=$( folded "$R" ) rc=$( cat "$R/qd.rc" ): $( head -c 600 "$R/qd.out" )"
    fi
}
# a control arm: answered, one new-cycle row, report-only (owner 12-15: sev="minor", no gating row, exit 0)
control(){
    local tag="$1" R="$2" what="$3"
    if [ "$( answered "$R" )" = 1 ] && [ "$( cycles "$R" )" = 1 ] && [ "$( minorCycles "$R" )" = 1 ] && [ "$( gatingCycles "$R" )" = 0 ] && [ "$( cat "$R/qd.rc" )" = 0 ]; then
        ok "($tag) control, $what: one report-only new-cycle row, exit 0"
    else
        no "($tag) control, $what: answered=$( answered "$R" ) new-cycle rows=$( cycles "$R" ) minor=$( minorCycles "$R" ) gating=$( gatingCycles "$R" ) rc=$( cat "$R/qd.rc" ): $( head -c 600 "$R/qd.out" )"
    fi
}

R1="$( mkPy t1 'from typing import TYPE_CHECKING\n\nif TYPE_CHECKING:\n    from pkg.a import A\n\n\nclass B:\n    def peer(self) -> "A":\n        return None\n' )"
setAside T1 "$R1" "a back-import under if TYPE_CHECKING:"

R="$( mkPy t2 'import typing\n\nif typing.TYPE_CHECKING:\n    from pkg.a import A\n\n\nclass B:\n    def peer(self) -> "A":\n        return None\n' )"
setAside T2 "$R" "a back-import under if typing.TYPE_CHECKING:"

R="$( mkPy t3 'class B:\n    def peer(self):\n        from pkg.a import A\n        return A()\n' )"
setAside T3 "$R" "a back-import inside a method body"

R="$( mkPy c1 'from pkg.a import A\n\n\nclass B:\n    def peer(self):\n        return A()\n' )"
control C1 "$R" "a module-level back-import"
if [ -z "$( deferred "$R" )" ] && [ "$( answered "$R" )" = 1 ]; then ok "(C1) no coupling_deferred_edges when nothing was set aside"
else no "(C1) coupling_deferred_edges=$( deferred "$R" ) answered=$( answered "$R" )"; fi

R="$( mkPy c2 'try:\n    from pkg.a import A\nexcept ImportError:\n    A = None\n\n\nclass B:\n    pass\n' )"
control C2 "$R" "a module-level try/except ImportError back-import"

# The TypeScript fixture: base src/x/a.ts -> src/y/b.ts (a value import, two areas); head adds b's edge back, spelled $2.
mkTs(){
    local R; R="$( newRepo "$1" )"
    ( cd "$R" && put src/x/a.ts 'import { B } from "../y/b";\nexport class A { b(): B { return new B(); } }\n' \
        && put src/y/b.ts 'export class B { }\n' && commit base && put src/y/b.ts "$2" && commit head )
    qd "$R"; printf '%s' "$R"
}
R="$( mkTs t4 'import type { A } from "../x/a";\nexport class B { a?: A; }\n' )"
setAside T4 "$R" "a TypeScript import type back-import"
R="$( mkTs t5 'export type { A } from "../x/a";\nexport class B { }\n' )"
setAside T5 "$R" "a TypeScript export type ... from back-edge"
# fix round 1 (review e3 L1/L2): `export type * from` and `export type * as NS from` (TS 5.0; the grammar recovers the `type` as an
# ERROR child) are erased like (T5); an import inside a DECLARATION file (.d.ts, types only) closes no cycle either.
R="$( mkTs t6 'export type * from "../x/a";\nexport class B { }\n' )"
setAside T6 "$R" "a TypeScript export type * from back-edge"
R="$( mkTs t7 'export type * as NS from "../x/a";\nexport class B { }\n' )"
setAside T7 "$R" "a TypeScript export type * as NS from back-edge"
R="$( newRepo t8 )"
( cd "$R" && put src/x/a.ts 'import { B } from "../y/b";\nexport class A { b(): B { return new B(); } }\n' \
    && put src/y/b.d.ts 'export declare class B { }\n' && commit base \
    && put src/y/b.d.ts 'import { A } from "../x/a";\nexport declare class B { a?: A; }\n' && commit head ); qd "$R"
setAside T8 "$R" "a back-import inside a .d.ts declaration file"
R="$( mkTs c3c 'export * from "../x/a";\nexport class B { }\n' )"
control C3c "$R" "a TypeScript value export * from back-edge"
R="$( mkTs c3 'import { A } from "../x/a";\nexport class B { a(): A { return new A(); } }\n' )"
control C3 "$R" "a TypeScript value back-import"
R="$( mkTs c3b 'import { type A } from "../x/a";\nexport class B { a?: A; }\n' )"
control C3b "$R" "a TypeScript import { type A } (specifier, not statement) back-import"

R="$( mkPy c4 'from typing import TYPE_CHECKING\n\nif TYPE_CHECKING:\n    from pkg.a import A\n\nimport pkg.a\n\n\nclass B:\n    pass\n' )"
control C4 "$R" "a TYPE_CHECKING import AND a module-level import of the same file"

R="$( mkPy c5 'class B:\n    from pkg.a import A\n' )"
control C5 "$R" "a class-body back-import"

R="$( mkPy c6 'from typing import TYPE_CHECKING\n\nif TYPE_CHECKING:\n    pass\nelse:\n    from pkg.a import A\n\n\nclass B:\n    pass\n' )"
control C6 "$R" "a back-import in the else: arm of if TYPE_CHECKING:"

# ── (S1) one directory: the (C1) back-import with pkg/a.py and pkg/b.py side by side is counted, not a row ──
R="$( newRepo s1 )"; ( cd "$R" && put pkg/__init__.py '' && put pkg/a.py 'from pkg.b import B\n\n\nclass A:\n    def run(self):\n        return B()\n' \
    && put pkg/b.py 'class B:\n    pass\n' && commit base && put pkg/b.py 'from pkg.a import A\n\n\nclass B:\n    def peer(self):\n        return A()\n' && commit head ); qd "$R"
if [ "$( answered "$R" )" = 1 ] && [ "$( cycles "$R" )" = 0 ] && [ "$( folded "$R" )" = 1 ] && [ "$( cat "$R/qd.rc" )" = 0 ]; then
    ok "(S1) a new cycle inside one directory: no row, coupling_cycles_folded=\"1\", exit 0"
else no "(S1) one-directory cycle: answered=$( answered "$R" ) rows=$( cycles "$R" ) folded=$( folded "$R" ) rc=$( cat "$R/qd.rc" ): $( head -c 600 "$R/qd.out" )"; fi

# ── (P) the deferred edge is still a dependency: --deps lists the cycle ──────────────────────────────────
cyc="$( cd "$R1" && TMPDIR="$R1.tmp/" "$BIN" . --deps --no-cache 2>/dev/null | grep -o 'cyclic_files="[0-9]*"' | head -1 | grep -o '[0-9]*' )"   # status: the premise needs the count
if [ "${cyc:-0}" -ge 2 ]; then ok "(P) premise: --deps at the head of (T1) still lists the TYPE_CHECKING cycle (cyclic_files=$cyc)"
else no "(P) premise: --deps at the head of (T1) lists no cycle (cyclic_files=${cyc:-none})"; fi

# ── legend: the new root attribute is defined in the compact legend of an answer that carries it ──────
if grep -q 'coupling_deferred_edges=' "$R1/qd.out" && grep -o '<!--.*-->' "$R1/qd.out" | grep -q 'coupling_deferred_edges=N'; then
    ok "(L) the compact legend defines coupling_deferred_edges= where it rides"
else no "(L) coupling_deferred_edges legend missing: $( grep -o 'coupling_deferred[^ ]*' "$R1/qd.out" | head -3 )"; fi

[ "$fail" = 0 ] && echo "qdcycletypecheck: PASS" || echo "qdcycletypecheck: FAIL"
exit "$fail"
